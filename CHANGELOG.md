# Changelog

## Unreleased

- README and Nexus page, Troubleshooting: on Linux (Proton), run the game in gamescope to get 3D Mode on glasses that
  are a second screen. The game's Monitor 1 is the first screen Wine lists, which may not follow the desktop's
  primary screen (with native Wayland Proton, Wine takes the screen at the top left of the layout). In gamescope the
  game sees only one screen, so it is Monitor 1. Confirmed by a Nexus user with Viture glasses on CachyOS; making the
  glasses primary or moving them to the top left didn't work for them.

## 0.6.2 (2026-12-25)

- Full SBS: the map's icons no longer drift away from the places they mark while the map is dragged. In menus and
  other flat frames (the map, loading screens, photo mode) the game's camera keeps the window's shape; before, it was
  built for one eye there too, which put each map icon twice as far from the middle of the screen sideways as the
  place it marks, so the icons slid off their places as the map was dragged. Photo mode's picture is no longer
  stretched to twice its width either. Loading screens, the inventory and the 3D world look the same as
  before. Tested in game on 2.51 (2560x720). Needs the menu squeeze in auto mode (the default). Reported by a Nexus user with a 3D
  projector, who also found the fix in their own build.

## 0.6.1 (2026-12-24)

- Support for game patch 2.51 (needs RED4ext 1.32 or newer; on patch 2.5, keep 0.6.0). 2.51 changed the game code
  the plugin hooks, so on 2.51 0.6.0 kept only the menu squeeze: frame generation in 3D, the weapon's depth, screen
  effects off on the 3D switch, Full SBS, the HUD in Full SBS, loading screens and Fixed 3D work again. Frame
  generation in 3D now comes from a change of three bytes in the game's per-frame feature check while side by side is
  on (2.51 inlined the function that was hooked). 2.51 places the weapon's two eye cameras itself, so the weapon's
  plane hook is gone. Tested on 2.51 with automated in-game runs in half SBS (1920x1080) and full SBS (2560x720).
- The settings ini no longer has `[Stereo] WeaponDistance`: it has no effect in 2.51. With nothing left in it to
  change live, the settings ini is read only at start; Mod Settings' `user.ini` is still read again when it changes.
- Photo mode in full SBS: each eye shows the whole picture with photo mode's key hints, fitted to the eye's width with
  black bars above and below. Before, each eye showed only the middle 16:9 part, as for menus, which cut off the key
  hints at the sides and a quarter of the photo on each side. Half SBS is unchanged.
- README and Nexus page: RED4ext 1.32 or newer. README, Nexus page, settings ini and TECHNICAL.md: 3D Mode needs the game's Monitor setting at 1, the Windows main
  display. The game checks for Monitor 1 before it offers 3D Mode, also on the 3D monitor it was made for. Glasses or
  a headset display on Monitor 2 or higher must be made the Windows main display.
- Full SBS: menus keep the game's own layout for the HUD and notification layers, so the quantity picker (crafting,
  buying) is no longer pushed to the left edge and half hidden. The map's icons drifting while the map is dragged
  is likely the same cause and likely fixed too. In the 3D world the HUD is laid out one eye wide as before. Tested
  in game on 2.51. Needs the menu squeeze in auto mode (the default). Reported by a Nexus user with a 3D projector.
- Fixed 3D: Screen size goes on past 100% (5 m), up to 200% (0.8 m), for real 3D screens such as a projector or a 3D
  TV a few metres away (150% is 2 m). The curve is the same, so a saved size keeps its distance. Tested in game on 2.51.
  Asked for by a Nexus user with a 135" projector. A size over 100% read by an older version falls back to 50%.
- README: Fixed 3D's settings can also be edited in Mod Settings' `user.ini`, read live, including values past the
  sliders (IPD up to 300 mm).

## 0.6.0 (2026-11-15)

