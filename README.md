# DeusExXR

*Deus Ex* (2000) in virtual reality, running directly on a Meta Quest 3. No PC is needed to play.

DeusExXR is a VR version of [OpenDE-Android](https://github.com/JMAccorsi/OpenDE-Android), which is the Android port of [OpenDE](https://github.com/jarmitage99/OpenDE), an open-source engine for *Deus Ex*.

> [!IMPORTANT]
> **You need your own copy of *Deus Ex: Game of the Year Edition*** (Steam or GOG). The game's maps, textures, sounds and music are not included.

- [Overview](#overview)
- [Installation](#installation)
- [Build](#build)
- [Credits and licences](#credits-and-licences)

---

## Overview

This is an early alpha. The first level has been played through in VR, but not the whole game yet, so keep several saves.

### What it does

| Area | In VR |
| :--- | :--- |
| **View** | Full stereo 3D with head tracking. You can lean around corners with your body. |
| **Aiming** | Weapons and tools follow your right hand. Bullet trails, empty cases and muzzle light start at the gun. |
| **Crosshair** | The game's own crosshair floats at the target. It still tightens as your aim settles, and changes colour over friends and enemies. |
| **Scopes and binoculars** | A magnified view in front of you, instead of zooming your whole sight. |
| **Wheels** | Hold a grip to choose an item or augmentation from a wheel. |
| **Menus and HUD** | Large floating panels. Point with a controller and pull a trigger to select. |
| **Subtitles** | Outlined text that stays in view. |

Tech goggles, Vision Enhancement and the haze from drink fill the whole view instead of a box on a screen. Drink also makes your hand sway, but never your view. The game [pauses while you use another window](#using-a-browser-or-another-window-while-you-play). All of this is always on in VR.

**VR Visual Enhancements** adds things that the original game did not have. It is on by default in VR, and one switch in the launcher's graphics settings turns it all off:

- a faint laser beam from the gun to its dot
- silencers, lasers and scopes that you can see on modded guns
- your hand and held item shimmer while you are cloaked
- ripples when a shield or a hazmat suit absorbs damage
- a glow on the hand for healing, medkits and bioelectric cells
- sparks at the tip of a lockpick or multitool at work
- a stream of bubbles from the rebreather
- speed streaks with the speed augmentation

### Controls

| Control | Action |
| :--- | :--- |
| Left stick | Walk |
| Left stick, click | Crouch |
| Left trigger | Turn the selected augmentation on or off |
| Left grip, hold | Augmentation wheel |
| X | Inventory |
| X, hold | Quick load. The game asks first |
| Y | Goals and notes |
| Y, hold | Quick save |
| Left menu button | Game menu |
| Left thumb rest, double tap | Switch between walking and running |
| Right stick, left or right | Turn |
| Right stick, hold fully up | Throw the held item |
| Right stick, hold fully down | Drop the held item |
| Right stick, click | Change ammunition |
| Right stick, hold click | Laser on or off |
| Right trigger | Fire, or use the held item |
| Right grip, tap | Reload |
| Right grip, hold | Item wheel |
| A | Use, open, talk |
| B | Jump |
| Right thumb rest, double tap | Scope or binoculars |

To face forward again, hold the Meta button on the right controller.

**Saving:** there is one quick save, and each new one replaces it. The game cannot save during a radio message, and tells you so. It also saves by itself every five minutes and keeps the last three of these saves. You can change or turn off the autosave in the game's settings. Use the game menu for saves that you want to keep.

To keep a browser open beside the game, turn on **Seamless Multitasking** in the headset's experimental settings. See [below](#using-a-browser-or-another-window-while-you-play).

In menus and conversations:

| Control | Action |
| :--- | :--- |
| Either trigger | Select what you point at, or go to the next line |
| A or B | Next line of a conversation, or skip a cutscene |
| Right stick, up or down | Scroll a list |
| Right grip | Right-click |
| X, Y, B, left grip or left menu button | Close the menu |
| X or left menu button | Leave a conversation or cutscene, where the game allows it |

A keyboard opens when you select a text field, such as your character's name, a saved game or a computer login. Point at a key and pull a trigger. X erases, B or a pull beside the keyboard closes it, and `^` switches between capitals and small letters. Select the field again to bring the keyboard back.

### Using a browser or another window while you play

You can read hints without leaving the game. Press the Meta button on the right controller and open the browser. The game pauses, with its sound, as soon as the menu or a window has the controllers. There are two ways back.

**With Seamless Multitasking (recommended).** The window stays open while you play, and you can switch between it and the game. This is an experimental setting of the headset, and it is off by default:

1. In the headset, open **Settings > Experimental** and turn on **Seamless Multitasking**.
2. Restart the headset, so that the setting takes effect.
3. Open a window over the game as above, then select the game to play on.

Meta can change or remove experimental settings. This was tested on a Quest 3 with Horizon OS 210.

**Without it.** **Look up at the "Game paused" sign** above you for about a second, until its bar fills. The headset puts the window away and the game goes on.

The sign is always above the way you face. If you lean back, look straight ahead first, then up.

Without the setting, an open window keeps the controllers, so pressing the Meta button again only opens and closes the headset's menu. A button that you still hold when you return does nothing until you let go of it.

### Known limits

- Tested on a Quest 3 only. The Quest 3S should work, but has not been tried. Older headsets are not supported.
- Weapons are held in the right hand. There is no left-handed mode yet.
- The game's hands are the original models. They do not follow your fingers.

---

## Installation

### You need

- a Meta Quest 3 or 3S, with [developer mode](https://developers.meta.com/horizon/documentation/native/android/mobile-device-setup/) turned on
- your own copy of *Deus Ex: Game of the Year Edition* from Steam or GOG
- about 1 GB of free space on the headset
- a computer with [SideQuest](https://sidequestvr.com/) or `adb`, for step 1 only

### 1. Install the app

Download the latest `DeusExXR-*-arm64-v8a.apk` from the [Releases](https://github.com/pytor19/DeusExXR/releases) page.

Connect the headset to the computer. Then either install the file with SideQuest, or run:

```bash
adb install -r DeusExXR-<version>-arm64-v8a.apk
```

### 2. Open it on the headset

In the headset's app library, choose **Unknown Sources**, then **DeusExXR**. When it asks for access to files, allow it, because the game is kept in a normal folder. The app makes that folder, called `OpenDE`, in the headset's main storage.

### 3. Add your game

Open **Install & Updates...** in the launcher and pick one:

- **Download from Steam**: sign in with the QR code or your account. The app downloads your copy straight to the headset.
- **Select GOG Installer**: copy your `setup_deus_ex_goty*.exe` to the headset first, then select it.
- **Copy from a computer**: copy the `System`, `Maps`, `Textures`, `Sounds` and `Music` folders from your *Deus Ex* folder into the `OpenDE` folder on the headset, over USB.

### 4. Play

Press **Play**. The launcher is a flat window, and the game itself starts in VR.

### Updating

Install a newer version over the old one, or use **Check for Updates** in the launcher. Your saves and settings stay.

> [!WARNING]
> Removing the app also deletes its saves. Before you uninstall, copy `Android/data/com.pytor19.deusexxr/files/Save` to a computer.

### If something is wrong

- **The game does not start after Play:** check that `OpenDE` contains the `System` and `Maps` folders themselves, not another folder around them.
- **"The game cannot start":** DeusExXR changes a copy of your `System/DeusEx.u`, and that only works with the original file of version 1.112fm. Install the game again without mods.
- **The game disappears behind "Finding position in room":** the headset cannot see enough. Turn on a light.
- **You prefer the original look:** turn off **VR Visual Enhancements** in the launcher's graphics settings.

---

## Build

### You need

| Tool | Version |
| :--- | :--- |
| JDK | 17 |
| Android SDK platform | 34 |
| Android NDK | `26.3.11579264` |
| CMake, from the Android SDK | `3.30.5` |

Gradle downloads OpenXR and the Java libraries. The C and C++ libraries are in `vendor/`.

### Get the source

VR development happens on the `vr` branch:

```bash
git clone -b vr https://github.com/pytor19/DeusExXR.git
cd DeusExXR
```

### Build the app

Set `JAVA_HOME` to the JDK and `ANDROID_HOME` to the Android SDK, then:

```bash
cd android
./gradlew assembleRelease
```

On Windows, use `gradlew.bat`. The result is `android/app/build/outputs/apk/release/deusexxr-release-unsigned.apk`.

### Sign and install it

Android only installs signed apps. With your own key, and the tools from the SDK's `build-tools` folder:

```bash
zipalign -p 4 deusexxr-release-unsigned.apk deusexxr.apk
apksigner sign --ks my-key.jks deusexxr.apk
adb install -r deusexxr.apk
```

An app signed with a different key cannot replace one that is already installed. Copy your saves first, then uninstall the old one.

### Where the VR code is

| Path | Contents |
| :--- | :--- |
| `src/vr/` | The OpenXR session, controllers and VR maths |
| `src/game/main.cc` | The VR view, hands, input, wheels and panels |
| `src/game/vr_effects.*`, `src/game/vr_gun.*` | VR Visual Enhancements and gun parts |
| `src/game/vr_graphics.*` | VR graphics settings |
| `android/` | The Android app and its installers |

---

## Credits and licences

- **[OpenDE](https://github.com/jarmitage99/OpenDE)** by jarmitage99 is the engine (MIT).
- **[OpenDE-Android](https://github.com/JMAccorsi/OpenDE-Android)** by JMAccorsi is the Android port, with the launcher and game installers.
- **[Deus Ex VR](https://github.com/gholtorf/deus-ex-vr)**, the PC mod, inspired the VR design and gave some of the VR maths (MIT, see `src/vr/LICENSE-deus-ex-vr.txt`).
- **[DXController](https://github.com/dsgls/DXController)** by dsgls gives the wheels and controller menus (GPLv3 or later; source in `dxcontroller-src/`).
- **[deusex-launcher](https://github.com/JuggyMcNutty/deusex-launcher)** by JuggyMcNutty is what the launcher was adapted from.
- **[JavaSteam](https://github.com/Longi94/JavaSteam)** by Longi94 downloads the game from Steam.
- [Team Beef](https://www.teambeefvr.com/)'s Quest ports inspired the controls. None of their code is used.
- Other libraries: SDL3, SDL3_ttf, FreeType, OpenXR, libxmp, miniaudio, glad, stb, ZXing, BouncyCastle, Apache Commons Compress and XZ.

The OpenDE code and the VR code are under the [MIT licence](LICENSE). The app carries [all licence texts](android/app/src/main/assets/licenses/LICENSES.txt) with it.

*Deus Ex* belongs to its owners, and this project is not connected with them. The app does not contain the game's files. DXController needs changes to the game's `DeusEx.u` script package, so the app carries only the differences and applies them to your own copy during setup. `android/tools/MakePatch.java` makes that patch.

This project was made with the help of AI tools.
