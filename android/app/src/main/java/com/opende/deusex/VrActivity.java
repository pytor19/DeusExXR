package com.opende.deusex;

import android.app.Activity;
import android.content.Intent;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/** Starts the game in the headset's two-eye view, at the title sequence unless a map is given. */
public class VrActivity extends OpenDEActivity {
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

    @Override
    protected String[] getArguments() {
        List<String> args = new ArrayList<>(Arrays.asList(super.getArguments()));
        args.add("--no-launcher");
        args.add("--vr");
        Intent intent = getIntent();
        String map = intent != null ? intent.getStringExtra(EXTRA_MAP) : null;
        if (map != null && !map.trim().isEmpty()) {
            args.add(map.trim());
        }
        return args.toArray(new String[0]);
    }
}
