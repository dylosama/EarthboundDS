package com.ebthor.app;

import android.app.Activity;
import android.content.Intent;
import android.hardware.display.DisplayManager;
import android.net.Uri;
import android.os.Bundle;
import android.view.Display;
import android.view.Gravity;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;

public final class MainActivity extends Activity implements DisplayManager.DisplayListener {
    private static final int PICK_ROM = 1, PICK_SAVE = 2;
    private File romFile;
    private boolean running;
    private BottomPresentation presentation;
    private DisplayManager displays;
    private LinearLayout root;
    private ScreenView inlineBottom;
    // analog state, so stick/hat movement becomes clean press/release pairs
    private final boolean[] dir = new boolean[4];
    private int scrollDir;
    private boolean ltDown, rtDown;
    private long lastBack;
    private boolean redirecting;   // this instance only hands over to one on the main display
    private boolean shown;         // between onStart and onStop: the app is on screen

    // ---- screen care (OLED) ------------------------------------------------
    // Left alone with the picture standing still, both screens dim after 5 minutes, and
    // after 15 the system's own screen timeout may turn them off (the game pauses and
    // saves as it does for any screen-off). A credits roll or cutscene keeps moving, so it
    // is never dimmed. Any button, stick or touch brings full brightness straight back.
    private static final int DIM_AFTER_S = 5 * 60, SLEEP_AFTER_S = 15 * 60, STILL_FOR_S = 60;
    // A moving picture with nobody playing (a battle's animated background, the map's water)
    // never counts as still, so with no input at all for longer it dims and may sleep anyway.
    private static final int DIM_ANYWAY_S = 10 * 60, SLEEP_ANYWAY_S = 30 * 60;
    private static final float DIM_LEVEL = 0.08f;
    private static volatile long lastInputMs = android.os.SystemClock.uptimeMillis();
    private static MainActivity instance;
    private boolean dimmed, sleepAllowed;
    private final android.os.Handler idleHandler = new android.os.Handler(android.os.Looper.getMainLooper());
    private final Runnable idleCheck = new Runnable() {
        @Override public void run() {
            if (!running) return;
            int idle = (int) ((android.os.SystemClock.uptimeMillis() - lastInputMs) / 1000);
            boolean still = Native.stillSeconds() >= STILL_FOR_S;
            applyIdle((idle >= DIM_AFTER_S && still) || idle >= DIM_ANYWAY_S,
                      (idle >= SLEEP_AFTER_S && still) || idle >= SLEEP_ANYWAY_S);
            idleHandler.postDelayed(this, 5000);
        }
    };

    /** Any player input: wakes the screens from idle dimming. Main thread. */
    static void noteInput() {
        lastInputMs = android.os.SystemClock.uptimeMillis();
        MainActivity a = instance;
        if (a != null && (a.dimmed || a.sleepAllowed)) a.applyIdle(false, false);
    }

    private void applyIdle(boolean dim, boolean sleep) {
        if (dim == dimmed && sleep == sleepAllowed) return;
        dimmed = dim;
        sleepAllowed = sleep;
        applyIdleTo(getWindow());
        if (presentation != null) applyIdleTo(presentation.getWindow());
        Native.setBottomDim(dim);
    }

    // The game draws 60 pictures a second: run each panel at 60 Hz, not 120, which halves its
    // refresh and the compositor's work for it (less power and heat, same smoothness).
    static void prefer60Hz(android.view.Window w, Display d) {
        if (w == null || d == null) return;
        Display.Mode best = null;
        Display.Mode cur = d.getMode();
        for (Display.Mode m : d.getSupportedModes())
            if (Math.abs(m.getRefreshRate() - 60f) < 1f && m.getPhysicalWidth() == cur.getPhysicalWidth()
                    && m.getPhysicalHeight() == cur.getPhysicalHeight()) best = m;
        if (best == null) return;
        WindowManager.LayoutParams lp = w.getAttributes();
        if (lp.preferredDisplayModeId == best.getModeId()) return;
        lp.preferredDisplayModeId = best.getModeId();
        w.setAttributes(lp);
    }

    private void applyIdleTo(android.view.Window w) {
        if (w == null) return;
        WindowManager.LayoutParams lp = w.getAttributes();
        lp.screenBrightness = dimmed ? DIM_LEVEL : WindowManager.LayoutParams.BRIGHTNESS_OVERRIDE_NONE;
        w.setAttributes(lp);
        if (sleepAllowed) w.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        else w.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    }
    // Paces emulation to the display: every refresh is passed to the native loop.
    private final android.view.Choreographer.FrameCallback vsyncTick = new android.view.Choreographer.FrameCallback() {
        @Override public void doFrame(long t) {
            if (!running) return;
            Native.vsync(t);
            int h = Native.takeHaptic();
            if (h != 0) playHaptic(h);
            pumpAchievements();
            if (Native.takeArtRequest()) makeLauncherArt();
            if (Native.takeImportRequest()) {   // Import a save file: the player picks it here
                Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                i.addCategory(Intent.CATEGORY_OPENABLE);
                i.setType("*/*");
                try { startActivityForResult(i, PICK_SAVE); }
                catch (android.content.ActivityNotFoundException e) { Native.importSave(null); }
            }
            android.view.Choreographer.getInstance().postFrameCallback(this);
        }
    };

