package org.castrel;

import android.app.Activity;
import android.graphics.Rect;
import android.os.Build;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowManager.LayoutParams;
import java.util.concurrent.atomic.AtomicBoolean;

/** Tells the game how much of the window the on-screen keyboard covers. */
final class CastrelKeyboard {
    private static final AtomicBoolean waiting = new AtomicBoolean();
    private static volatile int covered;

    private CastrelKeyboard() {}

    // Views only answer on the UI thread, so the game thread gets the value of a moment ago.
    static int height(Activity activity) {
        if (waiting.compareAndSet(false, true)) {
            activity.runOnUiThread(() -> {
                try {
                    covered = measure(activity.getWindow().getDecorView());
                } finally {
                    waiting.set(false);
                }
            });
        }
        return covered;
    }

    static void pan(Activity activity, boolean on) {
        // The content of a fullscreen window keeps its size with ADJUST_RESIZE and does not move.
        activity.runOnUiThread(() -> activity.getWindow().setSoftInputMode(
            on ? LayoutParams.SOFT_INPUT_ADJUST_UNSPECIFIED : LayoutParams.SOFT_INPUT_ADJUST_RESIZE));
    }

    private static int measure(View window) {
        WindowInsets insets = window.getRootWindowInsets();
        if (insets == null) return 0;
        if (Build.VERSION.SDK_INT >= 30) return insets.getInsets(WindowInsets.Type.ime()).bottom;
        Rect visible = new Rect();
        window.getWindowVisibleDisplayFrame(visible);
        int hidden = window.getHeight() - visible.bottom;
        return hidden > insets.getStableInsetBottom() ? hidden : 0;
    }
}
