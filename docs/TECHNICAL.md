# How it works

## The game side

Cyberpunk 2077 2.5 (`Cyberpunk2077.exe` 3.0.88.46235, product version 2.5) has a full stereo renderer for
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
game's code could. Seen in 2.5 (3.0.88.46235): the renderer's monitor check at RVA `0x226F850` (renderer vtable
offset `+0x468`) and the 3D options update at `0x2073C00`, whose `test ebx, ebx` at `0x2073D68` (and `jne` after it)
is the Monitor 1 check. When the check fails, the update greys 3D Mode out and turns stereo off.

The hidden engine config group `Odyssey3D` (set in `engine\config\platform\pc\braindance3d.ini`) controls the output:

| Option | Default | This mod | Meaning |
| --- | --- | --- | --- |
| `OverrideEnabled` | false | false | When true, the engine takes stereo on/off from `StereoEnabled` below instead of the user setting |
| `StereoEnabled` | true | true | Stereo rendering, used only when `OverrideEnabled` is true |
| `SBSDebug` | false | true | Present both eyes side by side instead of handing them to the SDK's weaver |

With `OverrideEnabled` off, the 3D Mode toggle in the game's settings decides whether stereo is on: turning it
off gives the normal 2D picture, live, and `SBSDebug` still applies when it is on. With the override on (0.1.0),
stereo stayed on whatever the toggle said.