    // RetroAchievements: the engine's web requests go out on a small background pool and
    // their answers come back to it. Badge pictures are decoded here, at 32 x 32.
    private final java.util.concurrent.ExecutorService raPool = java.util.concurrent.Executors.newFixedThreadPool(2);
    private void pumpAchievements() {
        for (int k = 0; k < 8; k++) {
            final String[] r = Native.takeHttpRequest();
            if (r == null) break;
            raPool.execute(() -> sendRequest(r));
        }
        if (Native.takeLoginRequest()) showLoginDialog();
    }
    private static void sendRequest(String[] r) {
        int id = Integer.parseInt(r[0]);
        boolean image = "1".equals(r[5]);
        java.net.HttpURLConnection c = null;
        try {
            c = (java.net.HttpURLConnection) new java.net.URL(r[1]).openConnection();
            c.setConnectTimeout(15000);
            c.setReadTimeout(30000);
            c.setRequestProperty("User-Agent", r[4]);
            if (!r[2].isEmpty()) {
                c.setRequestMethod("POST");
                c.setDoOutput(true);
                c.setRequestProperty("Content-Type", r[3].isEmpty() ? "application/x-www-form-urlencoded" : r[3]);
                byte[] post = r[2].getBytes(java.nio.charset.StandardCharsets.UTF_8);
                c.setFixedLengthStreamingMode(post.length);
                try (OutputStream os = c.getOutputStream()) { os.write(post); }
            }
            int code = c.getResponseCode();
            InputStream in = code >= 400 ? c.getErrorStream() : c.getInputStream();
            java.io.ByteArrayOutputStream body = new java.io.ByteArrayOutputStream();
            if (in != null) try (InputStream is = in) { byte[] b = new byte[16384]; int n; while ((n = is.read(b)) > 0) body.write(b, 0, n); }
            if (image) {
                android.graphics.Bitmap bm = code < 400 ? android.graphics.BitmapFactory.decodeByteArray(body.toByteArray(), 0, body.size()) : null;
                if (bm == null) { Native.httpImage(id, 0, 0, null); return; }
                android.graphics.Bitmap s = android.graphics.Bitmap.createScaledBitmap(bm, 32, 32, true);
                int[] px = new int[32 * 32];
                s.getPixels(px, 0, 32, 0, 0, 32, 32);
                Native.httpImage(id, 32, 32, px);
            } else {
                Native.httpDone(id, code, body.toByteArray());
            }
        } catch (Exception e) {   // no connection (or the site could not be reached)
            if (image) Native.httpImage(id, 0, 0, null);
            else Native.httpDone(id, -1, null);
        } finally {
            if (c != null) c.disconnect();
        }
    }
    // The player's own RetroAchievements account. The password goes to the site once, through
    // the engine, and is not kept: the site's sign-in token is what stays on the device.
    private android.app.AlertDialog loginDialog;
    private void showLoginDialog() {
        if (loginDialog != null && loginDialog.isShowing()) return;
        int pad = (int) (16 * getResources().getDisplayMetrics().density);
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(pad, pad / 2, pad, 0);
        final android.widget.EditText user = new android.widget.EditText(this);
        user.setHint("Username");
        user.setSingleLine(true);
        user.setInputType(android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        final android.widget.EditText pass = new android.widget.EditText(this);
        pass.setHint("Password");
        pass.setSingleLine(true);
        pass.setInputType(android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_VARIATION_PASSWORD);
        TextView note = new TextView(this);
        note.setText("Use your retroachievements.org account. Your password is sent to the site once to sign in and is never saved.");
        note.setPadding(0, pad / 2, 0, 0);
        box.addView(user);
        box.addView(pass);
        box.addView(note);
        loginDialog = new android.app.AlertDialog.Builder(this)
                .setTitle("Sign in to RetroAchievements")
                .setView(box)
                .setPositiveButton("Sign in", (d, w) -> {
                    String u = user.getText().toString().trim(), p = pass.getText().toString();
                    pass.setText("");
                    if (!u.isEmpty() && !p.isEmpty()) Native.raLogin(u, p);
                })
                .setNegativeButton("Cancel", (d, w) -> pass.setText(""))
                .create();
        loginDialog.show();
        user.requestFocus();
    }

    // Vibrations, numbered as ebt::Haptic: taps on the lower screen and the game's big moments.
    private android.os.Vibrator vibrator;
    private void playHaptic(int h) {
        if (android.os.Build.VERSION.SDK_INT < 29) return;   // the effects below need Android 10
        if (vibrator == null) vibrator = (android.os.Vibrator) getSystemService(VIBRATOR_SERVICE);
        if (vibrator == null || !vibrator.hasVibrator()) return;
        android.os.VibrationEffect e;
        switch (h) {
            case 1: e = android.os.VibrationEffect.createPredefined(android.os.VibrationEffect.EFFECT_TICK); break;           // a button
            case 2: e = android.os.VibrationEffect.createPredefined(android.os.VibrationEffect.EFFECT_CLICK); break;          // a tab
            case 3: e = android.os.VibrationEffect.createPredefined(android.os.VibrationEffect.EFFECT_DOUBLE_CLICK); break;   // YOU WON!
            case 4: e = android.os.VibrationEffect.createPredefined(android.os.VibrationEffect.EFFECT_HEAVY_CLICK); break;   // a party member is hit
            case 5: e = android.os.VibrationEffect.createWaveform(new long[] {0, 60, 40, 120},                                // battle swirl: a rising swell
                    new int[] {0, 70, 0, 160}, -1); break;
            case 6: e = android.os.VibrationEffect.createWaveform(new long[] {0, 70, 50, 110},                                // SMAAAASH!!
                    new int[] {0, 255, 0, 255}, -1); break;
            case 7: e = android.os.VibrationEffect.createWaveform(new long[] {0, 180}, new int[] {0, 200}, -1); break;          // mortal damage
            case 8: e = android.os.VibrationEffect.createWaveform(new long[] {0, 40, 70, 40, 70, 90},                         // level up
                    new int[] {0, 90, 0, 150, 0, 230}, -1); break;
            case 9: e = android.os.VibrationEffect.createWaveform(new long[] {0, 150, 150, 150, 150},                         // the party is defeated
                    new int[] {0, 220, 150, 90, 40}, -1); break;
            default: return;
        }
        if (android.os.Build.VERSION.SDK_INT >= 33)
            vibrator.vibrate(e, android.os.VibrationAttributes.createForUsage(
                    h <= 2 ? android.os.VibrationAttributes.USAGE_TOUCH : android.os.VibrationAttributes.USAGE_MEDIA));
        else vibrator.vibrate(e);
    }

    // ---- launcher pictures ---------------------------------------------------
    // For a launcher such as Cocoon, which takes an icon, a hero banner and a logo per app
    // (chosen by the player under Edit app), and a jingle: a title logo, a town scene and the
    // title theme made from the player's own game, plus our own original icon and art, saved
    // to Pictures/Earthbound DS (the theme to Music/Earthbound DS, where sound files go).
    // Made once, a little after the game first starts (and again from Settings, Save file).
    // Launchers copy what they are given, so these files can change or go without harm.
    private static final int ART_VERSION = 2;
    private static final String ART_DIR = "Earthbound DS";
    private static final String[][] ART_FILES = {   // {saved as, from (made: or asset:), type}
        {"EarthBound-title-hero.gif", "made:hero.gif", "image/gif"},
        {"EarthBound-title-logo.gif", "made:logo.gif", "image/gif"},
        {"EarthBound-title-jingle.wav", "made:jingle.wav", "audio/wav"},
        {"EarthboundDS-icon.png", "asset:launcher/icon.png", "image/png"},
        {"EarthboundDS-logo.webp", "asset:launcher/logo.webp", "image/webp"},
        {"EarthboundDS-logo.png", "asset:launcher/logo.png", "image/png"},
        {"EarthboundDS-hero.webp", "asset:launcher/hero.webp", "image/webp"},
        {"EarthboundDS-hero.mp4", "asset:launcher/hero.mp4", "video/mp4"},
    };
    private static volatile boolean artBusy;
    private final Runnable artFirstTime = () -> {
        if (getPreferences(MODE_PRIVATE).getInt("launcherArt", 0) == ART_VERSION) Native.setArtState(savedState());
        else makeLauncherArt();
    };
    private static int savedState() { return android.os.Build.VERSION.SDK_INT >= 29 ? 2 : 4; }

    private void makeLauncherArt() {
        if (artBusy || romFile == null) return;
        artBusy = true;
        Native.setArtState(1);
        final File rom = romFile, tmp = new File(getCacheDir(), "launcher_art");
        final android.content.Context app = getApplicationContext();
        final android.content.SharedPreferences prefs = getPreferences(MODE_PRIVATE);
        Thread t = new Thread(() -> {
            boolean ok = false;
            try {
                tmp.mkdirs();
                if (Native.makeLauncherArt(rom.getAbsolutePath(), tmp.getAbsolutePath())) {
                    ok = true;
                    for (String[] a : ART_FILES) ok &= saveArt(app, tmp, a[0], a[1], a[2]);
                }
            } catch (Throwable e) {
                android.util.Log.w("ebthor", "launcher art", e);
                ok = false;
            } finally {
                new File(tmp, "hero.gif").delete();
                new File(tmp, "logo.gif").delete();
                new File(tmp, "jingle.wav").delete();
                artBusy = false;
            }
            if (ok) prefs.edit().putInt("launcherArt", ART_VERSION).apply();
            Native.setArtState(ok ? savedState() : 3);
        }, "launcher-art");
        t.setPriority(Thread.MIN_PRIORITY);
        t.start();
    }

    // One picture into Pictures/Earthbound DS: a picture of ours already there is written
    // over in place (never a second copy); anyone else's is left alone.
    private static boolean saveArt(android.content.Context ctx, File made, String name, String from, String mime) {
        try (InputStream in = from.startsWith("made:") ? new java.io.FileInputStream(new File(made, from.substring(5)))
                                                       : ctx.getAssets().open(from.substring(6))) {
            if (android.os.Build.VERSION.SDK_INT < 29) {   // no shared folder without a permission: the app's own
                File dir = new File(ctx.getExternalFilesDir(mime.startsWith("audio/") ? android.os.Environment.DIRECTORY_MUSIC
                                                                                       : android.os.Environment.DIRECTORY_PICTURES), ART_DIR);
                dir.mkdirs();
                try (OutputStream out = new FileOutputStream(new File(dir, name))) { copy(in, out); }
                return true;
            }
            android.content.ContentResolver cr = ctx.getContentResolver();
            String vol = android.provider.MediaStore.VOLUME_EXTERNAL_PRIMARY;
            boolean sound = mime.startsWith("audio/");
            Uri coll = sound ? android.provider.MediaStore.Audio.Media.getContentUri(vol)
                     : mime.startsWith("video/") ? android.provider.MediaStore.Video.Media.getContentUri(vol)
                     : android.provider.MediaStore.Images.Media.getContentUri(vol);
            String rel = (sound ? android.os.Environment.DIRECTORY_MUSIC : android.os.Environment.DIRECTORY_PICTURES) + "/" + ART_DIR + "/";
            Uri uri = null;
            try (android.database.Cursor c = cr.query(coll, new String[] {android.provider.MediaStore.MediaColumns._ID},
                    android.provider.MediaStore.MediaColumns.RELATIVE_PATH + "=? AND " + android.provider.MediaStore.MediaColumns.DISPLAY_NAME + "=?",
                    new String[] {rel, name}, null)) {
                if (c != null && c.moveToFirst()) uri = android.content.ContentUris.withAppendedId(coll, c.getLong(0));
            }
            boolean fresh = uri == null;
            if (fresh) {
                android.content.ContentValues v = new android.content.ContentValues();
                v.put(android.provider.MediaStore.MediaColumns.DISPLAY_NAME, name);
                v.put(android.provider.MediaStore.MediaColumns.MIME_TYPE, mime);
                v.put(android.provider.MediaStore.MediaColumns.RELATIVE_PATH, rel);
                v.put(android.provider.MediaStore.MediaColumns.IS_PENDING, 1);
                uri = cr.insert(coll, v);
                if (uri == null) return false;
            }
            try (OutputStream out = cr.openOutputStream(uri, "wt")) {
                if (out == null) throw new java.io.IOException("no stream");
                copy(in, out);
            } catch (Exception e) {
                if (fresh) cr.delete(uri, null, null);
                throw e;
            }
            android.content.ContentValues done = new android.content.ContentValues();
            done.put(android.provider.MediaStore.MediaColumns.IS_PENDING, 0);
            cr.update(uri, done, null, null);
            return true;
        } catch (Exception e) {
            android.util.Log.w("ebthor", "launcher art: " + name, e);
            return false;
        }
    }
    private static void copy(InputStream in, OutputStream out) throws java.io.IOException {
        byte[] buf = new byte[1 << 16];
        for (int n; (n = in.read(buf)) > 0; ) out.write(buf, 0, n);
    }

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        // The Thor's launcher on the lower panel starts apps there. The game belongs on
        // the main (top) display, with the companion on the other one, so move over.
        Display here = getDisplay();
        if (here != null && here.getDisplayId() != Display.DEFAULT_DISPLAY) {
            android.app.ActivityOptions o = android.app.ActivityOptions.makeBasic();
            o.setLaunchDisplayId(Display.DEFAULT_DISPLAY);
            // singleTask: this re-targets the existing task, which Android moves to the
            // main display; the game starts once we are there (see onResume).
            Intent i = new Intent(this, MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            redirecting = true;
            startActivity(i, o.toBundle());
            return;
        }
        init();
    }

    private void init() {
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        prefer60Hz(getWindow(), getDisplay());
        displays = (DisplayManager) getSystemService(DISPLAY_SERVICE);
        romFile = new File(getFilesDir(), "game.sfc");
        if (romFile.length() > 0) startGame(); else showPicker(null);
    }

    // Called once the task has moved to the main display after a lower-panel launch.
    private void finishRedirect() {
        Display here = getDisplay();
        if (!redirecting || here == null || here.getDisplayId() != Display.DEFAULT_DISPLAY) return;
        redirecting = false;
        init();
    }

    @Override protected void onNewIntent(Intent intent) { super.onNewIntent(intent); finishRedirect(); }
    @Override public void onConfigurationChanged(android.content.res.Configuration c) { super.onConfigurationChanged(c); finishRedirect(); }

    private void showPicker(String error) {
        LinearLayout l = new LinearLayout(this);
        l.setOrientation(LinearLayout.VERTICAL);
        l.setGravity(Gravity.CENTER);
        l.setPadding(64, 64, 64, 64);
        TextView t = new TextView(this);
        t.setTextSize(18);
        t.setGravity(Gravity.CENTER);
        t.setText((error != null ? error + "\n\n" : "")
                + "This app does not include the game.\nChoose your own EarthBound (USA) ROM file to begin.");
        Button pick = new Button(this);
        pick.setText("Choose ROM file");
        pick.setOnClickListener(v -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("*/*");
            picking = true;
            startActivityForResult(i, PICK_ROM);
        });
        l.addView(t);
        l.addView(pick, new LinearLayout.LayoutParams(-2, -2));
        setContentView(l);
        pick.requestFocus();
        showPickerBottom();
    }

