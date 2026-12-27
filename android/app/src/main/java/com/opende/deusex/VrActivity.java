package com.opende.deusex;

import android.content.Intent;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/** Starts the game in the headset's two-eye view, straight into a map. */
public class VrActivity extends OpenDEActivity {
    public static final String EXTRA_MAP = "map";
    private static final String DEFAULT_MAP = "01_NYC_UNATCOIsland";

    @Override
    protected String[] getArguments() {
        List<String> args = new ArrayList<>(Arrays.asList(super.getArguments()));
        args.add("--no-launcher");
        args.add("--vr");
        Intent intent = getIntent();
        String map = intent != null ? intent.getStringExtra(EXTRA_MAP) : null;
        args.add(map == null || map.trim().isEmpty() ? DEFAULT_MAP : map.trim());
        return args.toArray(new String[0]);
    }
}