Other options in the group (not changed): `WeaponConvergenceDistance` (0.5), `AO/StereoMod` (true),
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
| `bin\x64\Braindance3D\Braindance3D-Settings.ini` | Log level, monitor choice, the output (side by side or a 3D monitor's own), the menu squeeze and Fixed 3D's flat weapon |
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

- **Settings:** the 3D Mode handler (`RVA 0x2073C00`) calls `SetFrameGeneration(0, 1)` (Off) and sets the greyed
  flag (`0x800` at `+0x44`) on Frame Generation whenever 3D Mode is on and available. It runs at start-up, on
  display changes and when 3D Mode is switched, so a saved "on" never survives.
- **Render:** `FlagCompute` (`RVA 0x227E5D0`) builds each view's render-feature bits every frame. It sets feature
  88 (DLSS-G) from the game's DLSS-G checks, then clears it while stereo is on (likewise 89, FSR FG, and 75, XeSS
  FG). The frame graph and the Streamline resource tagging read feature 88, so without it DLSS-G gets no input.
  FSR FG sits behind the same view checks, right after the DLSS-G check: `IsFsrFgEnabled` (`RVA 0x2288250`, a read
  of two flags on the renderer's FSR object at `+0x4668`) decides feature 89. XeSS FG too: a read of `+0xDD` on the
  renderer's XeSS object at `+0x4678` decides feature 75.

The RED4ext plugin (`src/braindance3d_framegen.c`) attaches four detours, resolved by hash from CDPR's address
library like `GpuApi::Present`:

| Detour | What it changes |
| --- | --- |
| 3D Mode handler | Marks that it's running; afterwards clears Frame Generation's greyed flag when it was kept, and tells the menu squeeze which way 3D Mode was set |
| `SetFrameGeneration` | Skips the handler's Off when Frame Generation is DLSS (and the setting's list offers it: an RTX 40 or 50), FSR3 (FSR 3.1, every GPU), FSR4 (AMD's AI frame generation on RX 9000, untested), XESS (Intel Arc, untested), or Off while one of those can be picked. Before the list is built, the saved value decides alone. Values it doesn't know keep the game's rule (Off, greyed out), as do FSR3 and FSR4 if the FSR checks at start-up failed, XESS if the XeSS checks failed, and Off when nothing in the list runs in 3D (for example no DLSS, because OptiScaler holds DLSS-G, and the FSR checks failed) |
| `FlagCompute`, `IsDlssgEnabled` | FlagCompute asks `IsDlssgEnabled` only for a view that passed its frame generation checks, so that answer is the game's own decision for the view. It's noted per thread (FlagCompute runs for several views at once on worker threads), and on stereo frames feature 88 is set again from it. For a view that was asked, feature 89 is set again when the game's `IsFsrFgEnabled` says yes (called by the plugin, not hooked). It covers FSR3 and FSR4 alike: both run through the same FidelityFX frame generation DLL. Likewise feature 75 is set again when the renderer's XeSS object (`+0x4678`) has its frame generation flag (`+0xDD`) set, the field FlagCompute itself reads there |

They change nothing unless `[Odyssey3D] SBSDebug` is on (read on every call), so a real 3D monitor (see above) keeps the
game's rule. Each is entered through a small assembly thunk that keeps `rcx`, `rdx`, `r8`-`r11` and `xmm0`-`xmm5`:
the game is built with whole-program optimisation, and FlagCompute keeps using `rcx` after calling
`IsDlssgEnabled`. The selected Frame Generation value is read from the setting itself (`+0x84` indexes the list of
values at `+0x90`; before the list is built, the value from the file is at `+0x58`), because the game's
`GetFrameGenerationMode` reads only the file value, which is emptied once the list is built.

Before attaching anything, the plugin checks byte patterns in both groups (an attached hook replaces its target's first
bytes with a jump, and the second group reads `SetFrameGeneration`'s). Each group is attached whole or not at all:

- **3D Mode handler:** its start, the Off call going to `SetFrameGeneration`, and that call being its only one. The
  handler has no exit other than its 3D-on branch (which starts with that call) and its 3D-off branch, so the call
  tells the menu squeeze which way 3D Mode was set.
- **Frame generation:** the grey, `SetFrameGeneration`'s start and settings lookup, FlagCompute's start, its DLSS-G
  check calling `IsDlssgEnabled` (its only call there) and the stereo clear, and the SBSDebug var's name. Then the
  FSR part, which only decides FSR3 and FSR4: the `IsFsrFgEnabled` call between the DLSS-G check and the clear (its
  only call there, and its target's bytes), and the clear of 89 after the one of 88. Then the XeSS part: the read of
  the XeSS flag between the DLSS-G check and the clear, and the clear of 75 after the one of 88. If one of those two
  parts fails, the others still work.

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
view and near/far, and the separation from **Weapon Depth** (`Odyssey3D_WeaponStrength`) converging at
`WeaponConvergenceDistance` (0.5 m). In 3D the centre camera descriptor gets two eye clones (flag bit 0 at `+0x399`,
the left eye's descriptor at `+0x3D0`, the right one's at `+0x3D8`), placed left and right of the centre. Then the
view producer hands each plane with an override to the plane override (`RVA 0x422D2C`), which rebuilds the
descriptor from it through the plane rebuild (`RVA 0x422AA4`). The rebuild copies the plane's settings into the
centre and then into both eye clones, the centre's position among them (int x, y, z in 1/131072 m at `+0x0`, float
at `+0x280`), and builds each with the camera build (`RVA 0x296EA0`). So both eyes saw the weapon from one point,
with only the eyes' off-axis shift between them: a flat picture at the convergence distance. Found by the Cyberpunk
VR port (dariulone/cyberpunk-vr-port, `src/Stereo/EngineStereo.cpp`).

The plugin's detour on the plane override (`src/braindance3d_framegen.c`) notes the eye clones' positions, runs the
game's override, then puts back each eye the rebuild moved and builds it again with the camera build. The rest of what
the rebuild set (field of view, near/far, the shift) stays. An eye that didn't move (the plane already matched its
override, or the eyes sit at the centre, as while aiming, when the game fades the separation out) is left alone. It
changes nothing unless SBSDebug is on. The kept positions are this frame's: the view producer (`RVA 0x4240DC`) runs
one pass per plane (four), and each pass assigns the plane's descriptor, its eyes placed, right before handing it to
the plane override.

Before attaching, the plugin checks the override's start and its one call to the rebuild, and in the rebuild: the left
eye rebuilt by a call to itself, the right eye given the position at `+0x0`, the position in metres at `+0x280`
followed by the camera build (whose address the detour calls), and the loop to the eyes on bit 0 of `+0x399`. If
any of that doesn't match, only the weapon stays flat.

### Ray tracing

With ray tracing on, the weapon's light and shadows differed between the eyes (RT Lighting darkened it in one eye,
RT Sun Shadows put its shadows at different angles), while with ray tracing off both eyes matched. The game's code
hands the ray-traced passes each eye's own weapon camera: the view constants builder (`RVA 0x22A7690`, called by
every ray-traced pass with an eye argument) reads plane 2's descriptor at view `+0x8A0` and takes the eye clone
through `RVA 0x206EE80` (eye 1 `+0x3D0`, eye 2 `+0x3D8`), and the previous-frame view blocks per eye and plane
(view `+0x1060` / `+0x16A0` / `+0x1CE0` plus plane × `0x190`) are filled from the eye clones at the start of the
view producer. The sun shadow pass runs once per eye. So the mismatch is in the shaders, which in the game only ever
see one weapon camera for both eyes (the Cyberpunk VR port patches shadow shaders for the first-person rows of the
other eye). Shaders are out of scope for this mod, so the detour steps aside while ray tracing is on, read on every
call from `/graphics/raytracing`: `RayTracedPathTracing` (a switch of its own, on even with the master off), or,
with the master switch `RayTracing` on, `RayTracedSunShadows` or `RayTracedLocalShadows` (bools: value at `+0x58`,
what the game's getters read) or `RayTracedLighting` (a list: Off, Medium, Ultra, Psycho; applied index at `+0x78`,
compared with Off's index, found by name). These three and path tracing are the ones seen to break the weapon in
game. `RayTracedReflections` isn't checked, so the weapon keeps its depth with it (tested in game: both eyes look
right).
With the master off, the game greys those out but keeps their values, so they don't count then. The vars
are found once, by the 3D Mode handler hook on the handler's thread right after it turned 3D Mode on (before any eye
camera exists), with the game's bool lookup (the one the handler uses, found by the screen effects checks) and its
list lookup (found by the frame generation checks); the detour on the render threads only reads them. The lookups
stop the game on a name they don't know, so only names the 2.5 game has are asked for. Until they're found, or if
those checks failed at load, the weapon stays flat (logged at load). Each change is logged (`gun: ray tracing is on
(...)` / `gun: no path tracing, RT Lighting or RT shadows`).

