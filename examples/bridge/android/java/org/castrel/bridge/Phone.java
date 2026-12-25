package org.castrel.bridge;

import android.Manifest;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.os.Build;
import org.castrel.CastrelBridge;

public class Phone extends CastrelBridge {
    private static final int SHARE = 1, NOTIFY = 2;
    private String waiting;

    @Override
    public void call(String name, String data) {
        switch (name) {
            case "share": share(data); break;
            case "notify": askThenShow(data); break;
            case "echo": send("echo " + data); break;
        }
    }

    private void share(String text) {
        Intent intent = new Intent(Intent.ACTION_SEND).setType("text/plain");
        intent.putExtra(Intent.EXTRA_TEXT, text);
        activity().startActivityForResult(Intent.createChooser(intent, null), SHARE);
    }

    private void askThenShow(String text) {
        if (Build.VERSION.SDK_INT >= 33 && activity().checkSelfPermission(
                Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
            waiting = text;
            activity().requestPermissions(
                new String[] {Manifest.permission.POST_NOTIFICATIONS}, NOTIFY);
        } else {
            show(text);
        }
    }

    private void show(String text) {
        NotificationManager manager = activity().getSystemService(NotificationManager.class);
        manager.createNotificationChannel(new NotificationChannel(
            "game", "Game", NotificationManager.IMPORTANCE_DEFAULT));
        manager.notify(1, new Notification.Builder(activity(), "game")
            .setSmallIcon(android.R.drawable.ic_dialog_info)
            .setContentTitle("Bridge")
            .setContentText(text)
            .build());
        send("notified");
    }

    @Override
    public void onRequestPermissionsResult(int request, String[] permissions, int[] results) {
        if (request != NOTIFY || waiting == null) return;
        if (results.length > 0 && results[0] == PackageManager.PERMISSION_GRANTED) show(waiting);
        else send("notification refused");
        waiting = null;
    }

    @Override
    public void onActivityResult(int request, int result, Intent data) {
        if (request == SHARE) send("share closed");
    }

    @Override
    public void onPause() {
        send("paused");
    }
}
