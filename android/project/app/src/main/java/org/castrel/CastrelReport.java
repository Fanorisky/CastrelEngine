package org.castrel;

import android.app.Activity;
import android.content.ContentValues;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.provider.MediaStore;
import android.util.Log;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;

/** Hands a report about the speed of a game to another app, such as a chat. */
final class CastrelReport {
    private CastrelReport() {}

    static boolean share(Activity activity, byte[] name, byte[] data, byte[] text) {
        String file = new String(name, StandardCharsets.UTF_8);
        String summary = new String(text, StandardCharsets.UTF_8);
        Intent intent = new Intent(Intent.ACTION_SEND);
        intent.setType("text/plain");
        try {
            if (Build.VERSION.SDK_INT >= 29) {
                ContentValues values = new ContentValues();
                values.put(MediaStore.MediaColumns.DISPLAY_NAME, file);
                values.put(MediaStore.MediaColumns.MIME_TYPE, "application/json");
                values.put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS);
                Uri place = activity.getContentResolver().insert(
                    MediaStore.Downloads.EXTERNAL_CONTENT_URI, values);
                if (place == null) throw new IOException("no place for downloads");
                try (OutputStream output = activity.getContentResolver().openOutputStream(place)) {
                    output.write(data);
                }
                summary += "all frames: " + file + " in Downloads\n";
            } else {
                File folder = activity.getExternalFilesDir(null);
                if (folder == null) throw new IOException("no shared storage");
                try (OutputStream output = new FileOutputStream(new File(folder, file))) {
                    output.write(data);
                }
                summary += "all frames: " + file + " in Android/data/" + activity.getPackageName() + "/files\n";
            }
        } catch (IOException | RuntimeException error) {
            Log.w("Castrel", "cannot keep the report", error);
        }
        intent.putExtra(Intent.EXTRA_SUBJECT, file);
        intent.putExtra(Intent.EXTRA_TEXT, summary);
        activity.runOnUiThread(() -> activity.startActivity(Intent.createChooser(intent, file)));
        return true;
    }
}