The plugin also hooks the weapon separation getter (`RVA 0x22849D0`: under the stereo
settings lock it returns the float at `+0x57C`, Weapon Depth already in metres, `0.017` per unit). The view producer
reads it once a frame for the first-person plane: the eye cameras sit half of it left and right of the centre
(`RVA 0x206EC30`), and the camera build's off-axis shift uses it too (`+0x3C0`). Above 0 the game's flat weapon is
only slid apart between the eyes, which looks wrong, so while the weapon stays flat for ray tracing (one of the
settings above on, or the vars not found yet) and SBSDebug is on, the hook answers 0, as if Weapon Depth were 0,
without touching the setting: once those are off the slider works again. If the getter's check fails, or the
lookups weren't found at load (the getter isn't hooked then), the flat weapon keeps the game's Weapon Depth shift. If
CDPR fixes the ray-traced first-person lighting in stereo, both the step-aside and this can go.

## Fixed 3D

The camera build (`RVA 0x4240DC`) reads the eye separation and the convergence through the renderer's vtable, at `+0x440`
and `+0x450`: thunks `RVA 0x226F600` and `0x226F380` that jump to the getters `0x2284990` and `0x2284950`. Nothing else
calls the thunks. The depth analysis calls the getters directly, so its limiter keeps working on the game's own numbers,
unseen. The plugin hooks the thunks. Each value is in metres: the eyes sit half the separation left and right of the
centre (`0x206EC57`), and the convergence is the distance with no parallax.

On-screen parallax at depth z, as a fraction of the image width, is the game's own expression (`0x142285E8B`):
`sep * (1 - conv / z) / (2 * conv * tan(hfov / 2))`. So:

- The parallax between two depths doesn't depend on `conv`: Screen size only slides the two pictures.
- It's in proportion to `sep`: Depth and the IPD change depth.
- Infinity is `sep / (2 * conv * tan(hfov / 2))` of the width. On a screen W wide that's the eye gap when
  `conv = W / (2 * tan(hfov / 2))`. A wider screen needs the eyes to diverge.
- With that, and the screen's real distance equal to `conv`, everything is seen at its true distance. The tests check
  this against a model of the viewer (`seen_at` in `tests/native/test_framegen.c`).

