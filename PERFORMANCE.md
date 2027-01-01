# Speed changes and how to undo them

Every change made for speed carries a `PERF:<name>` comment in the source: `grep -rn "PERF:" src android`.

To re-test one, switch it off and time the same place twice, off and on. Settings go in `DeusEx.ini` under
`[DeusExXR.Speed]` and are read when the game starts.

| Name | What it does | Switch off | To take it out | Measured on a Quest 3 |
|---|---|---|---|---|
| kept-light | Light on moving models worked out 36 times a second | `LightRate=0` | delete `render/mesh_light.*` and its lines in `scene_renderer.cc` | about 0.1 ms |
| pose-helpers | Poses of changed models worked out on helper cores | `ModelHelpers=0` | delete `render/mesh_ahead.*` and the `shapeAhead` line | to be measured again: the first figure was taken with a redraw bug |
| light-helpers | Light on model corners also on the helpers (off by default) | `LightHelpers=0` | remove from `mesh_ahead.cc`, `mesh_light.cc`, one line in `scene_renderer.cc` | none to 0.2 ms |
| fast-helpers | Helper threads named to the headset's software | `FastHelpers=0` | delete `core/helper_threads.h` and the `markHelper` lines | none on its own |
| hud-rate | Game's own display redrawn less often (off by default) | `HudRate=0` | remove `vrSheetStays` and `keepSheet` | about 0.2 ms; made the gun sight flash, so it needs the aim marks kept between redraws before it can go back on |
| class-names | Classes looked up by name once | none | replace `game::vrnames::cls` with `dx::objects::findClass` | part of 0.35 ms, not measured alone |
| skip-empty-ticks | Empty update scripts not called | `SkipEmptyTicks=0` | delete `engine/tick_savings.*`, restore one line in `world.cc` | not confirmed |
| quick-shadows | A shadow whose owner is still is left alone | `QuickShadows=0` | remove `shadowTick` and its table row in `script_changes.cc` | not confirmed |
| eye-walls | Coarser grid and own span buffer for a headset's walls | none | remove the `occludeEye` branch and `render/eye_walls.cc` | part of the 12.6 to 5.3 ms of the first headset work |
| one-pass-eyes | Both eyes drawn in one pass | none | not practical: the headset drawing is built on it | part of the headset drawing |
| second-eye-core | The right eye's walls found on a second core | none | run both `occludeView` calls in `scene_stereo.cc` in turn | not measured alone |
| stream-buffer | Vertex data written into memory that stays open | none | have `UberShader::stream` always take its other branch | part of the 12.6 to 5.3 ms |
| joined-draws | Several level ranges sent as one draw on OpenGL ES | none | remove the block in `gl_shader.cc` | not measured alone |
| screen-clip | Walls clipped and boxes tested in fewer steps | none | would need OpenDE's code back in `eye_walls.cc` | not measured alone |
| wall-depth | Objects behind walls found on the processor | none; needed, the graphics chip's test broke the Quest driver | keep | a fix more than a speed change |
| cast-cache | The last kind of object asked for is remembered | none | restore `cast` in `core/object.h` | not measured alone |
| collision-slot | Each object knows its place in the collision list | none | restore `engine/collision_hash.*` | not measured alone |
| foveation | Less detail at the edges of the picture | in the game's headset settings | remove `applyFoveation` | graphics chip, not the processor |
| performance-level | Asks the headset for sustained high clock speeds | none | remove the two `setLevel` calls | not measured alone |
| compile-profile | Quest build tuned with a recording of the game | delete `android/pgo/deusexxr.profdata` | same | not measured alone |

Related: `scripts/upstream-watch.sh` lists OpenDE code that these files repeat and that OpenDE has since changed.