    // Until there is a game, the lower panel would still show the launcher under the picker:
    // cover it with a plain panel pointing up at the picker.
    private android.app.Presentation pickerBottom;
    private boolean picking;   // the file chooser is up: our panel stays below it
    private void showPickerBottom() {
        if (pickerBottom != null || displays == null) return;
        for (Display d : displays.getDisplays()) {
            if (d.getDisplayId() == getDisplay().getDisplayId() || (d.getFlags() & Display.FLAG_PRIVATE) != 0) continue;
            try {
                android.app.Presentation p = new android.app.Presentation(this, d);
                TextView t = new TextView(p.getContext());
                t.setText("Choose your EarthBound (USA) ROM\non the top screen.");
                t.setTextSize(18);
                t.setTextColor(0xffd8d8f0);
                t.setGravity(Gravity.CENTER);
                t.setBackgroundColor(0xff181830);
                p.setContentView(t);
                p.setCancelable(false);   // Back must not close it and bare the launcher
                p.show();
                pickerBottom = p;
            } catch (WindowManager.InvalidDisplayException e) { /* no lower panel after all */ }
            return;
        }
    }
    private void hidePickerBottom() {
        if (pickerBottom != null) { pickerBottom.dismiss(); pickerBottom = null; }
    }

    @Override protected void onActivityResult(int req, int res, Intent data) {
        if (req == PICK_SAVE) {
            if (res != RESULT_OK || data == null || data.getData() == null) return;   // backed out: nothing changes
            byte[] bytes = null;
            try (InputStream in = getContentResolver().openInputStream(data.getData())) {
                java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream();
                byte[] buf = new byte[1 << 14];
                for (int n; (n = in.read(buf)) > 0 && out.size() <= (1 << 16); ) out.write(buf, 0, n);
                bytes = out.toByteArray();   // a save is 8 KB: anything past 64 KB is not one
            } catch (Exception e) { bytes = null; }
            Native.importSave(bytes);
            return;
        }
        if (req == PICK_ROM) picking = false;
        if (req != PICK_ROM || res != RESULT_OK || data == null) return;
        Uri uri = data.getData();
        try (InputStream in = getContentResolver().openInputStream(uri);
             OutputStream out = new FileOutputStream(romFile)) {
            byte[] buf = new byte[1 << 16];
            for (int n; (n = in.read(buf)) > 0; ) out.write(buf, 0, n);
        } catch (Exception e) {
            romFile.delete();
            showPicker("Could not read that file.");
            return;
        }
        startGame();
    }

