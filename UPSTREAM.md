# Changes that matter to other projects

DeusExXR is built from the work of others. This page is for their developers. It lists what was changed or found here that is not about VR, so that a problem solved here does not stay unsolved there.

| Project | Version in this branch |
| :--- | :--- |
| [OpenDE](https://github.com/jarmitage99/OpenDE) | 1.0.7 (`1587467`) |
| [OpenDE-Android](https://github.com/JMAccorsi/OpenDE-Android) | `f73c8ab`, 5 commits after v0.7.1.1-beta |
| [DXController](https://github.com/dsgls/DXController) | the source in `dxcontroller-src/`, unchanged |

DeusExXR is made with the help of AI tools, and OpenDE and OpenDE-Android do not accept contributions made that way. So nothing here is sent to them. Each entry says what goes wrong and why, so that you can fix it in your own way, or leave it.

"Seen" means that the problem showed up in play. "From the code" means that it follows from reading the original source. None of them was reproduced in a build of the original project, unless it says so.

## Finding changes in the history

Since this page was added, commits end with a line that names the project they matter to:

```
git log --grep="Affects: OpenDE$"
git log --grep="Affects: OpenDE-Android"
git log --grep="Affects: DXController"
git log --grep="Affects: VR only"
```

Older commits do not have this line. The ones that matter are listed below.

To see everything that differs in one file, compare it with the original:

```
git diff 1587467 master -- src/engine/physics.cc
git diff f73c8ab master -- src/engine/world.cc
```

---

## OpenDE

### On Windows, a changed script file in the user folder is ignored

- **What happens:** a `.u` file in `%APPDATA%\deusex\System` that also exists in the game's `System` folder should win, but the game's copy is used. With DXController, whose `DeusEx.u` and `DXController.u` belong together, opening the inventory then crashed. Seen here.
- **Why:** `SDL_GetPrefPath` returns a path that ends with a separator. `objects.cc` compares it with `directory.parent_path()`, which has none, so the two are never equal.
- **Here:** `userDirectory()` in `src/core/config.cc` drops the separator. Commit `6b61153`.

### On/Off settings turn off after Restore Defaults

- **What happens:** on a settings page, choose **Restore Defaults**, save it and open it again. Switches that should be On show Off, and are then saved as Off. Seen here.
- **Why:** `MenuChoice_DetailTextures`, the game's own script class for these rows, writes `1` when it is reset, but only reads `True` as On. OpenDE makes its own switches from the same class, in `addChoice` in `src/game/main.cc`.
- **Here:** `onLoadSwitch` in `src/game/vr_menu.cc` reads `1` as On too. Commit `c66e4a3`.

### A faint box around the moon

- **What happens:** the moon's square texture stands out from the black sky. Seen here in a headset, where dark tones are easier to see.
- **Why:** some palettes store black as 1, 0, 0. The brightness correction makes that visible.
- **Here:** `src/render/texture_cache.cc` turns such colours into real black. Commit `c356483`.

### Shadows make holes in the opacity of the picture

- **What happens:** nothing in a normal window. It shows once the picture is drawn over something else.
- **Why:** `BlendMode::Modulated` also multiplies the alpha channel, and these textures have zero alpha at their edges.
- **Here:** `glBlendFuncSeparate` in `src/render/gl_shader.cc` leaves alpha alone. Commit `8f7ee6c`.

---

## OpenDE-Android

The entries under OpenDE are in OpenDE-Android too, except the first one, which is only about Windows.

### Lasers and electric beams disappear for good

- **What happens:** walk away from a laser or an electric arc and come back. It is gone until the level is loaded again. Seen on a Quest 3.
- **Why:** on Android, `World::tick` sets `DistanceFromPlayer` for all actors only in the first frame. Later it is updated only for actors with a tick of their own. The scripts of these beams read it from another actor that has none, find it far away and stop.
- **Here:** in `src/engine/world.cc`, the other actors take turns, an eighth of them in each frame. Commit `bc9e83b`.

### Saves are deleted together with the app

- **What happens:** removing the app also removes all saves.
- **Why:** they are in the app's own external folder, which Android deletes with it.
- **Here:** `saveDirectory()` in `src/core/config.cc` keeps them in the game folder, and copies older ones there once. Commit `52b1c8b`.

### Distant surfaces seen through narrow gaps pop in

- **What happens:** parts of a wall or floor behind a narrow opening are missing until you come closer. Seen in a headset, not checked on a phone.
- **Why:** on Android, the grid that finds hidden surfaces is limited to 256 x 128, which is too coarse for narrow gaps in a large picture.
- **Here:** a finer grid, only for headsets, in `src/render/scene_renderer.cc`. Commit `c356483`.

### Only builds for Android

- **What happens:** the desktop build stops with unknown names. Seen here.
- **Why:** `src/engine/world.h` declares seven switches, such as `skipUnreferencedScrub`, only for Android, but `world.cc` uses them everywhere.
- **Here:** they are declared everywhere. Commit `8f7ee6c`.

---

## DXController

No fixes to its code. Its script source and `DXController.u` are used as they are. `DeusEx.u` is made on the player's device, from the player's own file and a patch, so that no game file has to be shared: `android/tools/MakePatch.java` and `ScriptPatcher.java`, commit `709d8b3`.

---

## VR only

These changes are in shared files but do nothing without a headset:

| Files | What for |
| :--- | :--- |
| `src/game/main.cc` | Calls into `src/game/vr_game.h`, always behind `if (vrGame)` |
| `src/game/rumble.*` | Vibration of one hand, and heavy steps |
| `src/render/scene_renderer.*`, `scene_stereo.cc`, `gl_*`, `render_device.h` | Both eyes in one pass, beams and tints |
| `src/extension/window.cc`, `text_windows.cc`, `gc.cc`, `extension.h` | Menus and HUD on panels, larger dialogue |
| `src/engine/ladder_hooks.h`, `spawn_hooks.h`, `rumble_hooks.h` and where they are used | Climbing with the hand, shots that start at the gun |
| `src/deusex/menus.*` | The VR page in the settings menu |

Everything in `src/vr/` and every `src/game/vr_*` file is only for VR, except where an entry above names one.
