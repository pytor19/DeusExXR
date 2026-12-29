package com.opende.deusex;

import android.content.Context;
import android.content.pm.PackageManager;
import android.content.res.AssetManager;
import android.media.MediaScannerConnection;
import android.os.Environment;
import android.util.Log;

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;

/** The folder the player copies the game into, and the files that DeusExXR adds to its own folder. */
final class GameFolder {
    private static final String TAG = "OpenDE";
    static final String NAME = "OpenDE";

    private GameFolder() {}

    static File shared() {
        return new File(Environment.getExternalStorageDirectory(), NAME);
    }

    /** Creates the shared folder, so there is a place to copy the game files to. */
    static void create(Context context) {
        File dir = shared();
        if (dir.isDirectory()) {
            return;
        }
        if (!dir.mkdirs()) {
            Log.w(TAG, "Failed to create " + dir.getAbsolutePath());
            return;
        }
        // A connected computer lists only what the media scanner has seen.
        MediaScannerConnection.scanFile(context.getApplicationContext(), new String[] { dir.getAbsolutePath() }, null, null);
    }

    /** The folder with the game, or null if there is none yet. */
    static File find(Context context) {
        File root = GameLocator.findPrivateGameRoot(context);
        if (root == null && GameLocator.hasStoragePermission(context)) {
            // An earlier version may have found the game somewhere else.
            root = GameLocator.getCachedGameRoot(context);
            if (root == null && isComplete(shared())) {
                root = shared();
                GameLocator.saveGameRoot(context, root);
            }
        }
        return root;
    }

    /** True once every game folder is there, so that a copy still in progress is not taken for the game. */
    private static boolean isComplete(File dir) {
        return GameLocator.isValidGameRoot(dir)
            && GameLocator.findSubdir(dir, "Maps") != null
            && GameLocator.findSubdir(dir, "Textures") != null
            && GameLocator.findSubdir(dir, "Sounds") != null
            && GameLocator.findSubdir(dir, "Music") != null;
    }

    /** The file in this folder with this name in any case, or null. */
    static File findFile(File dir, String name) {
        File[] children = dir != null ? dir.listFiles() : null;
        if (children != null) {
            for (File child : children) {
                if (child.isFile() && child.getName().equalsIgnoreCase(name)) {
                    return child;
                }
            }
        }
        return null;
    }

    /** Puts DXController, and the DeusEx.u it needs, in the app's own folder. */
    static ScriptPatcher.Result prepareScripts(Context context, File game) {
        File ext = context.getExternalFilesDir(null);
        File system = new File(ext, "System");
        if (ext == null || (!system.isDirectory() && !system.mkdirs())) {
            return ScriptPatcher.Result.FAILED;
        }
        try {
            installController(context, new File(system, "DXController.u"));
        } catch (IOException | PackageManager.NameNotFoundException e) {
            Log.w(TAG, "Failed to install DXController.u: " + e.getMessage());
            return ScriptPatcher.Result.FAILED;
        }
        return ScriptPatcher.install(context.getAssets(), game, new File(system, "DeusEx.u"));
    }

    private static void installController(Context context, File target) throws IOException, PackageManager.NameNotFoundException {
        long updated = context.getPackageManager().getPackageInfo(context.getPackageName(), 0).lastUpdateTime;
        if (target.isFile() && target.lastModified() >= updated) {
            return;
        }
        AssetManager assets = context.getAssets();
        File tmp = new File(target.getParentFile(), target.getName() + ".tmp");
        try (InputStream in = assets.open("dxcontroller/DXController.u")) {
            Files.copy(in, tmp.toPath(), StandardCopyOption.REPLACE_EXISTING);
        }
        Files.move(tmp.toPath(), target.toPath(), StandardCopyOption.REPLACE_EXISTING);
    }
}
