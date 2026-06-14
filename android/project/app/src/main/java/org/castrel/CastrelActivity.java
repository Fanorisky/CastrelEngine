package org.castrel;

import android.content.Intent;
import android.content.pm.PackageManager;
import android.os.Bundle;
import org.libsdl.app.SDLActivity;

/** The activity of games with bridges. Other games use SDLActivity itself. */
public class CastrelActivity extends SDLActivity {
    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        try {
            Bundle settings = getPackageManager().getApplicationInfo(
                getPackageName(), PackageManager.GET_META_DATA).metaData;
            CastrelBridge.open(this, settings == null ? new Bundle() : settings);
        } catch (PackageManager.NameNotFoundException error) {
            throw new IllegalStateException(error);
        }
    }

    @Override
    protected void onStart() {
        super.onStart();
        CastrelBridge.each(CastrelBridge::onStart);
    }

    @Override
    protected void onResume() {
        super.onResume();
        CastrelBridge.each(CastrelBridge::onResume);
    }

    @Override
    protected void onPause() {
        CastrelBridge.each(CastrelBridge::onPause);
        super.onPause();
    }

    @Override
    protected void onStop() {
        CastrelBridge.each(CastrelBridge::onStop);
        super.onStop();
    }

    @Override
    protected void onDestroy() {
        CastrelBridge.each(CastrelBridge::onDestroy);
        super.onDestroy();
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        CastrelBridge.each(bridge -> bridge.onNewIntent(intent));
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        CastrelBridge.each(bridge -> bridge.onActivityResult(request, result, data));
    }

    @Override
    public void onRequestPermissionsResult(int request, String[] permissions, int[] results) {
        super.onRequestPermissionsResult(request, permissions, results);
        CastrelBridge.each(
            bridge -> bridge.onRequestPermissionsResult(request, permissions, results));
    }
}
