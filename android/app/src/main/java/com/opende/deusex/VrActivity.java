package com.opende.deusex;

import android.content.Intent;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/** Starts the game in the headset's two-eye view, at the title sequence unless a map is given. */
public class VrActivity extends OpenDEActivity {
    public static final String EXTRA_MAP = "map";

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
