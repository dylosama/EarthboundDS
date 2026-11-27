package com.ebthor.app;

import android.content.Context;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.widget.FrameLayout;

/** A letterboxed SurfaceView bound to one of the engine's two screens. */
final class ScreenView extends FrameLayout implements SurfaceHolder.Callback {
    private final int which, srcW, srcH;
    private final SurfaceView surface;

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

    @Override protected void onSizeChanged(int w, int h, int ow, int oh) {
        super.onSizeChanged(w, h, ow, oh);
        if (w == 0 || h == 0) return;
        // Largest size with the source aspect ratio that fits.
        int vw = w, vh = (int) ((long) w * srcH / srcW);
        if (vh > h) { vh = h; vw = (int) ((long) h * srcW / srcH); }
        final LayoutParams lp = new LayoutParams(vw, vh, Gravity.CENTER);
        post(() -> surface.setLayoutParams(lp));
    }

    private void forwardTouch(MotionEvent e) {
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

    @Override public void surfaceCreated(SurfaceHolder h) {}
    @Override public void surfaceChanged(SurfaceHolder h, int f, int w, int hh) { Native.setSurface(which, h.getSurface()); }
    @Override public void surfaceDestroyed(SurfaceHolder h) { Native.setSurface(which, null); }
}
