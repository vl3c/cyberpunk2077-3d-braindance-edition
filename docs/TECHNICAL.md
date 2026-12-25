# How it works

## The game side

Cyberpunk 2077 2.51 (`Cyberpunk2077.exe` 3.0.88.65183; 3D Mode came with 2.5) has a full stereo renderer for
Samsung's Odyssey 3D monitor: right-eye render targets, stereo ray tracing and stereo UI depth. At startup it:

1. Reads `HKCU\SOFTWARE\Samsung\Odyssey3DHub`, value `InstallPath` (fallback `C:\Program Files\Odyssey 3D Hub`).
2. Loads `<InstallPath>\GameLauncherData\core\Odyssey3DSDK.dll` and calls `create_odyssey3d_factory_instance`.
3. Asks the factory for a device and checks that the device reports a display that is available and matches
   the output the game's Monitor setting picks (below). If any step fails, the 3D Mode setting stays greyed out.

The game also offers 3D Mode only when its `OutputMonitor` video setting (Monitor in the menu) is 1. Its 3D options
update reads that setting, asks the renderer whether output `Monitor - 1` (DXGI `EnumOutputs` on the game's adapter)
is the 3D monitor (`IsAvailable`, then `GetMonitorRect` must equal that output's desktop rectangle), and then also
requires `Monitor - 1 == 0`. Monitor 1 is the Windows main display (DXGI lists it first on the GPU that drives
it), so with this stand-in 3D Mode needs the
headset's or glasses' display to be the main display. The stand-in can't change this rule; only a patch to the
game's code could. Seen in 2.51 (3.0.88.65183): the renderer's monitor check at renderer vtable offset `+0x470`
(`+0x468` in 2.5) and the 3D options update at RVA `0x5EFC80`, whose `test ebx, ebx` at `0x5EFE53` (and `jne` after
it) is the Monitor 1 check. When the check fails, the update greys 3D Mode out and turns stereo off.

The hidden engine config group `Odyssey3D` (set in `engine\config\platform\pc\braindance3d.ini`) controls the output:

| Option | Default | This mod | Meaning |
| --- | --- | --- | --- |
| `OverrideEnabled` | false | false | When true, the engine takes stereo on/off from `StereoEnabled` below instead of the user setting |
| `StereoEnabled` | true | true | Stereo rendering, used only when `OverrideEnabled` is true |
| `SBSDebug` | false | true | Present both eyes side by side instead of handing them to the SDK's weaver |

With `OverrideEnabled` off, the 3D Mode toggle in the game's settings decides whether stereo is on: turning it
off gives the normal 2D picture, live, and `SBSDebug` still applies when it is on. With the override on (0.1.0),
stereo stayed on whatever the toggle said.

Other options in the group (not changed): `WeaponConvergenceDistance` (0.5, no longer read by 2.51's code), `AO/StereoMod` (true),
`AO/NoDownsampleThreshold` (1440), `Dynamic3DSettings/EnableWidgetDepth` (true), `WidgetDepthValue` (0.008),
`AimIpdCooldownMS` (150, the fade time of both eye separations). The user settings live in `/video/display`:
`Odyssey3D_StereoEnabled`, `Odyssey3D_Preset`, `Odyssey3D_Strength` (Depth), `Odyssey3D_WeaponStrength`,
`Odyssey3D_MotionComfort`.

**Depth.** The game turns Depth into a strength `s` with a hard ceiling: `s = Depth / 0.7` up to Depth 0.7 (so
`s` is 1.0 there), then it climbs to 2.0 at Depth 1.0, and values past 1.0 do nothing. The eye separation (in
metres) starts at `near × s / 19.75`, is capped at `min(0.1 × s, 0.3)` and is then lowered by comfort limits; the
eye positions the SDK reports don't enter it. For a stronger 3D effect than Depth 1.0, lower the game's **Field of
View**: in Virtual Desktop, 90 to 80 made the world look life-sized and the depth much stronger.

## The SDK interface

Worked out from the game's call sites; only what the game uses is implemented (`src/braindance3d_sdk.c`). All
objects are C++-style: a pointer to a vtable, Microsoft x64 calling convention.

Exports: `create_odyssey3d_factory_instance()` (returns the factory, or NULL in any process other than
`Cyberpunk2077.exe`, because the registry key is shared by every game with Odyssey 3D support),
`destroy_odyssey3d_factory_instance(factory)`, and `braindance3d_version()` (a version string, for diagnostics).

| Object | Slot (vtable offset) | Implemented as |
| --- | --- | --- |
| factory | 0 (+0x00) `CreateDevice(Device** out)` | heap device, returns `out` |
| factory | 2 (+0x10) `CreateWeaver(shared_ptr* ret, device, ID3D12Device*, allocator, ?, 0, 0, HWND)` | logging weaver in an MSVC `std::shared_ptr` |
| device | 1 (+0x08) `GetEyePosition(float3* out, int eye)` | ±32 mm, 0, 600 mm. Called for both eyes every stereo frame and copied into the eye cameras, but the eye separation isn't computed from it (it comes from Depth) |
| device | 2 (+0x10) `GetResolution(float2* out)` | size of the 3D monitor (cached up to 0.5 s) |
| device | 3 (+0x18) `GetFloat2_18(float2* out)` | 59.77 × 33.62, a real 27" panel in cm. The game keeps x × 0.01 once, at device set-up, as the panel width for one parallax limit (its own default is 0.6141 m). That limit can only lower the separation and stops mattering above about 1.18 m, which is why 10000 and 120 × 67.5 looked the same. The per-frame reads are only copied |
| device | 6 (+0x30) `GetMonitorRect(int64[4] out)` | `{top, left, right, bottom}` of the 3D monitor (always current) |
| device | 9 (+0x48) `Hint48(bool)` | no-op returning 0; called 400 to 900 times a second, result ignored |
| device | 10 (+0x50) `IsAvailable()` | true |
| device | 12 (+0x60) scalar deleting destructor | frees the device |
| weaver | 2 (+0x10) `Weave(w, h, x, y)`, 4 (+0x20) `SetInputViewTexture`, 6 (+0x30) `SetOutputFrameBuffer`, 7 (+0x38) `SetCommandList` | logging no-ops |

The "3D monitor" is the monitor of the game's main window (the foreground window if it belongs to the game,
else the largest visible top-level window of the process, skipping tool, overlay and console windows), or the
primary monitor before that window exists or when `Monitor = primary` is set. None of this sends window
messages, so a busy window thread can't block the game's render threads.

Every other slot of the 32-entry vtables logs its arguments and returns its first argument. In two 5-minute
test sessions the game called only the slots above, about 110 times a second for `IsAvailable` and
`GetEyePosition`. With `SBSDebug` on, it never creates a weaver.

## Files

| Path in the game folder | What |
| --- | --- |
| `engine\config\platform\pc\braindance3d.ini` | The engine options above |
| `bin\x64\Braindance3D\GameLauncherData\core\Odyssey3DSDK.dll` | The SDK stand-in |
| `bin\x64\Braindance3D\Braindance3D-Settings.ini` | Log level, monitor choice, the output (side by side or a 3D monitor's own), the menu squeeze |
| `bin\x64\Braindance3D\Braindance3D-Setup.ps1` | Install, uninstall and status (registry only) |
| `bin\x64\Braindance3D\Install-Braindance3D.bat`, `Uninstall-Braindance3D.bat` | Double-click wrappers |
| `bin\x64\Braindance3D\README.md`, `LICENSE`, `CHANGELOG.md` | Docs |
| `bin\x64\Braindance3D\braindance3d.log`, `braindance3d.old.log`, `Braindance3D-setup.log` | Logs, written at run time (or in `%LOCALAPPDATA%\Braindance3D`) |
| `red4ext\plugins\Braindance3D\Braindance3D.dll` | RED4ext plugin that writes the registry setting at game start, squeezes menus and keeps the game's frame generation (DLSS, FSR or XeSS) in 3D Mode |
| `bin\x64\Braindance3D\Braindance3D-hooks.log`, `Braindance3D-hooks.old.log` | What the menu squeeze and the frame generation hooks did (this run and the previous one) |
| `bin\x64\Braindance3D\Braindance3D-autosetup.log` | What the RED4ext plugin did (appended each start, reset past 256 KB) |
| `r6\scripts\Braindance3D\FixedStereo.reds` | The Fixed 3D page in Mod Settings (needs redscript and Mod Settings; nothing in the game runs it) |
| `fomod\` | Install metadata for Vortex and other FOMOD-aware managers |

## Registration

The game reads the SDK location from the registry, which mod managers can't write. Two things can write it, with
the same rules: never replace another working SDK such as Samsung's Odyssey 3D Hub, and remember what was there.
An `InstallPath` counts as unused only when its folder is missing on a local drive that is present, and Samsung's
default folder has no SDK either. A network path, a missing drive (an offline USB disk), a quoted path or a
value that isn't text is left alone (the script replaces those only with `-Force`, never a non-text value):

- `red4ext\plugins\Braindance3D\Braindance3D.dll` (`src/braindance3d_autosetup.c`): a RED4ext plugin. RED4ext
  loads plugins about 10 seconds before the game looks for the SDK (measured on 2.5 with RED4ext 1.31), so the
  first launch already works. It points `InstallPath` at `<folder of Cyberpunk2077.exe>\Braindance3D`. It also
  installs the menu squeeze (see below).
- `Braindance3D-Setup.ps1` (via the .bat files), for setups without RED4ext. It can also uninstall, and with
  `-Force` replace Samsung's Hub.

Both write these values in `HKCU\SOFTWARE\Samsung\Odyssey3DHub`:

| Value | Meaning |
| --- | --- |
| `InstallPath` | The folder the game loads the SDK from (`<game>\bin\x64\Braindance3D`) |
| `Braindance3D_InstallPath` | The path this mod wrote, to recognise it later |
| `Braindance3D_PreviousInstallPath` | What uninstall restores, or `<none>` |
| `Braindance3D_InstalledBy` | The mod version that installed it |

Both DLLs keep the product name `3D Braindance Edition`, the mod's old name, in their version info. The plugin and
the script compare the stand-in's to tell it from someone else's SDK, so changing it would break existing installs.
The file and folder names (`Braindance3D`) stay for the same reason.

## A glasses-free 3D monitor's own output

On a PC with the monitor's own software installed, the plugin never registers the stand-in (above), so the game loads
the real SDK. The engine ini still turns `SBSDebug` on, which would make the game draw side by side on that monitor
instead of handing the eyes to its weaver. So the plugin picks the output at start-up, from Mod Settings' Output,
`[Display] Output` in `Braindance3D-Settings.ini` and what the registration found (`choose_output` in
`src/braindance3d_autosetup.c`). Mod Settings' Output (`FixedStereo.reds`' `BraindanceOutput`, saved by name as
`[BraindanceFixedStereo] Output` in its `user.ini`) set to Half SBS or Full SBS always keeps side by side; Auto, or
nothing applied yet, leaves it to the table. Mod Settings can't change a page's options per PC, so everyone sees the
dropdown; without the monitor's software every option gives side by side. Output is read again whenever Mod Settings
saves it (`output_reread`), so Auto, Half SBS and Full SBS switch live; to or from the monitor's own output still needs a
restart, since the SDK is chosen at start.

| `Output` | Registration result | 3D Mode shows |
| --- | --- | --- |
| `auto` (default) | another SDK is registered, or the monitor's software is in its default folder | the game's own output for the monitor |
| `auto` | anything else (this mod's stand-in is the SDK, or an error) | side by side: full from a 3:1 window, half below |
| `sbs` | any | half side by side |
| `fullsbs` | any | full side by side from a 2:1 window, half below (see [Full SBS](#full-sbs)) |
| `monitor` | any | the game's own output (for testing: with the stand-in, whose weaver draws nothing, there's no 3D picture) |

For the monitor's output, the 3D Mode handler hook writes 0 to `SBSDebug` (its value byte at `+0x30`) before the handler
runs (`apply_output` in `src/braindance3d_framegen.c`). The handler's first call, at start-up, comes after the engine ini
is applied: the log shows `SBSDebug` on there. The game asks for the weaver only when it draws a stereo frame with
`SBSDebug` off, so this needs nothing else. The var is checked on its own (`find_output_var`: by hash, then its name and
group), so this doesn't depend on the frame generation or weapon checks; without the handler hook it stays on, logged.

With `SBSDebug` off, everything gated on it keeps the game's rules: frame generation stays off in 3D Mode (it would blend
two woven pictures), the weapon stays flat, the screen effects aren't switched. The menu squeeze stays off (the
monitor's weaver shows flat frames to both eyes itself), even with `Squeeze = on`. Fixed 3D still works (below).

Not tested on the monitor: the plugin's side (the write, the weaver being asked for) can be checked with `Output = monitor`
and the stand-in, whose log lists every weaver call.

## Menu squeeze

The game draws menus, the map and loading screens once across the whole window. In half-SBS each eye would see a
different half, so the RED4ext plugin (`src/braindance3d_menus.c`) squeezes those frames into each half.

- **Hook:** RED4ext resolves `GpuApi::Present` and the GPU device data by hash (the addresses Cyber Engine Tweaks
  uses). A pass-through hook on `GpuApi::Present` finds the game's swap chain on its first call and patches its
  `Present` and `Present1` vtable slots (on 2.5 with DLSS-G that vtable is Streamline's `sl.interposer.dll`).
- **Squeeze:** at that point the back buffer is finished and in the PRESENT state. The plugin copies it, draws
  one full-screen triangle that samples `x * 2` for the left half and `x * 2 - 1` for the right, and runs both on
  the game's direct queue with its own command list and fence. With DLSS-G loaded, the game's queue is a Streamline
  proxy (vtable in `sl.interposer.dll`) while the back buffers belong to the native device, so the plugin asks
  `slGetNativeInterface` for the native queue behind it. Shaders are compiled when the plugin loads, with Windows'
  `d3dcompiler_47.dll`. Any failure turns the squeeze off for the session and is logged.
- **Detection,** once per game frame, from the stand-in's call counters (`braindance3d_device_calls(slot)`):

  | What the game asked since the last frame | Meaning |
  | --- | --- |
  | `GetEyePosition` (both eyes) | Stereo frame: 3D Mode is on, nothing to squeeze |
  | No eye positions | Flat frame (menus, map, loading): squeezed while 3D Mode is on |
  | `IsAvailable` once and no eye positions, 30 frames in a row | 2D gameplay: 3D Mode is off |
  | The game's 3D Mode handler ran (hooked for frame generation, below) | 3D Mode is on if it took its 3D-on branch, else off: at start-up, on a switch in Settings and on a display change |

  At start-up the saved `Odyssey3D_StereoEnabled` in `%LOCALAPPDATA%\CD Projekt Red\Cyberpunk 2077\UserSettings.json`
  is the first guess.
- **Safety:** only the game's own swap chain is squeezed (the patched vtable can be shared by other swap chains),
  at most once per game frame and never re-entered. GPU resources are only replaced once the GPU is done with
  them, and both DLLs are pinned so the patched pointers never dangle.
- **Overlays:** CET draws inside the game's own present, before the squeeze, so its window is squeezed with menus
  (but split over 3D gameplay, which isn't squeezed).
  OptiScaler draws its menu and FPS counter in its own swap chain below Streamline, after the squeeze, so those
  still cover both halves.

## Frame generation in 3D Mode

The game keeps its own frame generation off in 3D Mode in two places, both needed for Samsung's weaver (a
generated frame would blend two interlaced pictures) but not for side by side:

- **Settings:** the 3D Mode handler (`RVA 0x5EFC80`) calls `SetFrameGeneration(0, 1)` (Off) and sets the greyed
  flag (`0x800` at `+0x44`) on Frame Generation whenever 3D Mode is on and available. It runs at start-up, on
  display changes and when 3D Mode is switched, so a saved "on" never survives.
- **Render:** `FlagCompute` (`RVA 0x342A4B0`) builds each view's render-feature bits every frame. It sets feature
  88 (DLSS-G) from the game's DLSS-G checks, except while stereo is on (likewise 89, FSR FG, and 75, XeSS FG). The
  frame graph and the Streamline resource tagging read feature 88, so without it DLSS-G gets no input. FSR FG sits
  behind the same view checks, right after the DLSS-G check: a read of two flags on the renderer's FSR object at
  `+0x4668` (2.5's `IsFsrFgEnabled`, inline in 2.51) decides feature 89. XeSS FG too: a read of `+0xDD` on the
  renderer's XeSS object at `+0x4678` decides feature 75. In 2.51 the DLSS-G check (2.5's `IsDlssgEnabled`) is inline
  too.

The RED4ext plugin (`src/braindance3d_framegen.c`) attaches three detours, resolved by hash from CDPR's address
library like `GpuApi::Present`:

| Detour | What it changes |
| --- | --- |
| 3D Mode handler | Marks that it's running; afterwards clears Frame Generation's greyed flag when it was kept, and tells the menu squeeze which way 3D Mode was set |
| `SetFrameGeneration` | Skips the handler's Off when Frame Generation is DLSS (and the setting's list offers it: an RTX 40 or 50), FSR3 (FSR 3.1, every GPU), FSR4 (AMD's AI frame generation on RX 9000, untested), XESS (Intel Arc, untested), or Off while one of those can be picked. Before the list is built, the saved value decides alone. Values it doesn't know keep the game's rule (Off, greyed out), as do FSR3 and FSR4 if the FSR checks at start-up failed, XESS if the XeSS checks failed, and Off when nothing in the list runs in 3D (for example no DLSS, because OptiScaler holds DLSS-G, and the FSR checks failed) |
| `FlagCompute` | FlagCompute sets each of the three features as "decision && !stereo": test the decision (the game's own for the view, from its inline checks), `jz` clear, test stereo, `jnz` clear, set. While SBSDebug is on the plugin opens the three `jnz` clear (their rel8 `07` becomes `00`, so they fall through to the set: the game's decision without the stereo rule) and puts them back while it's off. The bytes change only when SBSDebug does (once, at start), before the original runs. FlagCompute runs for several views at once on worker threads: each byte is one write, the displacement inside a single `jnz`, so another core runs either the old or the new jump, never a mix, and either is a whole jump to a place the game's own code jumps to. A byte that doesn't hold the value it should before a change (another mod's patch, say) is left as it is and logged once. FSR covers FSR3 and FSR4 alike: both run through the same FidelityFX frame generation DLL |

They change nothing unless `[Odyssey3D] SBSDebug` is on (read on every call), so a real 3D monitor (see above) keeps the
game's rule. Each is entered through a small assembly thunk that keeps `rcx`, `rdx`, `r8`-`r11` and `xmm0`-`xmm5`:
the game is built with whole-program optimisation, so a caller may keep using registers the calling convention lets
a callee change. The selected Frame Generation value is read from the setting itself (`+0x84` indexes the list of
values at `+0x90`; before the list is built, the value from the file is at `+0x58`), because the game's
`GetFrameGenerationMode` reads only the file value, which is emptied once the list is built.

Before attaching anything, the plugin checks byte patterns in both groups (an attached hook replaces its target's first
bytes with a jump, and the second group reads `SetFrameGeneration`'s). Each group is attached whole or not at all:

- **3D Mode handler:** its start, the Off call going to `SetFrameGeneration`, and that call being its only one. The
  handler has no exit other than its 3D-on branch (which starts with that call) and its 3D-off branch, so the call
  tells the menu squeeze which way 3D Mode was set.
- **Frame generation:** the grey, `SetFrameGeneration`'s start and settings lookup, FlagCompute's start, its DLSS-G
  check and the stereo clear after it, and the SBSDebug var's name. Then the FSR part, which only decides FSR3 and
  FSR4: the FSR check between the DLSS-G check and the clear, and the clear of 89 right after the one of 88. Then the
  XeSS part: the read of the XeSS flag between the DLSS-G check and the clear, and the clear of 75 after the one of 88.
  If one of those two parts fails, the others still work.

If the second group fails, the game keeps its frame generation rule but the squeeze still follows 3D Mode; if the first
fails, nothing is attached. The hooks log says which check failed. DLSS-G loads only when Frame Generation is DLSS at
game start (Streamline is set up once), so choosing it needs a restart, as in 2D. FSR frame generation is the same:
the FSR object turns it on only while the chosen mode equals the one at start. So is XeSS: its object sets its flag
only when XESS was chosen at start. With FSR at start the game presents through FidelityFX's frame generation swap
chain (`amd_fidelityfx_framegeneration_dx12.dll`), with XeSS through Intel's (`libxess_fg.dll`); the menu squeeze
patches the Present of whichever swap chain the game uses (tested with Streamline's and FidelityFX's). The game offers
XESS only when `xefgSwapChainD3D12CreateContext` succeeded at start (in practice an Intel Arc GPU).

## Weapon depth in 3D

The arms and the gun are drawn from a camera of their own: the first-person plane (plane 2), with its own field of
view and near/far, and the separation from **Weapon Depth** (`Odyssey3D_WeaponStrength`). Up to 2.5 the plane rebuild
copied the centre camera's position into both eye cameras, so both eyes saw the weapon from one point, with only the
eyes' off-axis shift between them: a flat picture at the convergence distance (found by the Cyberpunk VR port,
dariulone/cyberpunk-vr-port, `src/Stereo/EngineStereo.cpp`). The plugin hooked the plane override then and put each
eye back. In 2.51 the plane rebuild (`RVA 0x5E4960`) places each eye camera itself, half the plane's separation
(`+0x3C0` in the camera descriptor) left and right of the centre, so the weapon has its depth without a hook, and the
plugin no longer has one there.

### Ray tracing

In 2.5, with ray tracing on, the weapon's light and shadows differed between the eyes (RT Lighting darkened it in one
eye, RT Sun Shadows put its shadows at different angles), while with ray tracing off both eyes matched. The game's
code hands the ray-traced passes each eye's own weapon camera, so the mismatch is in the shaders, which only ever saw
one weapon camera for both eyes (the Cyberpunk VR port patches shadow shaders for the first-person rows of the other
eye). Shaders are out of scope for this mod. Whether 2.51 still does this hasn't been checked in game yet; until it
is, the rule stays: in side by side, while ray tracing is on, the weapon's eye gap is 0 (flat, at the screen). It's
read on every call from `/graphics/raytracing`: `RayTracedPathTracing` (a switch of its own, on even with the master
off), or, with the master switch `RayTracing` on, `RayTracedSunShadows` or `RayTracedLocalShadows` (bools: value at
`+0x58`, what the game's getters read) or `RayTracedLighting` (a list: Off, Medium, Ultra, Psycho; applied index at
`+0x78`, compared with Off's index, found by name). These three and path tracing are the ones seen to break the weapon
in 2.5. `RayTracedReflections` isn't checked, so the weapon keeps its depth with it (tested in game on 2.5: both eyes
look right). With the master off, the game greys those out but keeps their values, so they don't count then.

The plugin hooks the weapon separation getter (`RVA 0x33DC380`, renderer vtable `+0x448`). Under the stereo settings
lock it returns, in metres, `min(od+0x6F0 * Weapon Depth (+0x70) * s (+0x6C) / od+0x4C, the world's separation
(+0x570))`. The view producer reads it once a frame for the first-person plane, and the plane rebuild places its eye
cameras by it. While SBSDebug is on and ray tracing is on (one of the settings above, or the vars not found yet), the
hook answers 0, as if Weapon Depth were 0, without touching the setting: once those are off the slider works again.
The vars are found once, by the 3D Mode handler hook on the handler's thread right after it turned 3D Mode on (before
any eye camera exists), with the game's bool lookup (`find(group(root(), group), name)`, the one the handler uses,
found by the screen effects checks) and its list lookup (found by the frame generation checks); the hook on the
render threads only reads them. The lookups stop the game on a name they don't know, so only names the 2.51 game has
are asked for (all are in its `r6\config\settings` options). Each change is logged (`gun: ray tracing is on (...)` /
`gun: no path tracing, RT Lighting or RT shadows`). If the getter's check fails, the getter isn't hooked and the
weapon keeps the game's depth, also under ray tracing and with Fixed 3D. If those lookups weren't found at load, the
getter is hooked for Fixed 3D only, and the weapon keeps the game's depth under ray tracing. If CDPR fixes the
ray-traced first-person lighting in stereo, this can go.

## Fixed 3D

The view producer reads the eye separation and the convergence through the renderer's vtable, at `+0x440` and `+0x450`.
In 2.51 those slots hold the getters themselves (`RVA 0x33DC320` and `0x33DC400`; 2.5 had thunks there): each reads the
renderer global, then the Odyssey object's field (`+0x570`, `+0x56C`) under its lock. The weapon's go through `+0x448`
(the weapon separation getter above) and `+0x458`, which is the convergence getter again: the linker folded the two. The
four slots are the getters' only references in the exe (no direct call or jump to them), and the game's own stereo
update works on the fields, so its limiter keeps working on the game's own numbers, unseen. The plugin hooks the
separation and convergence getters, and the weapon separation getter does its Fixed 3D part. Each value is in metres:
the eyes sit half the separation left and right of the centre, and the convergence is the distance with no parallax.

On-screen parallax at depth z, as a fraction of the image width, is the game's own expression (2.5: `0x142285E8B`):
`sep * (1 - conv / z) / (2 * conv * tan(hfov / 2))`. So:

- The parallax between two depths doesn't depend on `conv`: Screen size only slides the two pictures.
- It's in proportion to `sep`: Depth and the IPD change depth.
- Infinity is `sep / (2 * conv * tan(hfov / 2))` of the width. On a screen W wide that's the eye gap when
  `conv = W / (2 * tan(hfov / 2))`. A wider screen needs the eyes to diverge.
- With that, and the screen's real distance equal to `conv`, everything is seen at its true distance. The tests check
  this against a model of the viewer (`seen_at` in `tests/native/test_framegen.c`).

`hfov` comes from a stub on the per-frame stereo update (`RVA 0x345BEE0`), which takes `tan(hfov / 2)` on the stack (one
over the camera's `+0x270`); the stub only writes it to a global, for the log. FOV 75 logged 75.6 degrees in play (2.5).

The separation is the IPD, times `s` (Depth through the game's curve, object `+0x6C`: 1 at Depth 0.7, 2 at 1.0), times
the game's aim fade. In 2.51 the stereo update takes the separation's target to 0 while its aim flag (object `+0x5A8`)
is set, and the separation follows it there and back with the game's own smoothing; there's no fade factor to read
(2.5 had one, read as the weapon's separation over its base). So from the moment aiming begins the fade is the game's
separation over what it was just before, until it's back. If it isn't back 2 seconds after aiming ended (the game's
target may have moved meanwhile), the fade ramps on to 1 over 0.3 s instead of jumping; aiming again during that ramp
goes on from where the ramp is. The game's separation is followed with Fixed 3D off too, so Ctrl+F8 while aiming
fades from the right value. If the aim flag's check fails, only "the game's separation is 0" counts. Not yet tested in
game on 2.51.

The weapon gets the same convergence (its `+0x458` slot is the convergence getter) and, at Weapon Depth 1, half the
separation, scaled by Weapon Depth (object `+0x70`, read from the game). Under ray tracing in side by side its gap is 0
(above). Up to 2.5 the flat weapon got a slide instead, a negative gap set by `[Stereo] WeaponDistance`; in 2.51 the
gap places the weapon's eye cameras themselves, so that slide would put them crossed and far apart, and the setting is
gone. 2.51 no longer reads the `WeaponConvergenceDistance` config var, so the plugin leaves
it alone.

Screen size maps 0 to 100% onto 30 m to 5 m in equal ratios (a virtual cinema screen), and goes on at the same rate
to 200% (0.83 m) for real 3D screens: a projector or TV a few metres away (150% is 2.04 m), a 3D monitor on a desk. A
saved size keeps its distance. With a convergence of 0.5 to 1.5 m and the full IPD, water reflections on
raster didn't line up in one eye, more so the closer it was; at 7.5 m and over they did. Screen space reflections not
allowing for a large off-axis shift are the likely cause; not confirmed. That shift grows with `sep / conv` (the slide
of infinity), not with `conv` alone: 10 mm at 2 m is a smaller shift than 65 mm at 12.2 m (50%). To shift no more
than the checked 65 mm at 7.5 m, a close screen needs a very low Depth: about 0.27x at 2 m, 0.11x at 0.83 m (even
Comfort, 0.43x, is 1.6 times that shift at 2 m). Not tested in game; a Nexus user reported RT Reflections lining up at
2 m.

Ctrl+F8 flips the setting in memory only (polled about 30 times a second, on the render threads, only with the game in
front, and only while the world is rendered, so not in menus). The notice goes through the menu squeeze's Present hook,
so with `[Menus] Squeeze = off` there's none. It is drawn on the back buffer just before Present, as `ClearRenderTargetView` rectangles, in the same
place in each half. One rectangle a call: NVIDIA's driver copies them to a fixed buffer on the stack, and over 200 in one
call ended the process with a stack cookie failure in `nvwgf2umx.dll` (no report, no event log entry).

Fixed 3D works the same on a glasses-free 3D monitor's own output: the getters are read before the eyes are drawn, and
woven. There the weapon gets its fixed share too (the ray tracing rule is side by side only), and Ctrl+F8's notice is
drawn once, in the middle of the picture. Not tested on such a monitor.

Before attaching, the plugin checks both getters (their start, the renderer global, the Odyssey object and the field
they read). If either doesn't match, nothing is hooked and stereo stays as the game sets it. The aim flag in the stereo
update, and Depth and Weapon Depth in the settings setter (`RVA 0x345D8E0`), are checked separately, and so is the
stereo update's start for the log's stub: losing one only loses that part. The settings are read at start and
whenever Mod Settings' `user.ini` changes, checked once a second while the world is
rendered.

The game's own limits, which Fixed 3D leaves behind, are in its stereo update (`RVA 0x345BEE0`): far
parallax about 0.6% of the image width (the log shows 0.60 in play), near about 0.7%.

## Upscaler jitter in 3D

Each frame the game moves the camera by a fraction of a pixel (the jitter, `+0x370` in the camera descriptor) and
tells DLSS, FSR or XeSS the offset; the upscaler builds a sharper picture from those offsets. The camera build
(2.5: `RVA 0x296EA0`, 2.51: `0x5E3A90`) turns the jitter into a screen offset as `2 * jitter / width` (2.5:
`RVA 0xC28EC0`), with the width at
`+0x378`. The two eye cameras (`+0x399` bit 1, `+0x398` = 1 left, 2 right) get the width of the whole side-by-side
frame, but each eye fills only half of it. So each eye's picture moves half a pixel sideways while the upscaler is told
a whole one (vertical is right). The Cyberpunk VR port found and measured this
([docs/engine-stereo-plan.md](https://github.com/dariulone/cyberpunk-vr-port/blob/main/docs/engine-stereo-plan.md),
"Lamp flicker with DLSS only"). It fixed it on the DLSS side for its own per-eye DLSS; its test of this change with
TAA and FSR 2.1 on still frames showed no gain
([docs/engine-stereo-framegen-foveated-20261024.md](https://github.com/dariulone/cyberpunk-vr-port/blob/main/docs/engine-stereo-framegen-foveated-20261024.md)).

**The mod leaves this as the game has it.** A test build hooked the camera build and handed each eye camera half the
width for the build, so each eye moved the whole pixel the upscaler is told. In game (4K side by side, DLSS Performance,
path tracing and Ray Reconstruction, DLSS frame generation 2x) trees, foliage and NPCs shimmered clearly more, the
tester saw it most at lower render resolutions; with the game's own jitter the picture is stable. So the half-pixel offset isn't worth correcting, at
least for the game's DLSS on the side-by-side frame.

## Screen effects off in 3D Mode

On a switch to 3D Mode in the menu (the handler's event: byte `[0]` = 0, `[1]` = 1; start-up and display changes
pass `[1]` = 0), the 3D Mode handler's 3D-on branch turns two bool settings off itself: it looks each up as
`find(group(root(), group CName), name CName)` (2.5 had a wrapper for that; in 2.51 it's inline: the settings root
`RVA 0x37EED80`, `group` `0x37F67D0` and the bool lookup `0x37F00B0`) and calls the bool setter `RVA 0x37EDCC0` with
`(var, false, 1)`. CDPR's support page says 3D Mode
turns off Chromatic Aberration and Film Grain; the names are CNames in `.data`, filled at run time, so the plugin logs
which two they are.

Right after the handler, under the same condition (and only in the branch that asked for Frame Generation Off, while
SBSDebug is on), the plugin turns off the rest of the effects that differ between the eyes, all in the group of the
game's own two (its CName slot, logged if it isn't `/graphics/basic`): `ChromaticAberration`, `FilmGrain`,
`DepthOfField`, `LensFlares` and `Vignette` through the same lookup and setter (the first two again, to the value
the game just set), and `MotionBlur` (a list: Off, Low, High) to the index of `Off` through `SetFrameGeneration`'s
list setter `RVA 0x5D3B20` (`(var, index, 1)`), the var found with the lookup `SetFrameGeneration` uses. CNames are
the engine's 64-bit FNV-1a hash of the name. Nothing is greyed out, so a player can turn any of them back on; the
game's own two go off again whenever the handler sees this event (the logs show it twice in a row with 3D Mode
already on), and the plugin's four with them. The log lists which of the six were turned off, and a list setting's
flags and size if its `Off` isn't found.

Then it turns on two bools in `/accessibility/interface` through the same lookup and setter (`(var, true, 1)`):
`PostProcessingReduction` (the menu's Remove HUD Visual Effects: the HUD's blur and glow) and
`LensDistortionOverride` (Remove HUD Lens Distortion). Both ghost on the HUD in opposite directions in each eye.

Before using them, the plugin checks the handler's lookup of its two settings (both the same way, through the same
root and group functions `SetFrameGeneration` uses) and its effects off (both through the same setter, after the
lookup), and `SetFrameGeneration`'s list setter call. If any
doesn't match, only the game's own two go off.

## Full SBS

Full SBS puts two whole 16:9 eyes in a window two eyes wide (3840x1080 for glasses with 1920x1080 per eye). The game's
side by side always draws each eye into its half of the window with the window's projection, which is right for half
SBS (the viewer stretches each half back) and squashes each eye 2x in full SBS. Four groups of hooks in
`src/braindance3d_framegen.c` fix that; each checks the game's code first and turns itself off if a game update changed
it. They are attached unless the output is a 3D monitor's own. The cameras, menus and HUD act only while
`framegen_full_sbs` says so: side by side, `SBSDebug` on, Output allowing it and the window wide enough (3:1 for Auto,
2:1 for Full SBS). The loading screen fix acts in any 3D window wider than 16:9 (1.8:1).

- **Cameras** (the camera build, `hook_camera_build`): the 3D frame's centre camera and its eye cameras are built with
  half the window's aspect. The field of view at `+0x20` is vertical, so the vertical view stays the game's and each eye
  sees a normal 16:9 picture. The centre needs it too: the shared screen passes and the world markers use its
  projection. The aspect stays halved, because the game copies built cameras within a frame and builds them again; a
  camera is halved only while its aspect is still the window's, learnt from the view size it carries.
  In a flat frame (a menu, the map, a loading screen, photo mode, as the menu squeeze's detection sees the last frame)
  the centre camera keeps the window's aspect: such a frame is drawn by the centre once over the whole window. Halved
  there, each of the map's icons sat twice as far from the middle sideways as the place it marks (the city itself
  looked the same), so the icons slid off their places as the map was dragged (a Nexus user's report; their own build
  kept the window's aspect in menus), and photo mode's picture was stretched to twice its width. Tested in game on
  2.51 at 2560x720: icons on their places and moving 1:1 with the map, photo mode in proportion, loading screens,
  inventory and the 3D world unchanged. A half-drawn frame when a menu closes shows up with and without the change. Eye cameras are still halved: only a frame in 3D draws through them, and the last
  frame is all the detection knows, so the first frame back in 3D after a menu still gets eyes of the right shape and
  only its centre (the shared screen passes and the markers) is the window's, for a frame or two (the next frame's
  cameras can be built while the last one is presented). Each change is logged
  (`fullsbs: a flat frame` / `fullsbs: frames in 3D again`) with the game frame. Only with `Squeeze = auto` (the
  default): otherwise nothing tells flat frames apart and the centre is halved as before.
- **Menus** (the menu squeeze): in full SBS each half shows the middle 16:9 block of the flat frame 1:1, which is where
  the game puts menus in so wide a window. In a window narrower than two 16:9 eyes (3840x1200, say) that block is wider
  than an eye, so it's shown smaller, whole, with black bars above and below (`menus_half_map`).
- **Photo mode:** drawn flat like a menu, but not kept in the middle 16:9 block: its picture and its layer
  (`inkPhotoModeLayer`, key hints at the window's sides) fill the whole window. While that layer is active (found by
  class in ink's shared layer tick, like the loading layer: `framegen_photo_mode`; off when that hook is) each half shows the whole frame fitted
  to its width, at half its height with black bars above and below.
- **Loading screens:** in a window wider than 16:9 the game's own 3D draws them in stereo with its black bars across the
  whole window, which hides the outer half of each eye's screen and shows the world between (white at start). It happens
  without the mod too. While the loading layer (`inkLoadingLayer`, found by class in ink's shared layer tick) is up in
  such a window, FlagCompute's stereo features (98 and 99) are cleared, so the frame is flat and the squeeze shows it in
  each eye like a menu (with `Squeeze = off` the flat frame is split across the eyes instead).
- **The HUD:** a 3D frame draws two ink layers once per eye, the HUD (`inkHUDLayer`) and notifications
  (`inkGameNotificationsLayer`), each laid out over the whole window, so they came out squashed. In full SBS with 3D Mode
  on, the layer resize and layer target give them one eye's width; the layer tick hands their controllers the layer's
  own size (world markers then land on their targets, since the game camera that places them is already one eye wide)
  and lays them out again when Output or 3D Mode changes, or a menu opens or closes. Each eye's UI pass draws with ink's flat canvas camera
  (`x' = 2x / width - 1` over the window's width); a hook widens it to `4x / width - 1`, in every copy of the canvas
  matrix in the 0x360-byte camera block, for an eye's block (byte 852 = 1 or 2; 848 in 2.5) only, so the one-eye
  layout fills the eye. The canvas is the matrix's own (`2 / m[0]` by `2 / |m[5]|`), not the builder's canvas field,
  and of the matrix's z row only its x and y terms are looked at (they must be 0). 2.51 has two builders of that block, and each maps the constant buffer with
  the generic map (`RVA 0x38E9320`), copies its block in from its stack and unmaps it (2.5 had an upload function):
  the camera constants builder (`RVA 0x3487D30`, block 0x8A8 below the buffer handle it maps), whose block is a
  camera's (in a 2.51 run, only the world's perspective views, eye 0), and the canvas constants builder (`RVA
  0x3487940`, block 0x3F8 below the handle), which builds ink's flat canvas matrix itself from the canvas width and
  height it's passed and stores the eye kind it's passed at byte 852 (its callers pass 0, or 1 and 2 for a pair of
  passes). The hook is on the map, and changes the block before the copy, only when the map was called from one of the
  two (its return address, which the hook's thunk passes it as a fifth argument; the map gets all four of its own as
  the caller passed them). While the layers are one eye wide, the first block of each kind left alone is logged per
  builder with why (a canvas that isn't a full SBS window, no block; eye 0 only for a full SBS canvas from the canvas
  builder and only until one is widened, since its flat passes have eye 0 by design), if none of the canvas builder's
  2000 blocks was widened, their counts, and a 0x360-byte map from any other caller once. If another mod hooks the map after this one, the caller
  seen is its detour, so the canvas just isn't widened. The approach follows the Cyberpunk VR port (MIT), which does the same for its headset
  stereo.
  In a flat frame (a menu, the map, a loading screen, as the menu squeeze's detection sees the last frame) the
  two layers are drawn once over the whole window, which the squeeze then shows the middle of in each eye, so there
  they keep the window's layout, as the game has it, and are laid out one eye wide again when the world is drawn in 3D.
  Laid out one eye wide in a menu, the game's popups (the quantity picker when crafting or buying, which the
  notifications layer holds) sat in the window's left half, half outside what each eye sees. The relayout decides the
  width once and calls the layer's original resize and target with it, so a menu opening between the two can't split
  them. The canvas widening follows the layer's real layout (its size, each tick), not the last frame: when a menu
  closes, the first 3D frames are drawn before the layers are one eye wide again, and when one opens, the render thread
  can still be drawing a 3D frame laid out one eye wide. Only with `Squeeze = auto` (the default): otherwise nothing
  tells flat frames apart and the layers stay one eye wide.

Overlays drawn by other mods over the whole window aren't changed. Virtual Desktop can't show full SBS (it shows the
wide picture as one screen), so it was tested from 5120x1440 screenshots, each half a normal 16:9 picture.

## Building and testing

`./build.sh` builds the DLL with MinGW-w64 (no PE timestamp, so builds of the same source with the same
toolchain are identical). `./build.sh dist` also writes the release zip and its SHA-256. Tests are in `tests/`.

