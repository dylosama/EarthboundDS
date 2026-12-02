package com.ebthor.app;

import android.app.Activity;
import android.app.Presentation;
import android.content.Context;
import android.os.Bundle;
import android.view.Display;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.WindowManager;

/** Shows the companion UI on the handheld's second display. */
final class BottomPresentation extends Presentation {
    private final Activity owner;

    BottomPresentation(Activity owner, Display display) {
        super(owner, display);
        this.owner = owner;
        // A Presentation is a dialog: Back (which Android also makes of an unused gamepad B)
        // would close it and leave the lower panel empty.
        setCancelable(false);
    }

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        // Touch only: buttons stay with the game window, also after a tap down here.
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON
                | WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE);
        setContentView(new ScreenView(getContext(), 1, Native.bottomWidth(), Native.bottomHeight()));
    }

    // Should a button reach this window anyway, it goes to the game as if pressed up there.
    @Override public boolean dispatchKeyEvent(KeyEvent e) { return owner.dispatchKeyEvent(e); }

    @Override public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if (e.isFromSource(android.view.InputDevice.SOURCE_JOYSTICK)) return owner.dispatchGenericMotionEvent(e);
        return super.dispatchGenericMotionEvent(e);
    }
}
