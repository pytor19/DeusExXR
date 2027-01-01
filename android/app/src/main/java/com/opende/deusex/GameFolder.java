package com.opende.deusex;

import android.Manifest;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.media.MediaScannerConnection;
import android.os.Build;
import android.os.Environment;
import android.util.Log;

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.math.BigInteger;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;

/** The folder the player copies the game into, and the files that DeusExXR adds to its own folder. */
final class GameFolder {
    static final String NAME = "OpenDE";
    private static final String TAG = "DeusExXR";
    /** Where versions before 0.4 noted the game's folder. They also found it elsewhere. */
    private static final String SETTINGS = "opende_prefs";
    private static final String KNOWN = "game_root";
    private static final long CHANGED_SCRIPTS_SIZE = 5420652;
    private static final String CHANGED_SCRIPTS = "d6e8b4f4543a79a9a81f77f474b7c2a9377779b80eaef8ffd458f9094482335a";

    private GameFolder() {}

    static File shared() {
        return new File(Environment.getExternalStorageDirectory(), NAME);
    }

    static boolean mayRead(Context context) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            return Environment.isExternalStorageManager();
        }
        return context.checkSelfPermission(Manifest.permission.READ_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED;
    }

    /** Creates the shared folder, so there is a place to copy the game files to. */
    static void create(Context context) {
        File folder = shared();
        if (folder.isDirectory()) {
            return;
        }
        if (!folder.mkdirs()) {
            Log.w(TAG, "Failed to create " + folder);
            return;
        }
        // A connected computer lists only what the media scanner has seen.
        MediaScannerConnection.scanFile(context.getApplicationContext(), new String[] { folder.getAbsolutePath() }, null, null);
    }

    /** The folder with the game, or null if there is none yet. */
    static File find(Context context) {
        File own = context.getExternalFilesDir(null);
        if (own != null) {
            for (File folder : new File[] { new File(own, "DeusEx"), new File(own, "Deus Ex"), own }) {
                if (isGame(folder)) {
                    return folder;
                }
            }
        }
        if (!mayRead(context)) {
            return null;
        }
        SharedPreferences settings = context.getSharedPreferences(SETTINGS, Context.MODE_PRIVATE);
        String known = settings.getString(KNOWN, null);
        if (known != null && isGame(new File(known))) {
            return new File(known);
        }
        return isGame(shared()) ? shared() : null;
    }

    /** True once every game folder is there, so that a copy still in progress is not taken for the game. */
    private static boolean isGame(File folder) {
        File system = child(folder, "System");
        return child(system, "DeusEx.u") != null && child(system, "Engine.u") != null && child(folder, "Maps") != null
            && child(folder, "Textures") != null && child(folder, "Sounds") != null && child(folder, "Music") != null;
    }

    /** The file or folder with this name in any case, or null. */
    private static File child(File folder, String name) {
        File[] all = folder != null ? folder.listFiles() : null;
        if (all != null) {
            for (File one : all) {
                if (one.getName().equalsIgnoreCase(name)) {
                    return one;
                }
            }
        }
        return null;
    }

    /** Puts DXController in the app's own folder. */
    static boolean prepareScripts(Context context) {
        File own = context.getExternalFilesDir(null);
        File system = new File(own, "System");
        if (own == null || (!system.isDirectory() && !system.mkdirs())) {
            return false;
        }
        try {
            installController(context, new File(system, "DXController.u"));
            removeChangedScripts(new File(system, "DeusEx.u"));
            return true;
        } catch (IOException | NoSuchAlgorithmException | PackageManager.NameNotFoundException e) {
            Log.w(TAG, "Failed to prepare the scripts: " + e.getMessage());
            return false;
        }
    }

    /** Versions before 0.4 made a changed DeusEx.u, and make it again when it is gone. This one uses the player's own. */
    private static void removeChangedScripts(File scripts) throws IOException, NoSuchAlgorithmException {
        if (scripts.length() != CHANGED_SCRIPTS_SIZE) {
            return;
        }
        byte[] hash = MessageDigest.getInstance("SHA-256").digest(Files.readAllBytes(scripts.toPath()));
        if (String.format("%064x", new BigInteger(1, hash)).equals(CHANGED_SCRIPTS)) {
            Files.delete(scripts.toPath());
        }
    }

    private static void installController(Context context, File target) throws IOException, PackageManager.NameNotFoundException {
        long updated = context.getPackageManager().getPackageInfo(context.getPackageName(), 0).lastUpdateTime;
        if (target.isFile() && target.lastModified() >= updated) {
            return;
        }
        File fresh = new File(target.getParentFile(), target.getName() + ".tmp");
        try (InputStream in = context.getAssets().open("dxcontroller/DXController.u")) {
            Files.copy(in, fresh.toPath(), StandardCopyOption.REPLACE_EXISTING);
        }
        Files.move(fresh.toPath(), target.toPath(), StandardCopyOption.REPLACE_EXISTING);
    }
}
