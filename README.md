# Cyberpunk 2077 3D: Braindance Edition (3DBD)

![Cyberpunk 2077 3D: Braindance Edition](docs/promo.jpg)

Play Cyberpunk 2077 in **real stereoscopic 3D** on any **3D display or VR headset with SBS support**: the game's
own stereo renderer on a big virtual screen, not a depth-map effect.

**Not VR: no head tracking, no motion controls!** You look at a 3D screen.

Download: [Nexus Mods](https://www.nexusmods.com/cyberpunk2077/mods/36323) or
[GitHub releases](https://github.com/vl3c/cyberpunk2077-3d-braindance-edition/releases).

## What it does

Patch 2.5's 3D Mode, built for a glasses-free 3D monitor, gives the world and HUD real depth, but needs that
monitor's software. This mod:

1. Provides a small stand-in for that software (its 3D SDK), unlocking **3D Mode** on a normal monitor.
2. Enables a hidden engine option (`SBSDebug`) to draw the eyes **side by side**, not interlaced for the
   monitor's lenticular panel.
3. Makes **menus readable**. The game draws menus, the map and loading screens as one flat picture split across
   the eyes; the mod squeezes it into each half.
4. Lets the game's own **DLSS, FSR and XeSS Frame Generation** run in 3D Mode (the game turns it off there, because
   the 3D monitor it was made for can't use it). FSR4 and XeSS are untested.
5. Gives the **weapon real depth** (the game draws it flat), as much as **Weapon Depth** sets. It stays flat with
   path tracing, RT Lighting or RT shadows on, because their light and shadows on it would differ between the eyes;
   RT Reflections keeps the depth.
6. Turns off the **effects that ghost in 3D** (Depth of Field, Lens Flare, Motion Blur, Vignette, HUD blur and lens
   bend) when you switch 3D Mode on in the menu. Change any back if you like.
7. Adds **[Fixed 3D](#fixed-3d)**, off by default, for VR headsets, 3D glasses and 3D depth enthusiasts: one real eye
   gap and one screen distance instead of stereo that re-aims every frame, so the world keeps its scale. On a headset
   it's much closer to VR.
8. Adds **[Full SBS](#full-sbs)** for ultrawide virtual displays, such as 3D glasses that take 3840x1080: each eye
   gets a whole, undistorted 16:9 picture, HUD, menus and loading screens included.

No game files are modified: the game loads the stand-in DLL through its own 3D support. The menu fix, frame
generation, weapon depth, effects switch, Fixed 3D and Full SBS hook a few game functions through RED4ext.

## Requirements

- Cyberpunk 2077 **2.51** on Windows 10 or 11. Tested on Epic; Steam and GOG untested. On patch 2.5, keep 0.6.0.
- [RED4ext](https://www.nexusmods.com/cyberpunk2077/mods/2380) **1.32 or newer**, or the setup script
  ([No RED4ext](#no-red4ext)): then only 3D Mode and side by side work.
- A headset with **half-SBS support**, a 3D TV or monitor with an SBS mode, or 3D glasses that take **full SBS**
  (3840x1080). Tested: Quest 3 with Virtual Desktop; full SBS on a 5120x1440 screen, not on glasses yet.
- For Fixed 3D's settings page: [Mod Settings](https://www.nexusmods.com/cyberpunk2077/mods/4885), which also needs
  redscript. Optional: without it, Ctrl+F8 still switches Fixed 3D, with the default settings.
- For frame generation: DLSS on an RTX 40 (up to 2x) or RTX 50 (up to 6x), tested on RTX 50 (RTX 40 should work);
  or FSR3 on any GPU (2x), tested on an NVIDIA card. FSR4 (RX 9000) and XeSS (Intel Arc) are untested.
- **Own a glasses-free 3D monitor the game supports?** With its software installed, the mod keeps the monitor's own
  3D and adds Fixed 3D to it (untested on such a monitor). Frame generation, weapon depth and the menu fix stay off
  there, as in the game. For side by side on that PC instead, set **Output** to **Half SBS** in Mod Settings.

## Install

1. Install RED4ext, then this mod (Vortex, or extract into the game folder with `bin`, `engine`, `red4ext` and `r6`).
2. Turn on **3D Mode** in the video settings. The screen shows two images side by side.
3. In your headset, view the PC screen as **half side-by-side** 3D (Virtual Desktop: the desktop screen's 3D
   mode, Half SBS). The game must run on the monitor the headset shows, set as the Windows main display (see
   Troubleshooting).

The mod sets itself up at every game start. For 2D, turn 3D Mode off in the game's video settings.

## Settings

- In game: **Depth** (0.5 to 1.0 suits a headset), **Weapon Depth**, **Motion Comfort** and **Preset**.
- **More 3D depth:** lower the game's **Field of View** (Graphics settings), e.g. 90 to 80 (step 7 of the
  recommended setup).
- **Output** (Mod Settings, 3D Braindance Edition): **Auto** (full SBS in a window at least 3 times as wide as high,
  half SBS otherwise), **Half SBS** or **Full SBS**. Switches at once. On a PC with a glasses-free 3D monitor's
  software, Auto keeps the monitor's own 3D, and changing to or from it needs a game restart.
- `bin\x64\Braindance3D\Braindance3D-Settings.ini`: log level, 3D monitor (`Monitor`), output (`[Display] Output`), menu fix (`[Menus] Squeeze = auto` or `off`).
- In half SBS each eye gets half the horizontal resolution, so **higher resolution looks sharper**. Rendering twice
  lowers the frame rate versus 2D.
- Stereo 3D can strain your eyes: take breaks or lower Depth.

## Fixed 3D

The game re-aims its stereo every frame, for a 3D monitor on a desk, so the world's scale changes from scene to scene.
Fixed 3D keeps one real eye gap and one distance to the screen, the way VR does. It's for **VR headsets, 3D glasses and
3D depth enthusiasts**: anyone viewing a large virtual screen, or a real 3D screen such as a projector. Tested on a
Quest 3 with Virtual Desktop. Off by default.

- **Turn it on:** Mod Settings, **3D Braindance Edition**, **Fixed 3D**, then Apply. Works with the game running.
- **Compare:** **Ctrl+F8** switches it on and off in game, not in menus, and the picture shows FIXED 3D ON or OFF for two
  seconds (not with `Squeeze = off`). It lasts until you press Apply (or Mod Settings' `user.ini` changes) or restart; the page keeps
  the saved setting.
- **Your IPD:** the real distance between your eyes, 65 mm for most people.
- **Depth** (or the Preset) scales your IPD: Comfort 0.43x, Balanced 0.71x, Immersive 1x (true scale), Extreme 1.67x,
  Depth 1.0 2x. More stretches the 3D depth around the screen.
- **Screen size:** where Virtual Desktop's size slider is. 0% feels like the back row at the 3D cinema (30 m), 100% like
  the front row (5 m). It slides the two pictures and doesn't change the depth between things, so it also moves how far
  apart distant things are on the screen. Water reflections were checked down to 7.5 m (about 75%).
- **A real 3D screen** (projector, 3D TV, 3D monitor): go past 100% until the screen feels as far as you sit from it:
  125% is 3.2 m, 150% is 2 m, 175% is 1.3 m, 200% is 0.8 m. Then set the depth with Depth, often well below Immersive:
  distant things should be no further apart on the screen than your eyes. On raster, closer than 7.5 m, water
  reflections can be off in one eye unless Depth is very low (about 0.25x at 2 m, 0.1x at 0.8 m); RT Reflections helps.
- **Field of View:** 90 looked most natural on a large curved screen filling the headset's view; for true scale, match
  it to how much of your view the screen fills. Your choice: the mod never changes it.
- **Weapon Depth** still sets the weapon's depth. Motion Comfort does nothing in Fixed 3D.
- **Without the page**, or for values past its sliders: edit `red4ext\plugins\mod_settings\user.ini` in the game
  folder, section `[BraindanceFixedStereo]`: `Fixed = true`, `EyeGapMm` (0 to 300) and `DisplaySize` (0 to 200). The mod
  reads it within a second or two, with the game running. The page may pull a value back into its slider's range when
  you next press Apply there.

**No comfort limits.** The game's own mode holds distant things to about 0.6% of the picture and close things to about
0.7%; Fixed 3D doesn't, so that the scale can stay true. Close things separate much more, and a high Depth on a large
screen makes distant things need your eyes to turn outward. If your eyes ache, lower Depth or Screen size, or take a
break. On a real 3D screen, a Screen size farther away than you sit brings the world far out of the screen: go past
100% (see above).

While aiming, the game fades to flat, as it does without Fixed 3D. The HUD stays at the screen's depth, so close things
come in front of it.

## Full SBS

Some 3D glasses (Viture's, for example) show 3D only from **full SBS**: a 3840x1080 picture holding two whole
1920x1080 eyes. In half SBS each eye is squeezed to half width and stretched back by the viewer; in full SBS each eye
is a normal 16:9 picture, so nothing is stretched.

- **Turn it on:** run the game at the glasses' full SBS resolution (3840x1080) with 3D Mode on. Output = Auto picks
  full SBS in a window at least 3 times as wide as high; Output = Full SBS picks it from twice as wide (and half SBS
  below that, so 1920x1080 in 2D stays as it is).
- **Each eye** sees the world, the HUD and the markers as in a normal 16:9 game. Menus and the map show the middle of
  the window in each eye, 1:1 (a little smaller, with bars above and below, in a window narrower than two 16:9 eyes,
  like 3840x1200). The game's own ultrawide view is narrowed to one eye's, so the vertical field of view
  stays the game's.
- **Photo mode** shows the whole window in each eye, at half size with bars above and below, so its key hints at the
  sides stay in view (photo mode is 2D in 3D Mode).
- **Loading screens and the intro** are drawn flat in a window wider than 16:9, so each eye shows them whole (with the
  menu squeeze on, the default). The game's own 3D swaps their halves there, with or without this mod.
- **Virtual Desktop** can't show full SBS: it treats the wide picture as one screen. Keep half SBS there.
- Overlays drawn over the whole window (FPS counters and the like) land off the middle of each eye.
- Tested at 5120x1440 (the same shape as 3840x1080) by screenshots, not on glasses yet: please report how it looks.

## Recommended setup (Quest 3 + Virtual Desktop)

1. **4K screen.** Run the game borderless at 3840x2160 on a primary 3840x2160 virtual monitor (virtual display
   driver): 1920x2160 per eye. Virtual Desktop streams at most 3840x2160 per screen, so higher doesn't help. Or
   use NVIDIA DLDSR 2.25x on a 1440p monitor.
2. **Half SBS, matching refresh rates:** in Virtual Desktop, use Half SBS for the desktop screen and stream at
   the virtual monitor's rate (both 72 or both 90 Hz). Faster frames are dropped; a mismatch judders.
3. **Path tracing with DLSS Performance** (Balanced with headroom). DLSS renders the whole SBS frame at 1920x1080
   internally, so each eye starts from 960x1080. The weapon then stays flat; for weapon depth, turn path tracing
   off (RT Reflections alone is fine).
4. **Frame generation:** pick **DLSS** Frame Generation in the game's graphics settings and restart the game (DLSS-G
   loads only at start). It stays on with 3D Mode (needs RED4ext and an RTX 40 or 50).
   - Otherwise pick **FSR3** (2x, tested on an NVIDIA card), or on an RX 9000 **FSR4**, or on an Intel Arc **XESS**,
     and restart the game. FSR4 and XeSS are untested: if the picture looks wrong, use FSR3 and please report it.
   - [OptiScaler](https://github.com/optiscaler/OptiScaler): install it as `winhttp.dll` (RED4ext and Cyber Engine
     Tweaks use `winmm.dll` and `version.dll`) and use one frame generation, not both. Its FSR or XeSS frame
     generation is untested in 3D. To keep the game's DLSS frame generation with OptiScaler's upscaling, set
     `FGInput = nofg` and `FGOutput = nofg` in `OptiScaler.ini` (with `FGOutput = DLSSG` the game drops DLSS from its
     list).
5. **Multiplier:** refresh rate / multiplier = the base frame rate needed; input lag follows it. We find 24+ playable
   for a screen you look at; many want 40+. RTX 40 stops at 2x; 3x+ needs RTX 50.
   - RTX 50: 72 Hz 3x needs 24; 90 Hz 3x needs 30; 120 Hz 4x needs 30.
   - RTX 40: 72 Hz 2x needs 36; 90 Hz 2x needs 45.
6. **Video memory:** 4K, path tracing and a high multiplier can fill even a 16 GB card. If the base rate collapses,
   lower texture quality or the multiplier. Photo mode (which turns frame generation off) can push it over and leave
   the frame rate low afterwards; restart the game if it doesn't recover.
7. **Field of View:** a flat image looks natural only when the game's FOV matches how much of your view the screen
   fills. Too wide, and everything looks small and far away and swells at the edges. With a large Virtual Desktop
   cinema screen, 80 looks much better than 90 in the game's own 3D; go lower on a smaller or more distant screen.
   With [Fixed 3D](#fixed-3d), 90 looked most natural on a screen filling the view.
8. **Effects that ghost in 3D** differ between the eyes. When you switch 3D Mode on in the menu, the game turns off
   Chromatic Aberration and Film Grain, and the mod turns off Depth of Field, Lens Flare, Motion Blur and Vignette
   (Graphics) and turns on Remove HUD Visual Effects and Remove HUD Lens Distortion (Accessibility, Interface). Change
   any back if you like; the next switch to 3D in the menu redoes it.

## Troubleshooting

Logs: `braindance3d.log`, `Braindance3D-autosetup.log` and `Braindance3D-hooks.log` in `bin\x64\Braindance3D`
(`%LOCALAPPDATA%\Braindance3D` if the game folder is read-only).

- **Crash or no start after install or a game update:** disable the mod and report your game version.
- **3D Mode greyed out or missing:** check RED4ext and the autosetup log. The game offers 3D Mode only when its
  **Monitor** video setting is 1, the Windows main display. This is the game's own rule, and it applies to the 3D
  monitor the mode was made for too. To play on glasses or a display that isn't the main one, make that display the
  main display in Windows (Settings > System > Display: select it, then tick Make this my main display), then pick
  Monitor 1 in the game. If 3D Mode is still greyed out on Monitor 1, set `Monitor = primary` in
  `Braindance3D-Settings.ini`.
- **3D Mode greyed out on a second screen on Linux (Proton):** the game's Monitor 1 is the first screen Wine lists, which
  may not follow your desktop's primary screen. Run the game in gamescope so it sees only one screen: Steam launch
  options `gamescope -W 3840 -H 1080 -w 3840 -h 1080 -- %command%` (change both sizes to your glasses' full SBS
  resolution; Heroic and Lutris have a gamescope option in the game's settings). Move the gamescope window to the
  glasses, press Super+F for fullscreen, then pick Monitor 1 in the game. Or turn the other screen off while playing,
  so only the glasses are left.
- **Menus look wrong:** set `[Menus] Squeeze = off` and report with the hooks log.
- **Overlays look split in 3D:** Cyber Engine Tweaks' overlay during gameplay (fine over a game menu, so pause
  first), and OptiScaler's menu and FPS counter always. Turn 3D Mode off to use them; it switches live.
  `FpsOverlayPos = 0` in `OptiScaler.ini` keeps the counter readable in the left eye.
- **No DLSS in the game's Frame Generation list with OptiScaler:** set `FGInput = nofg` and `FGOutput = nofg` in
  `OptiScaler.ini`.
- **Depth inside out:** use your viewer's swap-eyes option.
- **Fixed 3D strains your eyes:** lower Depth or Screen size, see [Fixed 3D](#fixed-3d).
- **No 3D Braindance Edition page in Mod Settings:** check that `r6\scripts\Braindance3D\FixedStereo.reds` is in the game
  folder and redscript is installed.

**Bugs:** report via [GitHub issues](https://github.com/vl3c/cyberpunk2077-3d-braindance-edition/issues) or the
Nexus Bugs tab with game version and store, GPU, how you view the 3D, and logs at `Level = 2` (settings ini).
Logs contain folder paths, which can include your Windows user name.

## No RED4ext, uninstall and other details

- **Registration:** the RED4ext plugin writes one per-user registry key, `HKCU\SOFTWARE\Samsung\Odyssey3DHub`,
  pointing the game at the SDK. Neither plugin nor script replaces the 3D monitor's
  own software.
- <a id="no-red4ext"></a>**No RED4ext:** from the full zip on
  [GitHub releases](https://github.com/vl3c/cyberpunk2077-3d-braindance-edition/releases) (Nexus omits the
  scripts), double-click `bin\x64\Braindance3D\Install-Braindance3D.bat` once, not as administrator. Rerun only if
  you move the game.
- **Uninstall:** remove the mod in Vortex, or delete its files including `red4ext\plugins\Braindance3D`. The
  leftover registry key points at a missing folder, so the stand-in is no longer found. To remove the key, run
  `Uninstall-Braindance3D.bat` (full zip) after removing the plugin.
- **Real 3D monitor owners:** with RED4ext, 3D Mode keeps the monitor's own output (Output = Half SBS or Full SBS for
  side by side); without RED4ext, the engine ini switches it to side by side. After `Install-Braindance3D.bat -Force`, run the uninstaller before deleting the mod to restore the monitor
  software's setting.
- **Mod Organizer 2** isn't supported yet: the game needs the DLL in a real folder.
- **Other games:** the registry key isn't per game. The stand-in only works in `Cyberpunk2077.exe`; if another
  game for that 3D monitor misbehaves, uninstall before playing it.

## How it works and building

See [docs/TECHNICAL.md](https://github.com/vl3c/cyberpunk2077-3d-braindance-edition/blob/main/docs/TECHNICAL.md).
Build: `./build.sh` (MinGW-w64), or `./build.sh dist` for release zips. Tests: `tests/README.md`.

## Legal

This is an unofficial fan work and is not approved or endorsed by CD PROJEKT RED. It is not affiliated with,
endorsed by or supported by Samsung. Use it at your own risk: it changes how the game renders. The
`Odyssey3DSDK.dll` in this mod is not Samsung's SDK. It is an independent program written from scratch, and its
interface was worked out from how the game calls it, solely so that it can work with the game. It contains no
code, headers or binaries from CD PROJEKT RED or Samsung.

CD PROJEKT®, Cyberpunk® and Cyberpunk 2077® are registered trademarks of CD PROJEKT S.A. Samsung, Odyssey and
Odyssey 3D are trademarks of Samsung Electronics Co., Ltd. Meta Quest is a trademark of Meta Platforms, Inc.

Released under the [MIT License](LICENSE).
