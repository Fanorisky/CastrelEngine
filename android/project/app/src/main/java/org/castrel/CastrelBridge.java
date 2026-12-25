package org.castrel;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.util.Log;
import java.nio.charset.StandardCharsets;
import java.util.ArrayDeque;
import java.util.HashMap;
import java.util.Map;

/**
 * Connects a game to Android code. Name the class under platforms.android.bridges in rook.json,
 * and the game reaches it with game.android. Everything here runs on the UI thread. Only send
 * may be used from any thread.
 */
public abstract class CastrelBridge {
    private static final int LIMIT = 4096;
    private static final Map<String, CastrelBridge> bridges = new HashMap<>();
    private static final Map<String, ArrayDeque<byte[]>> messages = new HashMap<>();
    private Activity activity;
    private String id;

    /** Receives android.call(bridge, name, data) from the game. */
    public abstract void call(String name, String data);

    public void onCreate() {}
    public void onStart() {}
    public void onResume() {}
    public void onPause() {}
    public void onStop() {}
    public void onDestroy() {}
    public void onNewIntent(Intent intent) {}
    public void onActivityResult(int request, int result, Intent data) {}
    public void onRequestPermissionsResult(int request, String[] permissions, int[] results) {}

    protected final Activity activity() {
        return activity;
    }

    /** The game reads this text with android.messages(bridge). Works from any thread. */
    protected final void send(String message) {
        synchronized (messages) {
            ArrayDeque<byte[]> queue = messages.computeIfAbsent(id, key -> new ArrayDeque<>());
            if (queue.size() == LIMIT) {
                Log.w("Castrel", "the game does not read the messages of " + id);
                queue.removeFirst();
            }
            queue.add(message.replace('\0', ' ').getBytes(StandardCharsets.UTF_8));
        }
    }

    interface Event {
        void send(CastrelBridge bridge);
    }

    static void each(Event event) {
        for (CastrelBridge bridge : bridges.values()) event.send(bridge);
    }

    static void open(Activity activity, Bundle settings) {
        final String prefix = "org.castrel.bridge.";
        synchronized (bridges) {
            bridges.clear();
            for (String key : settings.keySet()) {
                if (!key.startsWith(prefix)) continue;
                String type = settings.getString(key);
                try {
                    CastrelBridge bridge = (CastrelBridge) Class.forName(
                        type, true, activity.getClassLoader()).getDeclaredConstructor().newInstance();
                    bridge.activity = activity;
                    bridge.id = key.substring(prefix.length());
                    bridges.put(bridge.id, bridge);
                } catch (ReflectiveOperationException | ClassCastException error) {
                    throw new IllegalStateException("cannot create the bridge " + type
                        + ", which must be a public class with an empty constructor that extends"
                        + " CastrelBridge", error);
                }
            }
        }
        each(CastrelBridge::onCreate);
    }

    // The game thread calls these. Text crosses as UTF-8, which JNI strings do not use.
    static boolean has(byte[] id) {
        synchronized (bridges) {
            return bridges.containsKey(text(id));
        }
    }

    static boolean invoke(byte[] id, byte[] name, byte[] data) {
        final CastrelBridge bridge;
        synchronized (bridges) {
            bridge = bridges.get(text(id));
        }
        if (bridge == null) return false;
        final String method = text(name), value = text(data);
        bridge.activity.runOnUiThread(() -> bridge.call(method, value));
        return true;
    }

    static byte[] take(byte[] id) {
        synchronized (messages) {
            ArrayDeque<byte[]> queue = messages.get(text(id));
            return queue == null ? null : queue.poll();
        }
    }

    private static String text(byte[] utf8) {
        return new String(utf8, StandardCharsets.UTF_8);
    }
}
