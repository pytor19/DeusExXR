# DeusExXR: mod prototype

> [!CAUTION]
> **This build is completely unsupported.** It is an early prototype that shows what mod support could look like later. Expect things to break, keep copies of your saves, and do not expect fixes or help.
>
> **DeusExXR does not support mods yet.** It will only add mod support after OpenDE has released a version with mod support.
>
> To play the game, use the [official release](https://github.com/pytor19/DeusExXR/releases) instead.

*Deus Ex* (2000) in virtual reality, running directly on a Meta Quest 3 or Android XR glasses, or on a PC with a PC VR headset.

DeusExXR is a VR version of [OpenDE-Android](https://github.com/JMAccorsi/OpenDE-Android), which is the Android port of [OpenDE](https://github.com/jarmitage99/OpenDE), an open-source engine for *Deus Ex*.

> [!IMPORTANT]
> **You need your own copy of *Deus Ex: Game of the Year Edition*** (Steam or GOG). The game's maps, textures, sounds and music are not included.

- [Overview](#overview)
- [Installation](#installation)
- [Android XR](#android-xr)
- [PC VR](#pc-vr)
- [Help](#help)
- [Build](#build)
- [Credits and licences](#credits-and-licences)

---

## Overview

This is an early alpha. On the Quest, the first level has been played through in VR, but not the whole game yet, so keep several saves.

### What it does

| Area | In VR |
| :--- | :--- |
| **View** | Full stereo 3D with head tracking. You can lean around corners with your body. |
| **Aiming** | Weapons and tools follow your right hand. Bullet trails, empty cases and muzzle light start at the gun. |
| **Crosshair** | The game's own crosshair floats at the target. It still tightens as your aim settles, and changes colour over friends and enemies. |
| **Scopes and binoculars** | A magnified view in front of you, instead of zooming your whole sight. |
| **Wheels** | Hold a grip to choose an item or augmentation from a wheel. The game pauses while you choose. |
| **Menus and HUD** | Large floating panels. Point with a controller and pull a trigger to select. |
| **Subtitles** | Outlined text that stays in view. |
| **Vibration** | Weapons and tools vibrate mainly the right controller. Damage, landings, explosions and heavy footsteps vibrate both. |
| **Comfort** | The view does not bob as you walk, or shake when something heavy steps nearby. |

Tech goggles, Vision Enhancement and the haze from drink fill the whole view instead of a box on a screen. Drink also makes your hand sway, but never your view. The game [pauses while you use another window](#using-a-browser-or-another-window-while-you-play). All of this is always on in VR.

**VR Visual Enhancements** adds things that the original game did not have. It is on by default in VR, and one switch in **Settings > VR Options** turns it all off:

- a faint laser beam from the gun to its dot
- silencers, lasers and scopes that you can see on modded guns
- your hand and held item shimmer while you are cloaked
- ripples when a shield or a hazmat suit absorbs damage
- a glow on the hand for healing, medkits and bioelectric cells
- sparks at the tip of a lockpick or multitool at work
- a stream of bubbles from the rebreather
- speed streaks with the speed augmentation

### Completion Tracker

For players who want to find everything. It covers the current mission, and is off at first.

1. Turn on **Completion Tracker** in **Settings > VR Options**.
2. Press **Y** for the Goals screen. The tracker is the page to the right of it.
3. Select a type, such as **Data cubes**, to list what is left in this level and how far away it is.
4. To be shown the way, choose which **Rays** you want, and tick the types they should point to.

| Rays | Points to |
| :--- | :--- |
| **Off** | Nothing |
| **Nearest** | The nearest thing of the ticked types, within 100 metres |
| **Nearest 3** | The nearest three, within 100 metres |
| **Tracked** | Only what you selected in the lists, at any distance in this level. Select it again to remove it |

| Type | Ray | What counts |
| :--- | :--- | :--- |
| **Experience** | Blue | Places, goals and conversations that give skill points |
| **Upgrades** | Gold | Augmentation canisters, augmentation upgrades and weapon mods |
| **Data cubes** | Green | Data cubes that add a note |
| **Nanokeys** | Purple | Keys for the nanokey ring |
| **Weapon types** | Red | Weapons you are not carrying, the nearest of each type |
| **Supplies** | White | Ammunition, armour, medkits, tools, food and drink within 25 metres. If ticked, all of them get a ray |

Rays start around your waist, show the distance in metres, and go through walls. They turn off for things 2.3 metres away or closer. Some experience comes from events, so it is listed without a distance or a ray.

While the tracker is on, the label of a body also says whether it has credits or items on it. What you have found is kept in your saved games.

### Controls

| Control | Action |
| :--- | :--- |
| Left stick | Walk |
| Left stick, click | Crouch |
| Left trigger | Turn the selected augmentation on or off |
| Left trigger, hold | Scope or binoculars on or off |
| Left grip, hold | Augmentation wheel |
| X | Inventory |
| X, hold | Quick load. The game asks first |
| Y | Goals and notes |
| Y, hold | Quick save |
| Left thumb rest, double tap | Previous item on the belt |
| Left menu button | Game menu. On a PC, press X and Y together |
| Right stick, left or right | Turn |
| Right stick, push fully up | Change ammunition |
| Right stick, hold fully down | Drop the held item |
| Right stick, click | Switch between walking and running |
| Right stick, hold click | Laser on or off |
| Right trigger | Fire, or use the held item. With empty hands, the same as tapping A. Throws a box or other object that you carry |
| Right grip, tap | Reload |
| Right grip, hold | Item wheel |
| A | Use, open, talk. Sets down a box or body that you carry |
| A, hold | Put the held item away, with nothing highlighted |
| B | Jump |
| Right thumb rest, double tap | Next item on the belt |

On a ladder, push the left stick towards it. Look or point up to climb, and look or point down to go down. Up wins. Swimming works the same way: look or point where you want to go, and push the stick.

**Settings > Controls > Controllers** shows all of this on a picture of the controllers.

### Playing with a game controller

The right stick aims, and your head looks around freely.

| Control | Action |
| :--- | :--- |
| Left stick | Walk. Click to crouch |
| Right stick | Turn, and move the crosshair up and down. Click to walk or run, hold the click for the laser |
| Right trigger | Fire, or use the held item. Throws what you carry |
| Left trigger, hold | Scope. On weapons without one, the laser |
| LB, hold | Item wheel |
| RB, hold | Augmentation wheel |
| A | Jump |
| B | Reload |
| X | Use, pick up, talk. Puts the held item away, or sets down what you carry |
| Y | Change ammunition |
| D-pad | Items 1 to 4 |
| Back | Inventory and goals. Hold for quick save |
| Start | Game menu. Hold for quick load |

### More VR options

**Settings > VR Options** has more:

- **Left-Handed** puts weapons in the left hand and exchanges what the two controllers do.
- **Scope at the Eye** lets you hold a weapon with a scope, or the binoculars, at eye level in front of you to look through it. With Two-Handed Aiming on, steady the gun first. On by default.
- **Two-Handed Aiming** steadies a gun with your free hand: hold that hand along the barrel, beside the other hand or behind it, and squeeze its grip. Away from the gun, the grip still opens the augmentation wheel. On by default.
- **Controller** and **Autosave** open their own pages: the sticks of a game controller, and how often the game saves by itself.

To face forward again, hold the Meta button on the right controller. On a PC, use the recentre function of SteamVR or your headset.

**Saving:** there is one quick save, and each new one replaces it. The game cannot save during a radio message, and tells you so. It also saves by itself every five minutes and keeps the last three of these saves. You can change or turn off the autosave in the game's settings. Use the game menu for saves that you want to keep.

To keep a browser open beside the game, turn on **Seamless Multitasking** in the headset's experimental settings. See [below](#using-a-browser-or-another-window-while-you-play).

In menus and conversations:

| Control | Action |
| :--- | :--- |
| Either trigger | Select what you point at, or go to the next line |
| A or B | Next line of a conversation, or skip a cutscene |
| Right stick, up or down | Scroll a list |
| Right grip | Right-click |
| X, Y, B or left menu button | Close the menu |
| X or left menu button | Leave a conversation or cutscene, where the game allows it |

A keyboard opens when you select a text field, such as your character's name, a saved game or a computer login. Point at a key and pull a trigger. X erases, B or a pull beside the keyboard closes it, and `^` switches between capitals and small letters. Select the field again to bring the keyboard back.

### Using a browser or another window while you play

This section is about the Quest version. On a PC, the game pauses while the SteamVR menu is open and goes on when you close it.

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

- The Quest version was tested on a Quest 3 only. The Quest 3S should work, but has not been tried. Older headsets are not supported.
- On Android XR it was tested on an Xreal Aura only, and only for a short time.
- The PC version was tested with a Quest 3 over Steam Link only.
- Mods are not supported. This prototype can load some of them, without any promise that they work. Mod support will only be added after OpenDE has released a version with it.
- The game's hands are the original models. They do not follow your fingers.

### Planned

Better hands and weapons, in steps:

1. Separate hands, made from the game's own models, with the second hand shown on the weapon.
2. Weapons that look complete from every side.
3. New weapon and hand models made for VR, with moving parts and their own reload animations.

---

## Installation

### You need

- a Meta Quest 3 or 3S, with [developer mode](https://developers.meta.com/horizon/documentation/native/android/mobile-device-setup/) turned on
- your own copy of *Deus Ex: Game of the Year Edition* from Steam or GOG
- about 1 GB of free space on the headset
- a computer with [SideQuest](https://sidequestvr.com/) or `adb`, for step 1 only

### The easy way: SideQuest

With the SideQuest app on your computer and the headset connected, open [DeusExXR on SideQuest](https://sidequestvr.com/app/66811) and press **Sideload**. It installs the app and can copy the game files from your Steam version. Then open **DeusExXR** under **Unknown Sources** on the headset, and allow access to files.

To install it by hand, or with the GOG version, follow these steps instead.

### 1. Install the app

Download the latest `DeusExXR-*-arm64-v8a.apk` from the [Releases](https://github.com/pytor19/DeusExXR/releases) page.

Connect the headset to the computer. Then either install the file with SideQuest, or run:

```bash
adb install -r DeusExXR-<version>-arm64-v8a.apk
```

### 2. Open it on the headset

In the headset's app library, choose **Unknown Sources**, then **DeusExXR**. When it asks for access to files, allow it, because the game is kept in a normal folder. The app makes that folder, called `OpenDE`, in the headset's main storage.

### 3. Copy your game

Copy the `System`, `Maps`, `Textures`, `Sounds` and `Music` folders from your *Deus Ex* folder into the `OpenDE` folder on the headset, over USB. On Windows, the Steam version is usually in `C:\Program Files (x86)\Steam\steamapps\common\Deus Ex`. If you have the GOG version, install it on the computer first.

### 4. Play

Choose **Start**, or open **DeusExXR** again. From now on it goes straight into the game.

### Updating

A short message in the game tells you when there is a newer version on the [Releases](https://github.com/pytor19/DeusExXR/releases) page. Install it over the old one, as in step 1. Your saves and settings stay.

Saves are in `OpenDE/DeusExXR/Save` on the headset, next to your game files. They stay there when you remove the app, and a new installation finds them again. Copy that folder to take your saves to another headset. Settings are deleted with the app.

### If something is wrong

- **It keeps asking you to copy the game:** check that `OpenDE` contains all five folders themselves, not another folder around them.
- **"The game cannot start":** DeusExXR could not write its own files. Check that the headset has free space.
- **The game disappears behind "Finding position in room":** the headset cannot see enough. Turn on a light.
- **You prefer the original look:** turn off **VR Visual Enhancements** in **Settings > VR Options**.

---

## Android XR

The same app as on the Quest also runs on Android XR. It was tested on an [Xreal Aura](https://www.xreal.com/) with an Xbox Wireless Controller. Other Android XR devices have not been tried.

### You need

- an Android XR device, and a game controller. Without one you can only point and pinch in menus
- your own copy of *Deus Ex: Game of the Year Edition* from Steam or GOG
- about 1 GB of free space on the device
- a computer with [`adb`](https://developer.android.com/tools/releases/platform-tools) and a USB cable

### 1. Allow USB debugging

On the device, open **Settings**, find the **Build number** and select it seven times. Then turn on **USB debugging** in **Developer options**. Connect the device to the computer, on the Aura the puck, and allow the computer when it asks.

### 2. Install the app

Download the latest `DeusExXR-*-arm64-v8a.apk` from the [Releases](https://github.com/pytor19/DeusExXR/releases) page and run:

```bash
adb install -r DeusExXR-<version>-arm64-v8a.apk
```

If you prefer no commands, use **Sideload APK** in Google's [Android XR Engine Hub](https://developer.android.com/develop/xr/engine-hub/manage-devices) instead.

### 3. Copy your game

Open **DeusExXR** on the device once and allow access to files. Then, in your *Deus Ex* folder on the computer, run:

```bash
adb push System Maps Textures Sounds Music /sdcard/OpenDE/
```

### 4. Play

Pair the game controller in the device's Bluetooth settings, then open **DeusExXR** again. The buttons are listed under [Playing with a game controller](#playing-with-a-game-controller).

Updates, saves and most of [If something is wrong](#if-something-is-wrong) work as on the Quest.

---

## PC VR

The PC version is the same game with the same VR features and controls.

### You need

- 64-bit Windows 10 or 11
- a headset that works with SteamVR or another OpenXR runtime, and controllers with thumbsticks
- your own copy of *Deus Ex: Game of the Year Edition* from Steam or GOG, installed on the PC. DeusExXR only reads it and never changes it

### Install

Download the latest `DeusExXR-*-PCVR-Setup.exe` from the [Releases](https://github.com/pytor19/DeusExXR/releases) page and run it. Leave **Show DeusExXR in the SteamVR library** ticked to start the game from inside the headset. DeusExXR gets a folder of its own, and your *Deus Ex* folder stays as it is.

Windows may warn that it does not know the program, because it is not signed. **More info**, then **Run anyway** starts it.

A short message in the game tells you when there is a newer version. To update, run the newer installer. Your saves and settings stay, also when you uninstall DeusExXR.

If you prefer no installer, unpack `DeusExXR-*-PCVR.zip` to a folder of its own instead.

### Play

Start your headset's software or SteamVR, then `DeusExXR.exe`. The game starts straight in VR, and a window on the monitor shows what you see. It finds the Steam and GOG versions by itself, and asks for the folder if it finds neither.

**In the SteamVR library:** the installer adds DeusExXR for you. With the zip, run `Add to SteamVR.bat` once. DeusExXR then has its own icon in SteamVR, so you can start it from inside the headset. Run it again if you move the folder. `Remove from SteamVR.bat` takes the icon out.

**Controllers:** Touch controllers and Index controllers have their own layouts. On Index controllers, the left A and B are X and Y, and the touchpad is the thumb rest. SteamVR translates the Touch layout for others, and you can change it in SteamVR's controller settings. SteamVR keeps the left menu button for itself, so **X and Y together** open the game menu.

**Saves and settings** are in `%APPDATA%\DeusExXR`, with a log in `DeusExXR.log`. They are separate from the Quest's.

| Option | Effect |
| :--- | :--- |
| `--game <folder>` | Uses this Deus Ex folder |
| `--no-vr` | Plays on the monitor |
| `--steamvr add`, `--steamvr remove` | Adds or removes the SteamVR icon |

---

## Help

Ask questions in [Discussions](https://github.com/pytor19/DeusExXR/discussions).

### Reporting a problem

**Controllers, aiming, wheels, menus in VR, the headset picture, speed, installation or crashes:** post it in [Discussions](https://github.com/pytor19/DeusExXR/discussions) right away.

**The game itself, such as a wrong animation, wrong text, a person or a mission that does the wrong thing:** this can come from the engine, OpenDE. If you have a Windows PC, please check it there first:

1. Save the game in DeusExXR, just before the problem.
2. Download [OpenDE](https://github.com/jarmitage99/OpenDE/releases) for Windows and set it up as its page says. If the newest release has no files, take the one before it.
3. Copy your saves into `%APPDATA%\deusex\Save`. DeusExXR keeps them in `OpenDE/DeusExXR/Save` on the headset, or in `%APPDATA%\DeusExXR\Save` on a PC. If OpenDE already has saves of its own, move those away first.
4. Load the save in OpenDE and try the same thing.

- **It happens in OpenDE too:** report it to [OpenDE](https://github.com/jarmitage99/OpenDE/issues), in your own words.
- **It does not happen there, or you cannot check:** post it in [Discussions](https://github.com/pytor19/DeusExXR/discussions).

<<<<<<< HEAD
**With this prototype or with a mod:** there is no support. Please do not report such problems to OpenDE or to the developers of the mod either. If the same thing happens in the [official release](https://github.com/pytor19/DeusExXR/releases) without mods, report it as described above.
=======
**With a mod:** post it in Discussions, and name the mod and its version. If you can, try the same thing without the mod first.
>>>>>>> d6eb7fc (List what the mods showed about OpenDE, OpenDE-Android and DXController)

Always say which version, headset and level it was, what you did, and what you saw in OpenDE. Add the save if you can. On PC, add the log `DeusExXR.log` too, after checking it for anything private, such as folder names.

---

## Build

### You need for the Quest and Android XR version

| Tool | Version |
| :--- | :--- |
| JDK | 17 |
| Android SDK platform | 34 |
| Android NDK | `26.3.11579264` |
| CMake, from the Android SDK | `3.30.5` |

Gradle downloads OpenXR. The C and C++ libraries are in `vendor/`.

### Get the source

VR development happens on the `master` branch:

```bash
git clone https://github.com/pytor19/DeusExXR.git
cd DeusExXR
```

### Build the Quest and Android XR version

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

An app signed with a different key cannot replace one that is already installed. Uninstall the old one first. Your saves stay, but not your settings.

### Build the PC version

You need Visual Studio 2022 with **Desktop development with C++**, and CMake 3.25 or newer. Everything else is in the repository.

```powershell
.\build-pcvr.ps1
```

The game is then in `build-pcvr\bin\Release`, and the whole folder can be moved. `-Package` also makes a zip of it. For an installer, open `DeusExXR-PCVR-Installer\DeusExXR.iss` in [Inno Setup](https://jrsoftware.org/isinfo.php) 6 afterwards.

### Where the VR code is

| Path | Contents |
| :--- | :--- |
| `src/vr/` | The OpenXR session, controllers and VR maths, shared by both versions |
| `src/vr/android/`, `src/vr/windows/` | What only the Android or only the PC version needs |
| `src/game/vr_play.*`, `src/game/vr_view.cc`, `src/game/vr_controls.cc`, `src/game/vr_gamepad.cc`, `src/game/vr_hud.cc` | The VR view, hands, input, wheels and panels |
| `src/game/vr_effects.*`, `src/game/vr_gun.*` | VR Visual Enhancements and gun parts |
| `src/game/vr_completion.*`, `src/game/vr_tracker*` | The Completion Tracker |
| `src/game/vr_update.*` | The message about a newer version |
| `src/game/vr_graphics.*` | VR graphics settings |
| `android/` | The Android app. OpenDE-Android's launcher is still in the source, but is not built |
| `DeusExXR-PCVR-Installer/` | The PC installer and the SteamVR icon |

---

## Credits and licences

- **[OpenDE](https://github.com/jarmitage99/OpenDE)** by jarmitage99 is the engine (MIT).
- **[OpenDE-Android](https://github.com/JMAccorsi/OpenDE-Android)** by JMAccorsi is the Android port.
- **[Deus Ex VR](https://github.com/gholtorf/deus-ex-vr)**, the PC mod, inspired the VR design and gave some of the VR maths (MIT, see `src/vr/LICENSE-deus-ex-vr.txt`).
- **[DXController](https://github.com/dsgls/DXController)** by dsgls gives the wheels and controller menus (GPLv3 or later; source in `dxcontroller-src/`).
- [Team Beef](https://www.teambeefvr.com/)'s Quest ports inspired the controls and the way this repository is laid out. None of their code is used.
- Other libraries: SDL3, OpenXR, miniaudio, glad and stb.

The OpenDE code and the VR code are under the [MIT licence](LICENSE). The app carries [all licence texts](android/app/src/main/assets/licenses/LICENSES.txt) with it.

What was changed or found here that matters to OpenDE, OpenDE-Android and DXController is listed in [UPSTREAM.md](UPSTREAM.md).

This project was made with the help of AI tools.
