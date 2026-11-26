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
    private static final int PICK_ROM = 1;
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

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        displays = (DisplayManager) getSystemService(DISPLAY_SERVICE);
        romFile = new File(getFilesDir(), "game.sfc");
        if (romFile.length() > 0) startGame(); else showPicker(null);
    }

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
            startActivityForResult(i, PICK_ROM);
        });
        l.addView(t);
        l.addView(pick, new LinearLayout.LayoutParams(-2, -2));
        setContentView(l);
        pick.requestFocus();
    }

    @Override protected void onActivityResult(int req, int res, Intent data) {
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
            showPicker("That file is not a supported EarthBound (USA) ROM.");
            return;
        }
        running = true;
        root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(0xff000000);
        root.addView(new ScreenView(this, 0, Native.topWidth(), Native.topHeight()),
                new LinearLayout.LayoutParams(-1, 0, 1f));
        setContentView(root);
        hideSystemUi();
        displays.registerDisplayListener(this, null);
        attachBottom();
    }

    /** Use the second display when there is one, otherwise share this screen. */
    private void attachBottom() {
        if (!running) return;
        Display second = null;
        for (Display d : displays.getDisplays())
            if (d.getDisplayId() != getDisplay().getDisplayId() && d.getState() != Display.STATE_OFF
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
    @Override public void onDisplayChanged(int id) {}

    private void hideSystemUi() {
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }

    @Override public void onWindowFocusChanged(boolean f) { super.onWindowFocusChanged(f); if (f && running) hideSystemUi(); }
    @Override protected void onPause() { super.onPause(); if (running) Native.setPaused(true); }
    @Override protected void onResume() { super.onResume(); if (running) { Native.setPaused(false); attachBottom(); } }
    @Override protected void onDestroy() {
        if (presentation != null) presentation.dismiss();
        if (running) displays.unregisterDisplayListener(this);
        super.onDestroy();
    }

    // ---- input -----------------------------------------------------------
    // Face buttons are mapped by position (bottom = SNES B, right = SNES A).
    private static int mapKey(int code) {
        switch (code) {
            case KeyEvent.KEYCODE_BUTTON_A: return Native.B;
            case KeyEvent.KEYCODE_BUTTON_B: return Native.A;
            case KeyEvent.KEYCODE_BUTTON_X: return Native.Y;
            case KeyEvent.KEYCODE_BUTTON_Y: return Native.X;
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
        int code = e.getKeyCode();
        boolean down = e.getAction() == KeyEvent.ACTION_DOWN;
        // Triggers switch companion tabs; stick clicks page within a tab.
        int ui = code == KeyEvent.KEYCODE_BUTTON_L2 ? Native.UI_PREV_TAB
                : code == KeyEvent.KEYCODE_BUTTON_R2 ? Native.UI_NEXT_TAB
                : code == KeyEvent.KEYCODE_BUTTON_THUMBL ? Native.UI_PAGE_LEFT
                : code == KeyEvent.KEYCODE_BUTTON_THUMBR ? Native.UI_PAGE_RIGHT : -1;
        if (ui >= 0) { if (down && e.getRepeatCount() == 0) Native.uiAction(ui); return true; }
        int b = mapKey(code);
        if (b < 0) return super.dispatchKeyEvent(e);
        if (e.getRepeatCount() == 0) Native.button(b, down);
        return true;
    }

    private void setDir(int i, int button, boolean on) {
        if (dir[i] != on) { dir[i] = on; Native.button(button, on); }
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
        if (sd != scrollDir) { scrollDir = sd; if (sd != 0) Native.uiAction(sd < 0 ? Native.UI_SCROLL_UP : Native.UI_SCROLL_DOWN); }
        // Analog-only triggers.
        boolean lt = Math.max(e.getAxisValue(MotionEvent.AXIS_LTRIGGER), e.getAxisValue(MotionEvent.AXIS_BRAKE)) > 0.5f;
        boolean rt = Math.max(e.getAxisValue(MotionEvent.AXIS_RTRIGGER), e.getAxisValue(MotionEvent.AXIS_GAS)) > 0.5f;
        if (lt && !ltDown) Native.uiAction(Native.UI_PREV_TAB);
        if (rt && !rtDown) Native.uiAction(Native.UI_NEXT_TAB);
        ltDown = lt; rtDown = rt;
        return true;
    }
}
