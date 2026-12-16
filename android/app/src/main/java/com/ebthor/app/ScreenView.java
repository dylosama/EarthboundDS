package com.ebthor.app;

import android.content.Context;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.widget.FrameLayout;

/** A letterboxed SurfaceView bound to one of the engine's two screens. */
final class ScreenView extends FrameLayout implements SurfaceHolder.Callback {
    private final int which, srcH;
    private int srcW;
    private final SurfaceView surface;
    private float preferredHz;

    ScreenView(Context ctx, int which, int srcW, int srcH) {
        super(ctx);
        this.which = which;
        this.srcW = srcW;
        this.srcH = srcH;
        setBackgroundColor(0xff000000);
        surface = new SurfaceView(ctx);
        surface.getHolder().addCallback(this);
        addView(surface, new LayoutParams(1, 1, Gravity.CENTER));
        if (which == 1) surface.setOnTouchListener((v, e) -> { forwardTouch(e); return true; });
    }

    void setPreferredFrameRate(float hz) {
        preferredHz = hz;
        applyFrameRate(surface.getHolder().getSurface());
    }

    private void applyFrameRate(android.view.Surface s) {
        if (s == null || !s.isValid() || preferredHz <= 0f) return;
        if (android.os.Build.VERSION.SDK_INT >= 31) {
            s.setFrameRate(preferredHz, android.view.Surface.FRAME_RATE_COMPATIBILITY_FIXED_SOURCE,
                    android.view.Surface.CHANGE_FRAME_RATE_ALWAYS);
        } else if (android.os.Build.VERSION.SDK_INT >= 30) {
            s.setFrameRate(preferredHz, android.view.Surface.FRAME_RATE_COMPATIBILITY_FIXED_SOURCE);
        }
    }

    @Override protected void onSizeChanged(int w, int h, int ow, int oh) {
        super.onSizeChanged(w, h, ow, oh);
        if (w == 0 || h == 0) return;
        // Bottom companion screen expands horizontally to match wider secondary displays
        // (e.g. 480x360 for 4:3 on Retroid Pocket Duo; stays 412x360 on AYN Thor).
        if (which == 1) {
            int bw = Math.round((float) srcH * w / h);
            bw = Math.max(412, Math.min(540, bw)) & ~1;
            if (bw != srcW) {
                srcW = bw;
                Native.setBottomWidth(bw);
            }
        }
        // Largest size with the source aspect ratio that fits.
        int vw = w, vh = (int) ((long) w * srcH / srcW);
        if (vh > h) { vh = h; vw = (int) ((long) h * srcW / srcH); }
        final LayoutParams lp = new LayoutParams(vw, vh, Gravity.CENTER);
        post(() -> surface.setLayoutParams(lp));
    }

    private boolean pinching;
    private void forwardTouch(MotionEvent e) {
        int am = e.getActionMasked();
        // Two fingers: a pinch (the map zooms), sent as its centre and spread in screen
        // pixels. The one-finger touch it grew from is cancelled first (no tap, no drag), and
        // nothing more of this touch is sent once a finger lifts.
        if (e.getPointerCount() >= 2 && am != MotionEvent.ACTION_POINTER_UP) {
            float sx = (float) srcW / Math.max(1, surface.getWidth()), sy = (float) srcH / Math.max(1, surface.getHeight());
            float x0 = e.getX(0) * sx, y0 = e.getY(0) * sy, x1 = e.getX(1) * sx, y1 = e.getY(1) * sy;
            int d = (int) Math.hypot(x1 - x0, y1 - y0);
            MainActivity.noteInput();
            Native.pinch((int) ((x0 + x1) / 2), (int) ((y0 + y1) / 2), d, pinching ? 1 : 0);
            pinching = true;
            return;
        }
        if (pinching) {
            if (am == MotionEvent.ACTION_POINTER_UP && e.getPointerCount() == 2) Native.pinch(0, 0, 0, 2);
            if (am == MotionEvent.ACTION_UP || am == MotionEvent.ACTION_CANCEL) pinching = false;
            return;
        }
        int a;
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN: a = 0; break;
            case MotionEvent.ACTION_MOVE: a = 1; break;
            case MotionEvent.ACTION_UP: a = 2; break;
            default: return;
        }
        int x = (int) (e.getX() * srcW / Math.max(1, surface.getWidth()));
        int y = (int) (e.getY() * srcH / Math.max(1, surface.getHeight()));
        MainActivity.noteInput();
        Native.touch(x, y, a);
    }

    @Override public void surfaceCreated(SurfaceHolder h) { applyFrameRate(h.getSurface()); }
    @Override public void surfaceChanged(SurfaceHolder h, int f, int w, int hh) {
        applyFrameRate(h.getSurface());
        Native.setSurface(which, h.getSurface(), w, hh);
    }
    @Override public void surfaceDestroyed(SurfaceHolder h) { Native.setSurface(which, null, 0, 0); }
}
