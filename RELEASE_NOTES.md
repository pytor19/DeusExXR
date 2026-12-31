# DeusExXR 0.2.1 alpha

*Deus Ex* (2000) in VR now also runs on a PC, in SteamVR and other OpenXR headsets. Both versions get a VR settings page and an optional tracker for completionists.

You need your own copy of *Deus Ex: Game of the Year Edition* from Steam or GOG.

## Which file

| Headset | Download | How to install |
| :--- | :--- | :--- |
| Meta Quest 3, without a PC | `DeusExXR-0.2.1-alpha-arm64-v8a.apk` | [Quest instructions](https://github.com/pytor19/DeusExXR/blob/master/README.md#installation) |
| PC VR, on Windows 10 or 11 | `DeusExXR-0.2.1-alpha-PCVR-Setup.exe` | [PC instructions](https://github.com/pytor19/DeusExXR/blob/master/README.md#pc-vr) |

`DeusExXR-0.2.1-alpha-PCVR.zip` is the PC version without an installer. Windows may warn that it does not know the PC version, because it is not signed.

## New: the PC version

- The same game, controls and VR features as on the Quest.
- It finds your Steam or GOG copy, and never changes it.
- The installer can add it to the SteamVR library, with its own picture.
- It draws at the resolution that you set in SteamVR.

## New in both versions

- **Settings → VR:** all VR options are now on one page in the game's own menu.
- **Completion Tracker:** a page beside the Goals screen counts the experience awards, upgrades, data cubes and nanokeys of the current mission, and the types of weapon you are not carrying. Faint rays, in a colour for each type, can point the way to them, and to supplies nearby. The label of a body says whether it has anything on it. The tracker is off at first; turn it on in Settings → VR. [How it works](https://github.com/pytor19/DeusExXR/blob/master/README.md#completion-tracker)
- **New look:** DeusExXR has its own icon and pictures instead of the original game's. They were made with AI.
- **New versions:** a short message in the game tells you when there is one.
- **Vibration:** weapons and tools vibrate mainly the right controller. Damage, landings, explosions and heavy footsteps vibrate both.
- **Comfort:** the view no longer bobs as you walk, or shakes when something heavy steps nearby.
- With empty hands, the right trigger uses and opens things, just like A. While you carry a box or another object, it throws it. A sets it down gently.
- Hold A to put the held item away. A tap that just misses something no longer does that.
- Items on the floor are easier to pick up: your reach now also counts from your hand.
- The game pauses while an item or augmentation wheel is open.
- The text and skip prompt of cutscenes sit lower, where they are easier to read.

## New on the Quest

- The app goes straight into the game. The launcher is gone, and with it the downloads from Steam and GOG. New players [copy the game files](https://github.com/pytor19/DeusExXR/blob/master/README.md#3-copy-your-game) to the headset themselves.
- The download is a third smaller.
- Electric arcs and laser beams no longer vanish after you look away from them.

**Updating:** install it over the old version. Your game files, saves and settings stay.

## Good to know

- This is an alpha. The whole game has not been played through in VR yet, so keep several saves.
- The Quest version was tested on a Quest 3 only.
- The PC version was tested with a Quest 3 over Steam Link, the Steam copy of the game and an AMD graphics card. Other headsets, Index controllers, the GOG copy and NVIDIA cards are untested, so reports are welcome.
- Weapons are held in the right hand. There is no left-handed mode yet.
- PC and Quest saves are separate.

## Help

Ask a question or report a problem in [Discussions](https://github.com/pytor19/DeusExXR/discussions).

## Thanks

OpenDE by jarmitage99, OpenDE-Android by JMAccorsi, Deus Ex VR for PC, and DXController by dsgls. Made with the help of AI tools.
