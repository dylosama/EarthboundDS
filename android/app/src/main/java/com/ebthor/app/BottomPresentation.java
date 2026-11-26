package com.ebthor.app;

import android.app.Presentation;
import android.content.Context;
import android.os.Bundle;
import android.view.Display;
import android.view.WindowManager;

/** Shows the companion UI on the handheld's second display. */
final class BottomPresentation extends Presentation {
    BottomPresentation(Context ctx, Display display) { super(ctx, display); }

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        setContentView(new ScreenView(getContext(), 1, Native.bottomWidth(), Native.bottomHeight()));
    }
}
