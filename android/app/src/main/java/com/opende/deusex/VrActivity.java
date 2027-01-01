package com.opende.deusex;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;

import org.libsdl.app.SDLActivity;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.ArrayList;
import java.util.List;

/** The game in the headset's two-eye view, at the title sequence unless a map is given. */
public class VrActivity extends SDLActivity {
    public static final String EXTRA_MAP = "map";

    /** Asks the headset for the controllers while a window has them. The window is put away, not closed. */
    public static void returnToGame() {
        Activity activity = getContext() instanceof Activity ? (Activity) getContext() : null;
        if (activity == null) {
            return;
        }
        Intent intent = new Intent(Intent.ACTION_MAIN);
        intent.setClass(activity, VrActivity.class);
        intent.addCategory("com.oculus.intent.category.VR");
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        activity.startActivity(intent);
    }

    /** Starts the game again. StartActivity has a process of its own, and waits there until this one has ended. */
    public static void startAgain() {
        Activity activity = getContext() instanceof Activity ? (Activity) getContext() : null;
        if (activity != null) {
            activity.startActivity(new Intent(activity, StartActivity.class)
                .putExtra(StartActivity.EXTRA_WAIT, true)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_NO_ANIMATION));
        }
    }

    /** The headset may start this directly, without the icon's checks. */
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        File game = GameFolder.find(this);
        final boolean ready = game != null && GameFolder.prepareScripts(this);
        super.onCreate(savedInstanceState);
        if (!mBrokenLibraries) {
            // The Xreal Aura reports itself as a game controller, which would take the place of a real one.
            nativeSetenv("SDL_GAMECONTROLLER_IGNORE_DEVICES", "0x3318/0x043a");
        }
        if (!ready) {
            startActivity(new Intent(this, StartActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
            finish();
        }
    }

    /**
     * The headset's own controllers also report as game controllers, and the game reads them through OpenXR. SDL would
     * take one for a real game controller, and turn the buttons of the other into Enter and Escape.
     */
    private static boolean isHeadset(InputDevice device) {
        final int meta = 0x2833;
        final int xreal = 0x3318;
        return device != null && (device.getVendorId() == meta || device.getVendorId() == xreal)
                && (device.getSources() & (InputDevice.SOURCE_GAMEPAD | InputDevice.SOURCE_JOYSTICK) & ~InputDevice.SOURCE_CLASS_BUTTON) != 0;
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        return isHeadset(event.getDevice()) || super.dispatchKeyEvent(event);
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent event) {
        return isHeadset(event.getDevice()) || super.dispatchGenericMotionEvent(event);
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "main" };
    }

    @Override
    protected String[] getArguments() {
        List<String> args = new ArrayList<>();
        File game = GameFolder.find(this);
        if (game != null) {
            args.add("--game");
            args.add(game.getAbsolutePath());
        }
        args.add("--vr");
        Intent intent = getIntent();
        String map = intent != null ? intent.getStringExtra(EXTRA_MAP) : null;
        if (map != null && !map.trim().isEmpty()) {
            args.add(map.trim());
        }
        return args.toArray(new String[0]);
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        if (isFinishing()) {
            System.exit(0);
        }
    }

    // ---- Called by the game ----

    /** The text at this address, or an empty one if it cannot be read. Not for the UI thread. */
    public static String download(String address) {
        HttpURLConnection connection = null;
        try {
            connection = (HttpURLConnection) new URL(address).openConnection();
            connection.setConnectTimeout(10000);
            connection.setReadTimeout(20000);
            connection.setRequestProperty("User-Agent", "DeusExXR");
            if (connection.getResponseCode() != HttpURLConnection.HTTP_OK) {
                return "";
            }
            try (InputStream in = connection.getInputStream()) {
                ByteArrayOutputStream out = new ByteArrayOutputStream();
                byte[] buffer = new byte[8192];
                for (int n = in.read(buffer); n > 0; n = in.read(buffer)) {
                    out.write(buffer, 0, n);
                }
                return out.toString("UTF-8");
            }
        } catch (IOException e) {
            return "";
        } finally {
            if (connection != null) {
                connection.disconnect();
            }
        }
    }
}