    private void startGame() {
        File saves = getExternalFilesDir(null);
        if (saves == null) saves = getFilesDir();
        if (!Native.start(romFile.getAbsolutePath(), saves.getAbsolutePath())) {
            romFile.delete();
            showPicker("That file is not the EarthBound (USA) ROM this app needs.\nIt must be the original, unmodified game: not Mother 2, a European copy or a ROM hack.");
            return;
        }
        running = true;
        hidePickerBottom();
        root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(0xff000000);
        root.addView(new ScreenView(this, 0, Native.topWidth(), Native.topHeight()),
                new LinearLayout.LayoutParams(-1, 0, 1f));
        setContentView(root);
        hideSystemUi();
        displays.registerDisplayListener(this, null);
        attachBottom();
        registerDebugReceiver();
        if ((getApplicationInfo().flags & android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE) != 0) Native.setDebug(true);
        android.view.Choreographer.getInstance().postFrameCallback(vsyncTick);
        instance = this;
        noteInput();
        idleHandler.postDelayed(idleCheck, 5000);
        idleHandler.postDelayed(artFirstTime, 45_000);   // once the game has settled in
    }

    // Development hook, debug builds only: from a computer,
    //   adb shell am broadcast -a com.ebthor.app.DEBUG --es save NAME   (or --es load NAME)
    // writes / restores NAME.st in the app's external files folder.
    // Only the adb shell may send it (the sender must hold DUMP, which ordinary apps cannot
    // get), and NAME is a plain file name, so nothing outside that folder is touched.
    private static boolean plainName(String n) { return n != null && n.matches("[A-Za-z0-9_-]{1,40}"); }