`hfov` comes from a stub on the per-frame stereo update (`RVA 0x22866F0`), which takes `tan(hfov / 2)` on the stack (one
over the camera's `+0x270`); the stub only writes it to a global, for the log. FOV 75 logs 75.6 degrees in play.

The separation is the IPD, times `s` (Depth through the game's curve, object `+0x6C`: 1 at Depth 0.7, 2 at 1.0), times
the game's aim fade. The fade multiplies both separations from 1 to 0 while aiming (`0x2286399`), so it's read as the
weapon's separation over its base (`+0x57C` over `+0x580`), or as "the game's separation is 0" at Weapon Depth 0.

The weapon view takes the weapon separation and the `WeaponConvergenceDistance` config var, which the plugin keeps at
the same distance while Fixed 3D is on and puts back after. The real weapon gets half the separation at Weapon Depth 1.
The flat weapon's eyes sit at the centre, so its separation only slides the picture: `sep * (1 - conv / WeaponDistance)`
is the slide of something at that distance. It's negative for anything in front of the screen; the only use of the sign
outside the projection is the cull pull-back (`0x206EAD0`), which floors the value.

The close end stops at 5 m on purpose. With a convergence of 0.5 to 1.5 m, water reflections on raster didn't line up in
one eye, more so the closer it was; at 7.5 m and over they did, and 5 m is less tested. Screen space reflections not
allowing for a large off-axis shift are the likely cause; not confirmed.

Ctrl+F8 flips the setting in memory only (polled about 30 times a second, on the render threads, only with the game in
front, and only while the world is rendered, so not in menus). The notice goes through the menu squeeze's Present hook,
so with `[Menus] Squeeze = off` there's none. It is drawn on the back buffer just before Present, as `ClearRenderTargetView` rectangles, in the same
place in each half. One rectangle a call: NVIDIA's driver copies them to a fixed buffer on the stack, and over 200 in one
call ended the process with a stack cookie failure in `nvwgf2umx.dll` (no report, no event log entry).

Fixed 3D works the same on a glasses-free 3D monitor's own output: the thunks are read before the eyes are drawn, and
woven. There the weapon is always the game's flat one (the weapon depth hook is side by side only), so it gets the flat
weapon's slide, and Ctrl+F8's notice is drawn once, in the middle of the picture. Not tested on such a monitor.

Before attaching, the plugin checks both thunks (renderer global, Odyssey object, jmp target) and both getters. If any
doesn't match, nothing is hooked and stereo stays as the game sets it. The fade's fields, the weapon's convergence var
and the stereo update are checked separately: losing one only loses that part. The settings are read at start and
whenever `Braindance3D-Settings.ini` or Mod Settings' `user.ini` changes, checked once a second while the world is
rendered.

The game's own limits, which Fixed 3D leaves behind, are in its stereo update (`0x142285780`): far
parallax about 0.6% of the image width (the log shows 0.60 in play), near about 0.7%.

## Upscaler jitter in 3D

Each frame the game moves the camera by a fraction of a pixel (the jitter, `+0x370` in the camera descriptor) and
tells DLSS, FSR or XeSS the offset; the upscaler builds a sharper picture from those offsets. The camera build
(`RVA 0x296EA0`) turns the jitter into a screen offset as `2 * jitter / width` (`RVA 0xC28EC0`), with the width at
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
pass `[1]` = 0), the 3D Mode handler's 3D-on branch turns two bool settings off itself: it looks them up with
`RVA 0x2072570` (`(group CName, name CName)`, a wrapper on the settings root, `group` and the bool lookup
`RVA 0x953630`) and calls the bool setter `RVA 0x959D0C` with `(var, false, 1)`. CDPR's support page says 3D Mode
turns off Chromatic Aberration and Film Grain; the names are CNames in `.data`, filled at run time, so the plugin logs
which two they are.

Right after the handler, under the same condition (and only in the branch that asked for Frame Generation Off, while
SBSDebug is on), the plugin turns off the rest of the effects that differ between the eyes, all in the group of the
game's own two (its CName slot, logged if it isn't `/graphics/basic`): `ChromaticAberration`, `FilmGrain`,
`DepthOfField`, `LensFlares` and `Vignette` through the same lookup and setter (the first two again, to the value
the game just set), and `MotionBlur` (a list: Off, Low, High) to the index of `Off` through `SetFrameGeneration`'s
list setter `RVA 0x9597A0` (`(var, index, 1)`), the var found with the lookup `SetFrameGeneration` uses. CNames are
the engine's 64-bit FNV-1a hash of the name. Nothing is greyed out, so a player can turn any of them back on; the
game's own two go off again whenever the handler sees this event (the logs show it twice in a row with 3D Mode
already on), and the plugin's four with them. The log lists which of the six were turned off, and a list setting's
flags and size if its `Off` isn't found.

Then it turns on two bools in `/accessibility/interface` through the same lookup and setter (`(var, true, 1)`):
`PostProcessingReduction` (the menu's Remove HUD Visual Effects: the HUD's blur and glow) and
`LensDistortionOverride` (Remove HUD Lens Distortion). Both ghost on the HUD in opposite directions in each eye.

Before using them, the plugin checks the handler's lookup of its two settings (both through the same function) and
its effects off (both through the same setter, after the lookup), and `SetFrameGeneration`'s list setter call. If any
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
- **Menus** (the menu squeeze): in full SBS each half shows the middle 16:9 block of the flat frame 1:1, which is where
  the game puts menus in so wide a window. In a window narrower than two 16:9 eyes (3840x1200, say) that block is wider
  than an eye, so it's shown smaller, whole, with black bars above and below (`menus_half_map`).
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
  (`x' = 2x / width - 1` over the window's width); the hook on the constant upload widens it to `4x / width - 1`, in
  every copy of the canvas matrix in the 0x360-byte camera block, for an eye's block (byte 848 = 1 or 2) only, so the
  one-eye layout fills the eye. The approach follows the Cyberpunk VR port (MIT), which does the same for its headset
  stereo. In a flat frame (a menu, the map, a loading screen, as the menu squeeze's detection sees the last frame) the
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