- Full SBS for ultrawide virtual displays, such as 3D glasses that take a 3840x1080 picture (two whole 1920x1080
  eyes). Each eye gets a normal, undistorted 16:9 picture: the world (the game's vertical field of view is kept), the
  HUD, notifications and world markers, menus and the map (the middle of the window, 1:1). Tested on a 5120x1440
  screen (the same shape) with DLSS frame generation, path tracing and raster; not on glasses yet.
- The Output dropdown in Mod Settings has Auto, Half SBS and Full SBS, and switches at once, no restart (except to or
  from a glasses-free 3D monitor's own output). Auto picks full SBS in a window at least 3 times as wide as high, half
  SBS otherwise; Full SBS picks it from twice as wide, so 1920x1080 in 2D stays half. In the settings ini:
  `[Display] Output = fullsbs`.
- Loading screens and the intro are drawn flat in a window wider than 16:9 in 3D Mode, so each eye shows them whole. The
  game's own 3D swapped their halves there and showed the world between them (white at start), with or without this
  mod; 16:9 windows are unchanged. This needs the menu squeeze (on by default).
- Menus in a full SBS window narrower than two 16:9 eyes (3840x1200, say) are shown whole and a little smaller in each
  eye, with black bars above and below.
- Virtual Desktop can't show full SBS (it shows the wide picture as one screen): keep half SBS there.
- README, Nexus page and TECHNICAL.md: full SBS.

## 0.5.1 (2026-11-06)

- Glasses-free 3D monitors: when the monitor's own software is installed (the mod never replaces it), 3D Mode now uses
  the game's own output for the monitor instead of side by side. Frame generation, the weapon's depth, the screen
  effects switch and the menu fix keep the game's rules there. Untested on such a monitor.
- Fixed 3D also works on that output (untested on such a monitor). The weapon stays the game's flat one there, and
  Ctrl+F8's notice shows once in the middle.
- New setting `[Display] Output` in `Braindance3D-Settings.ini`: `auto` (default), `sbs` to keep side by side on such a
  PC, `monitor` for testing.
- New dropdown Output on Mod Settings' 3D Braindance Edition page: Auto (default) or Half SBS, to keep side by side on
  such a PC. It applies when the game starts. Without the monitor's software both give side by side (with
  `[Display] Output` left at `auto`).

## 0.5.0 (2026-11-02)

- Fixed 3D, new and off by default, for VR headsets, 3D glasses and 3D depth enthusiasts (tested in game on a Quest 3 with
  Virtual Desktop, on a large cinema screen). The game re-aims the stereo every frame for a 3D monitor on a desk, so the world's
  scale changes from scene to scene. Fixed 3D keeps one real eye gap and one distance to the screen, so the world keeps
  its scale, closer to VR. Turn it on in Mod Settings, 3D Braindance Edition: Fixed 3D, Your IPD and Screen size. Ctrl+F8
  switches it on and off in game to compare, and the picture says which.
- With Fixed 3D on, the game's Depth setting scales your IPD: Immersive is true scale (use FoV 90 or so), Comfort and
  Balanced are flatter, Extreme is stronger. Weapon Depth still sets the weapon's depth. Motion Comfort does nothing,
  because it works on the game's own separation.
- Fixed 3D has none of the game's comfort limits. Things up close separate much more than in the game's own mode, and
  a high Depth on a large screen makes distant things need your eyes to turn outward. It's made for a large virtual
  screen: on a 3D TV the world comes far out of the screen. If your eyes ache, lower Depth or Screen size.
- Needs RED4ext. Its settings page needs Mod Settings and redscript; without those, Ctrl+F8 still switches it, with the
  default settings.
- New file: `r6\scripts\Braindance3D\FixedStereo.reds`. A manual install also needs the `r6` folder.
- README and Nexus page: shorter.
- New name: **Cyberpunk 2077 3D: Braindance Edition** (**3DBD**), was 3D Braindance Edition. File, folder and
  setting names stay the same, so updating over an older version works as before.

## 0.4.0 (2026-11-01)

- The weapon has real depth in 3D (tested in game). The game draws your arms and gun from one point for both eyes,
  so they looked flat; a new RED4ext hook gives each eye its own view, as far apart as Weapon Depth sets.
- With path tracing, RT Lighting, RT Sun Shadows or RT Local Shadows on, the weapon stays flat as in the game and
  Weapon Depth counts as 0 (the setting keeps its value). Why: the game lights and shadows the weapon as if both eyes
  saw it from one place, so with these on each eye got different light or shadows on it (tested in game). Fixing that
  would mean replacing the game's shaders, which the mod doesn't do. RT Reflections looked right in both eyes, so it
  keeps the depth.
- Switching 3D Mode on in the menu also turns off Depth of Field, Lens Flare, Motion Blur and Vignette, and turns on
  Remove HUD Visual Effects and Remove HUD Lens Distortion (tested in game). Why: they differ between the eyes in side
  by side. Nothing is locked: change any back if you like; they're switched again the next time you switch 3D Mode
  on in the menu.
- Upscaler jitter stays as the game has it. Why: matching it to each eye's half (found by the Cyberpunk VR port) made
  foliage and NPCs shimmer more in game.
- Weapon depth and the effects switch work only while SBSDebug is on and check the game's code first: if a game
  update changed it, that part turns itself off (the weapon stays flat, the effects stay as they are). The log names
  every change they make.
- README and Nexus page: weapon depth and the effects switch in the feature lists, the effects that ghost in 3D and
  how to turn them off, FSR4 on an RX 9000 (pick it and restart the game), FSR4 and XeSS frame generation marked
  untested, and the Field of View slider is in the Graphics settings.
- Changelog 0.3.1: FSR 3.1 was tested on an NVIDIA card only.

## 0.3.1 (2026-10-31)

- The game's FSR 3.1 frame generation now works in 3D Mode too (any GPU, tested on an NVIDIA card only; pick FSR3,
  then restart the game: the game fixes its frame generation at start, as with DLSS). FSR 4 frame generation (RX 9000)
  is allowed too, through the same code, but untested. Same hooks as DLSS: the FSR part checks the game's code first,
  and if it changed, only FSR keeps the game's rule.
