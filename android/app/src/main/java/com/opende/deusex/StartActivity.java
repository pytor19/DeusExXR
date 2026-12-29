package com.opende.deusex;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.provider.Settings;

import java.io.File;

/** What the app's icon opens. Starts the game in the headset view, or says what is still missing. */
public class StartActivity extends Activity {
    private AlertDialog dialog;

    @Override
    protected void onResume() {
        super.onResume();
        look();
    }

    @Override
    protected void onPause() {
        closeDialog();
        super.onPause();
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
        ScriptPatcher.Result scripts = GameFolder.prepareScripts(this, game);
        if (scripts != ScriptPatcher.Result.READY) {
            show("The game cannot start", scripts == ScriptPatcher.Result.OTHER_VERSION
                    ? "Your System/DeusEx.u is a different version, or a mod has changed it. DeusExXR needs the original file "
                        + "from Deus Ex: Game of the Year Edition, version 1.112fm. Copy the game again without mods."
                    : "DeusExXR could not prepare System/DeusEx.u. Check that the game files are complete and that the headset "
                        + "has free space.",
                "Try again", this::look);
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