    private void registerDebugReceiver() {
        if ((getApplicationInfo().flags & android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE) == 0) return;
        android.content.BroadcastReceiver r = new android.content.BroadcastReceiver() {
            @Override public void onReceive(android.content.Context c, Intent i) {
                File dir = getExternalFilesDir(null);
                if (dir == null) return;
                String s = i.getStringExtra("save"), l = i.getStringExtra("load");
                if (plainName(s)) Native.saveState(new File(dir, s + ".st").getAbsolutePath());
                if (plainName(l)) Native.loadState(new File(dir, l + ".st").getAbsolutePath());
                if (i.hasExtra("dump")) Native.dumpFrames(dir.getAbsolutePath());
                if (i.hasExtra("idle")) {   // --ei idle SECONDS: as if nobody had touched anything for that long (0 = input now)
                    lastInputMs = android.os.SystemClock.uptimeMillis() - i.getIntExtra("idle", 0) * 1000L;
                    if (i.getIntExtra("idle", 0) == 0) noteInput(); else { idleHandler.removeCallbacks(idleCheck); idleHandler.post(idleCheck); }
                }
                String h = i.getStringExtra("hold");   // --es hold LEFT --ei frames 120
                if (h != null) {
                    String[] names = {"B", "Y", "SELECT", "START", "UP", "DOWN", "LEFT", "RIGHT", "A", "X", "L", "R"};
                    for (int k = 0; k < names.length; k++)
                        if (names[k].equalsIgnoreCase(h)) Native.debugHold(k, i.getIntExtra("frames", 30));
                }
            }
        };
        android.content.IntentFilter f = new android.content.IntentFilter("com.ebthor.app.DEBUG");
        String perm = android.Manifest.permission.DUMP;
        if (android.os.Build.VERSION.SDK_INT >= 33) registerReceiver(r, f, perm, null, android.content.Context.RECEIVER_EXPORTED);
        else registerReceiver(r, f, perm, null);
    }

