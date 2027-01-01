package com.opende.deusex;

import android.Manifest;
import android.app.Activity;
import android.app.ActivityManager;
import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.provider.Settings;

import java.io.File;
import java.util.List;

/** What the app's icon opens. Starts the game in the headset view, or says what is still missing. */
public class StartActivity extends Activity {
    /** Set when the game starts again: the old one has to end first. */
    static final String EXTRA_WAIT = "wait";
    private static final long LONGEST_WAIT = 10000;

    private final Handler handler = new Handler(Looper.getMainLooper());
    private AlertDialog dialog;

    @Override
    protected void onResume() {
        super.onResume();
        if (getIntent().getBooleanExtra(EXTRA_WAIT, false)) {
            waitForGame(SystemClock.uptimeMillis() + LONGEST_WAIT);
        } else {
            look();
        }
    }

    @Override
    protected void onPause() {
        handler.removeCallbacksAndMessages(null);
        closeDialog();
        super.onPause();
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
    }

    private void waitForGame(long until) {
        if (gameRuns() && SystemClock.uptimeMillis() < until) {
            handler.postDelayed(() -> waitForGame(until), 100);
        } else {
            getIntent().removeExtra(EXTRA_WAIT);
            look();
        }
    }

    private boolean gameRuns() {
        ActivityManager manager = (ActivityManager) getSystemService(ACTIVITY_SERVICE);
        List<ActivityManager.RunningAppProcessInfo> running = manager.getRunningAppProcesses();
        if (running != null) {
            for (ActivityManager.RunningAppProcessInfo process : running) {
                if (process.processName.equals(getPackageName())) {
                    return true;
                }
            }
        }
        return false;
    }

    private void look() {
        closeDialog();
        File game = GameFolder.find(this);
        if (game != null) {
            start(game);
        } else if (!GameLocator.hasStoragePermission(this)) {
            show("DeusExXR needs access to files",
                "Your Deus Ex files are kept in a normal folder on the headset. Allow access to all files for DeusExXR, then come back here.",
                "Allow", this::askForStorage);
        } else {
            GameFolder.create(this);
            show("Copy your game to the headset",
                "Connect the headset to a computer. Copy these folders from your Deus Ex folder into the " + GameFolder.NAME
                    + " folder on the headset:\n\nSystem, Maps, Textures, Sounds, Music\n\nChoose Start when the copy has finished.",
                "Start", this::look);
        }
    }

    private void start(File game) {
        if (!GameFolder.prepareScripts(this)) {
            show("The game cannot start", "DeusExXR could not prepare its scripts. Check that the headset has free space.", "Try again", this::look);
            return;
        }
        Intent intent = new Intent(this, VrActivity.class);
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_NO_ANIMATION);
        startActivity(intent);
        finish();
    }

    private void show(String title, String message, String button, Runnable action) {
        dialog = new AlertDialog.Builder(this)
            .setTitle(title)
            .setMessage(message)
            .setPositiveButton(button, (shown, which) -> action.run())
            .setNegativeButton("Close", (shown, which) -> finish())
            .setCancelable(false)
            .show();
    }

    private void closeDialog() {
        if (dialog != null) {
            dialog.dismiss();
            dialog = null;
        }
    }

    private void askForStorage() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) {
            requestPermissions(new String[] { Manifest.permission.READ_EXTERNAL_STORAGE, Manifest.permission.WRITE_EXTERNAL_STORAGE }, 1);
            return;
        }
        try {
            startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, Uri.parse("package:" + getPackageName())));
        } catch (ActivityNotFoundException e) {
            startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
        }
    }
}
