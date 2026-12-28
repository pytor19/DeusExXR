package com.opende.deusex;

import android.content.res.AssetManager;
import android.util.Log;

import java.io.DataInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Arrays;
import java.util.zip.Inflater;
import java.util.zip.InflaterInputStream;

/**
 * Makes the DeusEx.u that DXController needs from the player's own copy. The app only carries the differences.
 * android/tools/MakePatch.java makes the patch and describes its format.
 */
final class ScriptPatcher {
    private static final String TAG = "OpenDE";
    private static final String PATCH = "dxcontroller/DeusEx.u.patch";

    enum Result { READY, NO_GAME, OTHER_VERSION, FAILED }

    private ScriptPatcher() {}

    static Result install(AssetManager assets, File gameRoot, File target) {
        try (InputStream file = assets.open(PATCH)) {
            DataInputStream head = new DataInputStream(file);
            byte[] magic = new byte[4];
            head.readFully(magic);
            if (!Arrays.equals(magic, new byte[] { 'D', 'X', 'P', '1' })) {
                throw new IOException("not a patch");
            }
            int originalSize = head.readInt();
            byte[] originalHash = new byte[32];
            head.readFully(originalHash);
            int resultSize = head.readInt();
            byte[] resultHash = new byte[32];
            head.readFully(resultHash);
            if (target.length() == resultSize && Arrays.equals(hash(read(target)), resultHash)) {
                return Result.READY;
            }

            File source = GameLocator.findFile(GameLocator.findSubdir(gameRoot, "System"), "DeusEx.u");
            if (source == null) {
                return Result.NO_GAME;
            }
            if (source.length() != originalSize && source.length() != resultSize) {
                Log.w(TAG, "DeusEx.u has " + source.length() + " bytes, the patch is for " + originalSize);
                return Result.OTHER_VERSION;
            }
            byte[] original = read(source);
            byte[] found = hash(original);
            byte[] result;
            if (Arrays.equals(found, resultHash)) {
                // The player has already installed DXController.
                result = original;
            } else if (Arrays.equals(found, originalHash)) {
                result = apply(original, new DataInputStream(new InflaterInputStream(file, new Inflater(), 65536)), resultSize);
                if (!Arrays.equals(hash(result), resultHash)) {
                    throw new IOException("the result is wrong");
                }
            } else {
                Log.w(TAG, "DeusEx.u is not the version the patch is for");
                return Result.OTHER_VERSION;
            }
            write(result, target);
            Log.i(TAG, "Made DeusEx.u from " + source.getAbsolutePath());
            return Result.READY;
        } catch (IOException | RuntimeException e) {
            Log.w(TAG, "Failed to make DeusEx.u: " + e.getMessage());
            return Result.FAILED;
        }
    }

    private static byte[] apply(byte[] original, DataInputStream steps, int size) throws IOException {
        byte[] result = new byte[size];
        int at = 0;
        for (int from = steps.readInt(); from >= 0; from = steps.readInt()) {
            int length = steps.readInt();
            int fresh = steps.readInt();
            steps.readFully(result, at, length);
            for (int k = 0; k < length; k++) {
                result[at + k] += original[from + k];
            }
            at += length;
            steps.readFully(result, at, fresh);
            at += fresh;
        }
        if (at != size) {
            throw new IOException("the patch ends early");
        }
        return result;
    }

    private static byte[] read(File file) throws IOException {
        byte[] data = new byte[(int) file.length()];
        try (DataInputStream in = new DataInputStream(new FileInputStream(file))) {
            in.readFully(data);
        }
        return data;
    }

    private static void write(byte[] data, File target) throws IOException {
        File tmp = new File(target.getParentFile(), target.getName() + ".tmp");
        try (FileOutputStream out = new FileOutputStream(tmp)) {
            out.write(data);
            out.getFD().sync();
        }
        Files.move(tmp.toPath(), target.toPath(), StandardCopyOption.REPLACE_EXISTING);
    }

    private static byte[] hash(byte[] data) throws IOException {
        try {
            return MessageDigest.getInstance("SHA-256").digest(data);
        } catch (NoSuchAlgorithmException e) {
            throw new IOException(e);
        }
    }
}