    /** Use the second display when there is one, otherwise share this screen. */
    private void attachBottom() {
        if (!running || !shown) return;   // left for another app: no companion until we're back
        Display second = null;
        // Any public second display, whatever its power state: the Thor's lower panel can
        // report itself idle/off for a moment at launch, and falling back to one screen
        // then left the companion squeezed onto the top screen for the whole session.
        for (Display d : displays.getDisplays())
            if (d.getDisplayId() != getDisplay().getDisplayId()
                    && (d.getFlags() & Display.FLAG_PRIVATE) == 0) { second = d; break; }
        if (presentation != null && (second == null || presentation.getDisplay().getDisplayId() != second.getDisplayId())) {
            presentation.dismiss();
            presentation = null;
        }
        if (second != null && presentation == null) {
            if (inlineBottom != null) { root.removeView(inlineBottom); inlineBottom = null; root.setOrientation(LinearLayout.VERTICAL); }
            try {
                presentation = new BottomPresentation(this, second);
                presentation.show();
                prefer60Hz(presentation.getWindow(), second);
                if (dimmed || sleepAllowed) applyIdleTo(presentation.getWindow());
            } catch (WindowManager.InvalidDisplayException e) {
                presentation = null;
                second = null;
            }
        }
        if (second == null && inlineBottom == null) {
            // Single-screen fallback: game and companion side by side.
            root.setOrientation(LinearLayout.HORIZONTAL);
            inlineBottom = new ScreenView(this, 1, Native.bottomWidth(), Native.bottomHeight());
            root.addView(inlineBottom, new LinearLayout.LayoutParams(0, -1, 0.6f));
        }
    }