- The game's XeSS frame generation (Intel Arc) is allowed in 3D Mode too, untested (pick XESS, then restart the
  game). Same hooks again: the XeSS part checks the game's code first, and if it changed, only XeSS keeps the game's
  rule.
- The SBSDebug setting is read with a volatile read, so the compiler can never reuse an earlier read of it.
- README and Nexus page: lower the game's Field of View (e.g. 90 to 80) for life-sized, deeper 3D.
- Technical notes and source comments now say what the reported panel size really feeds (one parallax limit), that
  the reported eye positions don't set the eye separation, and how Depth maps to it.
- Technical notes: the "Ideas for later" section is gone: FSR and XeSS frame generation in 3D Mode are done, and full
  SBS and head tracking are out of scope.

## 0.3.0 (2026-10-30)

- The game's own DLSS frame generation now works in 3D Mode: 3D Mode no longer turns Frame Generation off or greys
  it out, and the renderer keeps DLSS-G on side-by-side frames. Needs RED4ext; choose DLSS frame generation and
  restart the game once (RTX 40 or 50). FSR and XeSS frame generation still turn off in 3D Mode, as does Frame
  Generation on PCs without DLSS frame generation. Done with four small hooks that
  check the game's code first and do nothing if it changed; a real 3D monitor keeps the game's rule.
- The menu squeeze works with the game's DLSS frame generation on (Streamline then wraps the game's D3D12 queue; the
  squeeze uses the native one).
- The menu squeeze now follows the game's own 3D Mode switch. Before, it guessed from display re-checks, and a
  resolution change could flip it, so menus were squeezed in 2D and not in 3D.
- The RED4ext plugin's log is now `Braindance3D-hooks.log` (was `Braindance3D-menus.log`).
- The auto-setup log in `%LOCALAPPDATA%\Braindance3D` (used when the game folder is read-only) now starts over past
  256 KB, like the one in the game folder.
- With OptiScaler's `FGOutput = DLSSG`, the game drops DLSS from its Frame Generation list. Setting `FGInput` and
  `FGOutput` to `nofg` brings it back (README).
- Known limitation: overlays drawn over the game look split in 3D (fine in 2D): Cyber Engine Tweaks' overlay during
  gameplay (fine over a game menu), and OptiScaler's menu and FPS counter always.

## 0.2.0 (2026-10-29)

- Menus, the map and loading screens are readable in 3D: the flat picture is squeezed into each half of the
  side-by-side image, so both eyes see the same screen, only while 3D Mode is on (needs RED4ext; `[Menus] Squeeze`
  in `Braindance3D-Settings.ini`). The RED4ext plugin now hooks the game's present to do this.
- Turning 3D Mode off in the game's settings now really turns side-by-side off (before, the mod's engine ini
  forced stereo on).
- The stand-in now reports a real 27" panel size (59.77 x 33.62 cm) instead of 10000. No visible change in testing;
  it's what the game's 3D Mode was tuned on.
- README: recommended setup for Quest 3 and Virtual Desktop (4K virtual monitor, matching refresh rates,
  DLSS Performance with path tracing, frame generation through OptiScaler).

## 0.1.0 (2026-10-28)

First release.

- Odyssey 3D SDK stand-in that unlocks the game's 3D Mode on an ordinary monitor (by default the monitor the
  game window is on; `Monitor = primary` in `Braindance3D-Settings.ini` uses the primary monitor). It only
  works inside `Cyberpunk2077.exe`.
- Engine ini that makes 3D Mode draw both eyes side by side (half-SBS).
- RED4ext plugin that sets the mod up automatically at every game start, so mod-manager installs need no
  extra step. It never replaces Samsung's Odyssey 3D Hub.
- Per-user installer and uninstaller for setups without RED4ext (one registry key, no admin rights). The installer won't replace
  Samsung's Odyssey 3D Hub unless forced; the uninstaller restores it.
- FOMOD metadata so Vortex installs the files where they belong.
- Two downloads: the Nexus zip for RED4ext setups, and the full zip on GitHub that adds the setup scripts.
- Logging: `braindance3d.log` (levels 0 to 2) and `Braindance3D-setup.log`.