    @Override public void onDisplayAdded(int id) { attachBottom(); }
    @Override public void onDisplayRemoved(int id) { attachBottom(); }
    @Override public void onDisplayChanged(int id) { attachBottom(); }

    private void hideSystemUi() {
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }

    @Override public void onWindowFocusChanged(boolean f) { super.onWindowFocusChanged(f); if (f && running) hideSystemUi(); }
    // Leaving the app (Home, the app switcher, another app) takes the companion off the lower
    // panel with it, so the launcher gets it back and that panel can sleep, and stops the
    // per-refresh vsync callbacks. The game itself is already paused and saved by onPause.
    @Override protected void onStart() {
        super.onStart();
        shown = true;
        if (!running && romFile != null && romFile.length() == 0) showPickerBottom();
        if (running) {
            android.view.Choreographer.getInstance().removeFrameCallback(vsyncTick);
            android.view.Choreographer.getInstance().postFrameCallback(vsyncTick);
        }
    }
    @Override protected void onStop() {
        shown = false;
        if (!running && !picking) hidePickerBottom();
        if (running) {
            android.view.Choreographer.getInstance().removeFrameCallback(vsyncTick);
            if (presentation != null) { presentation.dismiss(); presentation = null; }
        }
        super.onStop();
    }
    @Override protected void onPause() {
        super.onPause();
        if (!running) return;
        for (int i = 0; i < held.length; i++) if (held[i] > 0) { held[i] = 0; Native.button(i, false); }   // nothing stays stuck down
        java.util.Arrays.fill(dir, false);
        Native.setPaused(true);
        idleHandler.removeCallbacks(idleCheck);
    }
    @Override protected void onResume() {
        super.onResume();
        finishRedirect();
        if (running) {
            Native.setPaused(false);
            attachBottom();
            noteInput();   // back from the screen turning off or another app: full brightness
            idleHandler.removeCallbacks(idleCheck);
            idleHandler.postDelayed(idleCheck, 5000);
        }
    }
    @Override protected void onDestroy() {
        raPool.shutdownNow();
        idleHandler.removeCallbacks(artFirstTime);
        if (isFinishing()) Native.cancelLauncherArt();
        if (presentation != null) presentation.dismiss();
        hidePickerBottom();
        if (running) displays.unregisterDisplayListener(this);
        boolean quitting = isFinishing();
        if (running && quitting) Native.setPaused(true);   // writes the save and stops the sound
        super.onDestroy();
        // Quitting ends the process: the emulation and audio threads must not keep
        // running behind the home screen with no windows left to draw into.
        if (running && quitting) android.os.Process.killProcess(android.os.Process.myPid());
    }

    // ---- input -----------------------------------------------------------
    // One layout for every part of the game (shown on the Stats > Controls page).
    // The Thor's face buttons carry Nintendo-style labels in SNES positions, so the
    // letter printed on each button is the SNES button it presses:
    //   A (right) = SNES A: open the menu / confirm    B (bottom) = SNES B: cancel
    //   X (top)   = SNES X: town map
    //   Y (left)  = SNES L: Talk to / Check. EarthBound gives SNES Y no job, so the
    //               game's quick-action button moves onto a face button; L1 does it too.
    // FACE_* hold the Android key code each physical button sends on the Thor
    // (checked by pressing them on the device: each sends the code of its own label).
    private static final int FACE_RIGHT = KeyEvent.KEYCODE_BUTTON_A;
    private static final int FACE_BOTTOM = KeyEvent.KEYCODE_BUTTON_B;
    private static final int FACE_TOP = KeyEvent.KEYCODE_BUTTON_X;
    private static final int FACE_LEFT = KeyEvent.KEYCODE_BUTTON_Y;
    private final int[] held = new int[12];   // several keys may press the same SNES button

    private void press(int snes, boolean down) {
        int was = held[snes];
        held[snes] = Math.max(0, was + (down ? 1 : -1));
        if ((was > 0) != (held[snes] > 0)) Native.button(snes, held[snes] > 0);
    }

    private static int mapKey(int code) {
        if (code == FACE_RIGHT) return Native.A;
        if (code == FACE_BOTTOM) return Native.B;
        if (code == FACE_TOP) return Native.X;
        if (code == FACE_LEFT) return Native.Y;   // the engine routes it (bicycle, or talk in classic controls)
        switch (code) {
            case KeyEvent.KEYCODE_BUTTON_L1: return Native.L;
            case KeyEvent.KEYCODE_BUTTON_R1: return Native.R;
            case KeyEvent.KEYCODE_BUTTON_START: return Native.START;
            case KeyEvent.KEYCODE_BUTTON_SELECT: return Native.SELECT;
            case KeyEvent.KEYCODE_DPAD_UP: return Native.UP;
            case KeyEvent.KEYCODE_DPAD_DOWN: return Native.DOWN;
            case KeyEvent.KEYCODE_DPAD_LEFT: return Native.LEFT;
            case KeyEvent.KEYCODE_DPAD_RIGHT: return Native.RIGHT;
            default: return -1;
        }
    }

    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        if (!running) return super.dispatchKeyEvent(e);
        noteInput();
        int code = e.getKeyCode();
        boolean down = e.getAction() == KeyEvent.ACTION_DOWN;
        if (down && e.getRepeatCount() == 0) android.util.Log.i("ebthor", "key " + KeyEvent.keyCodeToString(code));
        // Back never quits by accident: press it twice within two seconds.
        if (code == KeyEvent.KEYCODE_BACK) {
            if (down && e.getRepeatCount() == 0) {
                long now = android.os.SystemClock.uptimeMillis();
                if (now - lastBack < 2000) finishAndRemoveTask();
                else android.widget.Toast.makeText(this, "Press Back again to quit", android.widget.Toast.LENGTH_SHORT).show();
                lastBack = now;
            }
            return true;
        }
        // Triggers switch companion tabs; stick clicks page within a tab.
        int ui = code == KeyEvent.KEYCODE_BUTTON_L2 ? Native.UI_PREV_TAB
                : code == KeyEvent.KEYCODE_BUTTON_R2 ? Native.UI_NEXT_TAB
                : code == KeyEvent.KEYCODE_BUTTON_THUMBL ? Native.UI_PAGE_LEFT
                : code == KeyEvent.KEYCODE_BUTTON_THUMBR ? Native.UI_PAGE_RIGHT : -1;
        if (ui >= 0) { if (down && e.getRepeatCount() == 0) Native.uiAction(ui); return true; }
        int b = mapKey(code);
        if (b < 0) return super.dispatchKeyEvent(e);
        if (e.getRepeatCount() == 0) press(b, down);
        return true;
    }

    private void setDir(int i, int button, boolean on) {
        if (dir[i] != on) { dir[i] = on; press(button, on); noteInput(); }
    }

    @Override public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if (!running || (e.getSource() & InputDevice.SOURCE_JOYSTICK) != InputDevice.SOURCE_JOYSTICK
                || e.getAction() != MotionEvent.ACTION_MOVE) return super.dispatchGenericMotionEvent(e);
        float x = e.getAxisValue(MotionEvent.AXIS_X) + e.getAxisValue(MotionEvent.AXIS_HAT_X);
        float y = e.getAxisValue(MotionEvent.AXIS_Y) + e.getAxisValue(MotionEvent.AXIS_HAT_Y);
        setDir(0, Native.LEFT, x < -0.5f);
        setDir(1, Native.RIGHT, x > 0.5f);
        setDir(2, Native.UP, y < -0.5f);
        setDir(3, Native.DOWN, y > 0.5f);
        // Right stick scrolls the companion screen.
        float ry = e.getAxisValue(MotionEvent.AXIS_RZ);
        int sd = ry < -0.6f ? -1 : ry > 0.6f ? 1 : 0;
        if (sd != scrollDir) { scrollDir = sd; noteInput(); if (sd != 0) Native.uiAction(sd < 0 ? Native.UI_SCROLL_UP : Native.UI_SCROLL_DOWN); }
        // Analog-only triggers. The Thor sends L2/R2 as keys *and* as GAS/BRAKE
        // axes; acting on both switched tabs twice, so skip axes when keys exist.
        InputDevice dev = e.getDevice();
        if (dev != null && dev.hasKeys(KeyEvent.KEYCODE_BUTTON_L2, KeyEvent.KEYCODE_BUTTON_R2)[0]) return true;
        boolean lt = Math.max(e.getAxisValue(MotionEvent.AXIS_LTRIGGER), e.getAxisValue(MotionEvent.AXIS_BRAKE)) > 0.5f;
        boolean rt = Math.max(e.getAxisValue(MotionEvent.AXIS_RTRIGGER), e.getAxisValue(MotionEvent.AXIS_GAS)) > 0.5f;
        if (lt != ltDown || rt != rtDown) noteInput();
        if (lt && !ltDown) Native.uiAction(Native.UI_PREV_TAB);
        if (rt && !rtDown) Native.uiAction(Native.UI_NEXT_TAB);
        ltDown = lt; rtDown = rt;
        return true;
    }
}
