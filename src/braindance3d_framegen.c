// 3D Braindance Edition: lets the game's own DLSS, FSR (3 and 4) and XeSS frame generation run in 3D Mode, and gives the
// weapon its depth there.
//
// The game keeps frame generation off in 3D Mode in two places (static analysis of 2.5, research/native-fg; the
// addresses and patterns below are 2.51's, exe 3.0.88.65183):
//   - the 3D Mode settings handler sets Frame Generation to Off and greys it out whenever 3D Mode is on (it also
//     runs at start-up and on display changes, so a saved "on" doesn't survive);
//   - FlagCompute, which builds each view's render-feature bits every frame, clears feature 88 (DLSS-G), 89
//     (FSR frame generation) and 75 (XeSS frame generation) while stereo is on, so the frame graph never feeds them.
// On Samsung's monitor that is right: its weaver interlaces the eyes for the tracked eye position, and a generated
// frame would blend two woven pictures. In side by side ([Odyssey3D] SBSDebug = true) there is no weaver, and DLSS-G
// on the whole side-by-side frame works (tested through OptiScaler up to 6x), and so does the game's FSR 3.1 frame
// generation (tested in game; FSR4 and XeSS untested).
//
// Three detours through RED4ext's hooking, the addresses resolved by hash from CDPR's address library (like
// GpuApi::Present in braindance3d_menus.c):
//   - the 3D Mode handler: marks that it is running, and clears Frame Generation's greyed flag afterwards. It
//     also tells the menu squeeze which way 3D Mode was set (whether the handler asked for Off);
//   - SetFrameGeneration: skips the handler's "Off" (and so the grey) when Frame Generation is DLSS (on a PC that
//     offers DLSS frame generation), FSR3, FSR4 (the AI frame generation of AMD's RX 9000, untested), XESS (Intel
//     Arc, untested), or Off while one of those can be picked, so it keeps its setting and can be chosen in 3D Mode.
//     With a value this doesn't know (a game update's new one) selected, the game still turns it off and greys it out;
//   - FlagCompute: in 2.51 its DLSS-G, FSR and XeSS frame generation checks are inline (IsDlssgEnabled and
//     IsFsrFgEnabled were inlined), each leaving the game's own decision for the view in a register, and each feature
//     is then set as "decision && !stereo": test the decision; jz clear; test stereo; jnz clear; set. The hook opens
//     those three "jnz clear" while SBSDebug is on (their rel8 07 -> 00, so they fall through to the set: the game's
//     own decision without the stereo rule) and puts them back while it's off (flag_compute_rule). The bytes change
//     only when SBSDebug does (once, at start), before the original runs. FlagCompute runs for several views at once
//     on worker threads: each byte is one write, and either value is a whole jump to a place the game's code jumps.
// Apart from telling the menu squeeze about 3D Mode, they change nothing unless SBSDebug is on (read on every call:
// the engine ini isn't applied yet when the plugin loads), so a real 3D monitor keeps the game's rule. On a PC whose
// registered SDK is a 3D monitor's own (not this mod's stand-in), the handler hook turns SBSDebug off before the
// handler's first run (apply_output), so the game uses its stock output and all of this steps aside. Each is entered
// through a thunk that keeps the caller's registers (see REGISTER_KEEPING_THUNK). Before anything is attached, the addresses and byte patterns are
// checked (check_handler, check_framegen); if one doesn't match (a game update), that group isn't attached and the log
// says which: without the frame generation group the game keeps its rule, and without the handler group the menu squeeze
// also loses the 3D Mode switches. If only the FSR or the XeSS part doesn't match (check_fsr, check_xess), the others
// still work and that one keeps the game's rule.
// DLSS-G loads only when Frame Generation is DLSS at game start, so choosing it needs a restart, as in 2D; so do FSR and
// XeSS. With FSR at start the game presents through FidelityFX's frame generation swap chain, with XeSS through
// Intel's (libxess_fg.dll).
//
// The weapon. The game draws the arms and the gun from a camera of their own (the first-person plane, with its own
// field of view and eye separation). Up to 2.5 the plane rebuild wrote the centre's position into both eye cameras, so
// the gun looked flat, and a detour here put the eyes back. In 2.51 the rebuild places each eye camera itself, half
// the plane's separation left and right of the centre, so the weapon has its depth without a hook. What stays is the
// rule for ray tracing: with path tracing on, or ray tracing with RT Lighting, Sun Shadows or Local Shadows (the
// settings seen to break it in 2.5; RT Reflections wasn't), the ray-traced passes lit and shadowed the weapon as if
// both eyes saw it from one place, so each eye got different light and shadows on it. While SBSDebug is on and one of
// those is on, the weapon separation getter (renderer vtable +0x448) answers 0: the eye cameras sit at the centre and
// the weapon is flat at screen depth (attach_gun). That rule reads the game's settings through the lookups the frame
// generation and screen effects checks find: until the settings are found the weapon is flat too, and if those checks
// failed the getter isn't hooked and the weapon keeps the game's depth.
//
// The handler hook also turns screen effects off when 3D Mode is switched on. On a switch in the menu the game's
// handler already turns Chromatic Aberration and Film Grain off itself (its own rule for 3D Mode); in side by side
// Depth of Field, Lens Flares, Motion Blur and Vignette ghost or blur too, so right after the handler, on the same
// switch, the hook turns those off through the game's own setters, as the menu would, and turns on the Accessibility
// settings that remove the HUD's visual effects and lens distortion (they ghost too). Nothing is greyed or locked: a
// player who turns one back on keeps it until the game next runs its own effects off (a menu switch to 3D, or another
// menu event the handler treats the same way). Only then (never at start-up), only while SBSDebug is on, and only if
// its checks passed (check_effects): otherwise only the game's two go off.
//
// Fixed 3D, for viewers on a virtual screen. The view producer reads the world's eye separation and convergence through
// two renderer vtable getters (+0x440, +0x450; in 2.51 each reads the renderer global itself, no thunk), and the
// weapon's through two more (+0x448, and +0x458, which is the convergence getter again: the linker folded the two).
// With Fixed 3D on, hooks on them return fixed values (side by side and on a 3D monitor alike): the player's IPD scaled
// by the game's Depth setting through its own curve, so Immersive (s = 1) is true scale, and the distance of the
// virtual screen. The world keeps one scale instead of being re-aimed each frame. The game's comfort limits work on its
// own values, upstream of the hooks, so they no longer apply. The game still takes the separation to 0 while aiming,
// and that fade is kept (stereo_fade). The weapon follows: it gets the same convergence and a part of the separation
// (FIXED_REAL_WEAPON), scaled by Weapon Depth. Under ray tracing in side by side its eye gap stays 0 (at the screen):
// in 2.51 the plane rebuild places the weapon's eye cameras by that gap, so up to 2.5's slide of a flat weapon (a
// negative gap, to the [Stereo] WeaponDistance, now gone) would move the eye cameras themselves, crossed and far
// apart. A stub on the per-frame stereo update notes the tangent of half the horizontal field
// of view for the log (level 2, once a second, prefix "fixed:").
//
// Fixed 3D, the IPD and the screen size are on Mod Settings' page (r6\scripts\Braindance3D\FixedStereo.reds), which saves
// them to its own file on Apply. That file is read again whenever it changes, so a change applies with the game
// running. Without Mod Settings, Fixed 3D starts off with the defaults here. The screen is
// a size, not a distance, because that's what a player sees: stereo_distance turns it into metres, 30 m at 0% to 5 m at
// 100% for a virtual screen, and on to 0.83 m at 200% for a physical one. With a convergence of about 1 m and the full
// IPD, reflections in water stopped lining up with what they reflect in one eye (raster, tested in game), and the error
// grew with the shift between the eyes; at 7.5 m and over they lined up. The shift is sep / conv (the slide of
// infinity, see stereo_parallax), so a close screen shifts no more than the checked 65 mm at 7.5 m only with a very low
// Depth: at most about 0.27x at 2 m, 0.11x at 0.83 m (assumed, not tested; the README warns about it). A Nexus user
// reported RT Reflections lining up at 2 m.
// For true scale the image should fill the same width on the screen as the view is wide at that distance, so infinity
// has a parallax of exactly the eye gap. With a wider screen infinity needs the eyes to diverge.
// Ctrl+F8 turns Fixed 3D on and off for a direct comparison, until Mod Settings' file next changes, and the picture says which
// for two seconds (menus_notice).
//
// Full side by side (Output = Full SBS, or Auto in a window from 3:1), for XR glasses whose 3D mode takes a window two
// eyes wide (3840x1080: 1920x1080 per eye). The game gives each eye half the window but builds its cameras with the
// whole window's aspect, then squeezes the picture into each half: right for half SBS, where the viewer stretches each
// half back out, squashed for full SBS. One detour fixes the world: the camera build gives every camera of the 3D
// frame (the centre one with eyes and its two eye cameras) half the window's aspect and leaves it so. The game copies
// built cameras into new ones within the frame and works from their aspect again, so it has to stay halved: put back
// after the build, the lighting flipped between two looks once or twice a second, in raster and path tracing
// alike. The game sets the window's aspect afresh each frame. The camera's field of view is vertical, so each eye is a
// 16:9 picture with the window's vertical view, and the centre camera, which the game's shared screen effects (AO,
// reflections, shadows, fog, the denoisers) and the world markers work from, has the same shape as the eyes: the frame
// is laid out exactly as half SBS on a 16:9 screen, with twice the pixels across. A flat frame (a menu, the map, a
// loading screen, photo mode) is drawn by the centre once over the whole window, so there the centre keeps the
// window's aspect: halved, the map's icons sat twice as far from the middle sideways as the places they mark, and slid
// off them as the map was dragged, and photo mode's picture was stretched to twice its width. Found with the Cyberpunk VR port
// (dariulone/cyberpunk-vr-port, MIT, src/Stereo/EngineStereo.cpp). Only while [Odyssey3D] SBSDebug is on and the
// camera's aspect is at least the full SBS aspect, so a window that isn't (glasses switched to 2D) keeps half SBS.
//
// Loading screens in a window wider than 16:9 (the intro's logos and legal text, the loading screens). The game draws
// them in 3D over the world (an empty one at start), each eye's copy of the 16:9 screen squeezed into its own half,
// but puts the black bars that keep a 16:9 screen in the middle of a wider window across the whole window: they hide
// the outer half of each eye's screen, and the world shows between the two halves left (white at start). The game's
// own 3D does it, without this plugin too. While the loading layer is up in such a window, FlagCompute's stereo
// feature (98, and 99 that comes with it) is cleared, so the frame is drawn flat and the menu squeeze shows it in each
// eye as it does a menu. The layer is found by its class (inkLoadingLayer) in ink's shared layer tick, which also
// reads whether it is active. Only side by side, with the menu squeeze running (it needs the window's size), and only
// wider than 16:9: at 16:9 the bars are empty and the game's 3D draws these screens right.
// Attached unless the output is a 3D monitor's own, so Mod Settings' Output switches between Half SBS, Full SBS and Auto
// live (output_reread).
//
// Photo mode in a full SBS window. Photo mode is drawn flat, so the menu squeeze shows it, but unlike menus it isn't kept
// in a 16:9 block in the middle of the window: the picture and photo mode's own layer (inkPhotoModeLayer, with its key
// hints at the window's sides) fill the whole width, and the middle 16:9 block the squeeze shows of a menu cut a quarter
// off each side (a Nexus user's report, 2026-12-24). The same layer tick notes whether that layer is active
// (framegen_photo_mode), and while it is the squeeze shows each eye the whole frame, fitted to the eye's width.
//
// The HUD in a full SBS window. In a 3D frame ink draws two of its layers once per eye, each into its eye's half: the
// HUD (inkHUDLayer) and the game's notifications (inkGameNotificationsLayer). The game lays them out over the whole
// window and draws that whole canvas into each half, so the HUD came out squashed to half its width in each eye. Here
// the two are laid out one eye wide instead: the layer resize and the layer target (ink's own, slots 30 and 36) get
// half the window's width for them, and the shared layer tick hands their controllers the layer's own size (world
// markers need nothing more: the game camera that places them is built one eye wide by the camera build hook). The
// layer tick also lays them out again when that should change (Output, 3D Mode, a menu opening or closing), through the
// layer's own resize and target slots, only while those are the hooked functions. The tick runs on the game's job
// threads, not where the game itself resizes layers; the resize takes the layer's own lock, and this happens only when
// one of those changes. In a flat frame (a menu, the map, a loading screen: the menu squeeze's menus_flat_frame) the two
// are drawn once over the whole window, so they keep the window's layout there, as the game has it.
// And the canvas camera of each eye's UI pass, which maps the window's width to the eye's half (clip x = 2x / width -
// 1), maps half of it there instead: it is changed where a constants builder uploads it. In 2.51 a builder maps the
// constant buffer (the generic map), copies its 0x360-byte block in, then unmaps it; the hook on the map changes the
// builder's block on its stack before the copy, only when the map was called from there (its return address). 2.51
// has two builders: the camera constants builder, whose block is a camera's (the world views; in 2.5 also the UI's),
// and the canvas constants builder, which writes ink's flat canvas matrix for a canvas size and an eye kind it is
// passed (the UI passes). Either way, only when the block is a flat canvas camera (canvas_matrix: its size is the
// matrix's own), an eye's, in a full SBS window while these layers are laid out one eye wide; every copy of the canvas
// matrix in it, as the VR port's ShiftInkCamera does. Blocks left alone while they are are logged for diagnosis
// (map_rejected: a canvas builder's eye-0 full SBS block only until one is widened, as its flat passes have eye 0 by
// design, and a block that isn't a flat canvas only in the counts). Menus and loading screens are drawn flat, by the
// centre.
//
// License: MIT (see LICENSE).

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "braindance3d_menus.h"

// ---------------------------------------------------------------- game addresses (RED4ext hashes)

#define HASH_O3D_CHANGED 224667842u    // 3D Mode settings handler: void (uint8_t *event)
#define HASH_SET_FG 2555059473u        // SetFrameGeneration: uint8_t (int32_t index, uint8_t mode)
#define HASH_FLAG_COMPUTE 102052349u   // FlagCompute: uint64_t *(renderer, uint64_t flags[2], frame, settings), returns flags
#define HASH_VAR_SBSDEBUG 3257143555u  // the [Odyssey3D] SBSDebug config var

#define O3D_SIZE 0xC64           // the handler's code (2.51: 0x5EFC80-0x5F08E4, with its chained parts)
#define FLAG_COMPUTE_SIZE 0x16EA // FlagCompute and its chained body (2.51: 0x342A4B0 up to 0x342BB9A)
#define VAR_NAME 0x08            // config var: const char *name
#define VAR_GROUP 0x10           // config var: const char *group
#define VAR_VALUE 0x30           // config var: the bool value
// A list setting's var: Frame Generation's (values filled in at run time), or a fixed list such as Motion Blur's.
#define SETTING_FLAGS 0x44       // flags:
#define FLAG_FROM_FILE 0x20u     //   SETTING_FILE_VALUE holds the value read from UserSettings.json (list not built yet)
#define FLAG_LIST_BUILT 0x40u    //   a run-time list is built: SETTING_VALUES is filled, SETTING_PENDING indexes it
                                 //   (fixed lists, flags 0x8F, have their values without it)
#define FLAG_GREYED 0x800u       //   shown greyed out
#define SETTING_FILE_VALUE 0x58  // CString
#define SETTING_APPLIED 0x78     // int32: applied index
#define SETTING_PENDING 0x84     // int32: index the menu shows (what SetFrameGeneration writes)
#define SETTING_VALUES 0x90      // CString *entries at +0, uint32 size at +0xC: "Off", "DLSS", "FSR3", "FSR4", "XESS"
#define SETTING_SIZE 0xA0        //   (only those the PC supports, so indices differ between PCs)
#define CSTRING_SIZE 0x20        // CString: inline text at +0, or a heap pointer at +0 if CSTRING_HEAP;
#define CSTRING_LEN_FLAGS 0x14   //   the length in the low 30 bits of the uint32 at +0x14
#define CSTRING_HEAP 0x40000000u
#define FEATURE_DLSSG 88
#define FEATURE_FSR_FG 89
#define FEATURE_XESS_FG 75
#define FEATURE_STEREO 98
#define FEATURE_STEREO_TOO 99      // set by FlagCompute whenever it sets 98
#define FEATURE_BIT(n) (1ull << ((n) - 64)) // features 64-127 are in flags[1]
#define CLEAR_JNZ 9                // in each stereo clear: the jnz's rel8 (07 skips the set while stereo)
#define CLEAR_JNZ_GAME 0x07        //   the game's: "decision && !stereo"
#define CLEAR_JNZ_OPEN 0x00        //   ours, while SBSDebug is on: "decision"
// A camera descriptor (what the camera build takes).
#define CAMERA_FLAGS 0x399      // uint8: bit 0 = a centre camera with two eye cameras
#define CAMERA_HAS_EYES 0x01
#define BOOL_SETTING_VALUE 0x58 // a bool settings var's value (what the game's getters read)
#define HASH_WEAPON_SEP 396103095u // the weapon separation getter: float (renderer), renderer vtable +0x448
#define WEAPON_SEP_SIZE 0x73       // its code (2.51: 0x33DC380-0x33DC3F3)
#define SET_FG_SIZE 0xD8         // SetFrameGeneration's code (2.51: 0x5F5100-0x5F51D8)
#define EVENT_NO_MENU 0          // the handler's event: uint8 [0] must be 0 and
#define EVENT_MENU 1             //   [1] 1 (a switch in the menu) for the game's own effects off
#define SET_FROM_MENU 1          // the mode the handler passes the setters (as for SetFrameGeneration(0, 1))

// Byte patterns, each found exactly once in the 2.51 exe ("??" = any byte).
// Start of the 3D Mode handler (the event kept at [rsp+8], later [rbp+67h]).
static const char AOB_O3D[] =
    "48 89 4C 24 08 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 E1 48 81 EC F8 00 00 00 E8";
// In it, the 3D-on branch: mov dl,1; xor ecx,ecx then call SetFrameGeneration(0, 1) (the last E8).
static const char AOB_O3D_FG_OFF[] = "E8 ?? ?? ?? ?? 0F B6 D8 E8 ?? ?? ?? ?? B2 01 33 C9 0F B6 F8 E8";
// In it, the grey: Frame Generation's var at [rbp-31h]; its flags | 0x800 (bts 0Bh) when sil, the 3D-on branch.
static const char AOB_O3D_GREY[] = "48 8B 55 CF 8B 4A 44 8B C1 0F BA F1 0B 0F BA E8 0B 40 84 F6 0F 45 C8 89 4A 44";
// In it, the two settings it turns off on a menu switch to 3D, each found as find(group(root(), *group), *name) (2.51
// has the lookup inline), the first kept in r15, the second at [rbp-69h].
static const char AOB_O3D_EFFECT_VARS[] =
    "48 8B 3D ?? ?? ?? ?? 4C 8B F0 48 8B 1D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B D3 48 8B C8 E8 ?? ?? ?? ?? 48 8B D7 "
    "48 8B C8 E8 ?? ?? ?? ?? 48 8B 3D ?? ?? ?? ?? 4C 8B F8 48 8B 1D ?? ?? ?? ?? 48 89 45 C7 E8 ?? ?? ?? ?? 48 8B D3 "
    "48 8B C8 E8 ?? ?? ?? ?? 48 8B D7 48 8B C8 E8 ?? ?? ?? ?? 48 8B 15 ?? ?? ?? ?? 48 8B CE 48 89 45 97";
#define EFFECT_VARS_NAME1 0     // mov rdi,[CName of the first setting]
#define EFFECT_VARS_GROUP1 10   // mov rbx,[CName of its group]
#define EFFECT_VARS_ROOT1 17    // call root()
#define EFFECT_VARS_GROUP_CALL1 28 // call group(root, group)
#define EFFECT_VARS_FIND1 39    // call find(group, name): the bool setting's lookup
#define EFFECT_VARS_NAME2 44
#define EFFECT_VARS_GROUP2 54
#define EFFECT_VARS_ROOT2 65
#define EFFECT_VARS_GROUP_CALL2 76
#define EFFECT_VARS_FIND2 87
// And where it turns them off: if event[1] && !event[0]: boolSet(r15, 0, 1); boolSet([rbp-69h], 0, 1).
static const char AOB_O3D_EFFECTS_OFF[] =
    "48 8B 45 67 80 78 01 00 0F 84 ?? ?? ?? ?? 80 38 00 0F 85 ?? ?? ?? ?? 41 B0 01 33 D2 49 8B CF E8 ?? ?? ?? ?? "
    "48 8B 4D 97 41 B0 01 33 D2 E8";
#define EFFECTS_OFF_SET1 31     // the first call to boolSet (the second is the pattern's last E8)
// Start of SetFrameGeneration: it finds its settings var as var(group(root(), "/graphics/presets"),
// "FrameGeneration"), the three calls at SET_FG_ROOT, SET_FG_GROUP and SET_FG_VAR.
static const char AOB_SET_FG[] =
    "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 0F B6 EA 8B D9 E8 ?? ?? ?? ?? 48 8B 15 ?? ?? ?? ?? "
    "48 8B C8 E8 ?? ?? ?? ?? 48 8B 15 ?? ?? ?? ?? 48 8B C8 E8 ?? ?? ?? ?? 33 FF 48 8B F0 85 DB 79 04";
#define SET_FG_ROOT 25         // call root()
#define SET_FG_PRESETS 30      // mov rdx,[CName "/graphics/presets"]
#define SET_FG_GROUP 40        // call group(root, name)
#define SET_FG_NAME 45         // mov rdx,[CName "FrameGeneration"]
#define SET_FG_VAR 55          // call var(group, name)
// In SetFrameGeneration, the end (the clamp to the var's values is inline in 2.51): listSet(var, index, mode).
static const char AOB_SET_FG_SET[] = "44 0F B6 C5 8B D7 48 8B CE E8";
// Start of FlagCompute.
static const char AOB_FLAG_COMPUTE[] =
    "4C 89 4C 24 20 48 89 4C 24 08 56 57 41 54 41 57 48 83 EC 78 0F 57 C0 49 8B F0 0F 11 02";
// In it, the DLSS-G check (IsDlssgEnabled, inline): r9b = the view passed the DLSS-G checks and the Streamline object's
// four flags are set; then sl->eligible = 1.
static const char AOB_FLAG_DLSSG[] =
    "49 8B 84 24 58 46 00 00 44 38 88 43 04 00 00 74 1E 44 38 88 40 04 00 00 74 15 44 38 88 3B 04 00 00 74 0C "
    "44 38 88 0C 04 00 00 74 03 41 B1 01 C6 80 F2 01 00 00 01";
// In it, the stereo clear of feature 88: r9b && !stereo (bpl) ? bts : btr. Its jnz is the one flag_compute_rule opens.
static const char AOB_FLAG_CLEAR[] =
    "45 84 C9 74 0C 40 84 ED 75 07 48 0F BA EA 18 EB 05 48 0F BA F2 18 48 89 57 08";
// In it, after the DLSS-G check and behind the same view checks, the FSR frame generation check (IsFsrFgEnabled,
// inline): cl = fsr[0x59] && !fsr[0x5A], the FSR object at renderer+0x4668.
static const char AOB_FLAG_FSR[] = "49 8B 84 24 68 46 00 00 38 58 59 74 09 38 58 5A 75 04 B1 01";
// After it, the XeSS one: r8b = renderer->xess (+0x4678)->fgOn (+0xDD).
static const char AOB_FLAG_XESS[] = "49 8B 84 24 78 46 00 00 44 0F B6 80 DD 00 00 00";
// In it, right after the clear of 88, the one of feature 89: cl && !stereo.
static const char AOB_FLAG_CLEAR_FSR[] = "84 C9 74 0C 40 84 ED 75 07 48 0F BA EA 19 EB 05 48 0F BA F2 19 48 89 57 08";
#define CLEAR_FSR_JNZ 8         // its jnz's rel8 (it has no REX prefix on the first test)
// And the one of feature 75: r8b && !stereo.
static const char AOB_FLAG_CLEAR_XESS[] = "45 84 C0 74 0C 40 84 ED 75 07 48 0F BA EA 0B EB 05 48 0F BA F2 0B 48 89 57 08";

// The weapon separation getter: under the Odyssey object's lock, min(od+6F0h * Weapon Depth (+70h) * s (+6Ch) /
// od+4Ch, the world's separation +570h): metres. The view producer reads it once a frame for the first-person plane:
// the plane rebuild places its eye cameras half of it left and right of the centre.
static const char AOB_WEAPON_SEP[] =
    "48 89 5C 24 08 57 48 83 EC 20 48 8B 05 ?? ?? ?? ?? 48 8B B8 80 46 00 00 48 8D 4F 38 E8 ?? ?? ?? ?? "
    "F3 0F 10 87 F0 06 00 00 33 C9 F3 0F 59 47 70 F3 0F 59 47 6C F3 0F 5E 47 4C F3 0F 5D 87 70 05 00 00";
#define GETTER_RENDERER 10        // in the getters: mov rax,[renderer global]

// Full SBS. The camera build: (camera descriptor), builds its matrices from its field of view (+0x20) and aspect.
#define HASH_CAMERA_BUILD 1097666260u
#define CAMERA_BUILD_SIZE 0xA57      // its code (2.51: 0x5E3A90-0x5E44E7)
#define CAMERA_FOV 0x20              // float: the vertical field of view, degrees (logged)
#define CAMERA_ASPECT 0x28           // float: width / height, the window's (3.5556 at 3840x1080)
#define CAMERA_EYE_KIND 0x398        // uint8: 1 left eye, 2 right eye
#define CAMERA_IS_EYE 0x02           // CAMERA_FLAGS bit 1: an eye camera, built off-axis for its eye
#define FULL_SBS_MAX_ASPECT 8.0f     // a window wider than this isn't two eyes (or the descriptor isn't what we think)
#define CAMERA_VIEW_SIZE 0x378       // int32 width, height: the view's size in pixels (the jitter's); 0 or 1 if not set
// The camera build's start (the descriptor in rdi), and its eye branch: test byte [rdi+399h],2; jz; cmp byte
// [rdi+398h],1.
static const char AOB_CAMERA_BUILD[] =
    "4C 8B DC 49 89 5B 10 57 48 81 EC F0 00 00 00 41 0F 29 73 E8 4C 8D 49 40 41 0F 29 7B D8 4C 8D 41 44 45 0F 29 43 C8 "
    "49 8D 43 08 45 0F 29 4B B8 48 8B F9";
static const char AOB_CAMERA_EYE[] = "F6 87 99 03 00 00 02 0F 84 ?? ?? ?? ?? 80 BF 98 03 00 00 01";
// In it, the eye's off-axis projection gets the aspect: movss xmm2,[rdi+28h] (then the call).
static const char AOB_CAMERA_EYE_ASPECT[] = "0F 29 54 24 50 F3 0F 10 57 28 E8";

// Loading screens: ink's layer tick, (layer, tick, jobs), shared by every layer class (slot 33 of their vtables).
#define HASH_LAYER_TICK 616175466u
#define LAYER_TICK_SIZE 0x1F3        // 2.51: 0xC8CD60-0xC8CF53
#define LAYER_ACTIVE 0xB0            // uint8: inkLayer's active flag
#define CLASS_PARENT 0x10            // RTTI class (what an object's first virtual, GetNativeType, returns): its parent
#define CLASS_NAME 0x18              //   and its name, a CName (FNV-1a 64 of the text)
#define CLASS_DEPTH 8                // parents looked at for inkLayer
#define LOADING_CLASSES 64           // layer vtables remembered (the game has a dozen layer classes)
#define LOADING_TICK_FRAMES 30       // game frames a loading layer counts as up after its last tick (a load skips some)
#define WIDE_WINDOW_ASPECT 1.8f      // wider than 16:9 (1.7778), with room for an odd pixel
// The layer tick's start: it reads the tick's time (+0), view (+8), flag (+0x18) and size (+0x10, +0x14).
static const char AOB_LAYER_TICK[] =
    "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 54 41 56 41 57 48 81 EC 80 00 00 00 65 48 8B 04 25 "
    "58 00 00 00 48 8B E9 4C 8B 32 33 DB 4C 8B 7A 08 49 8B F0 44 0F B6 62 18 0F 29 74 24 70 F3 0F 10 72 10 0F 29 7C 24 "
    "60 F3 0F 10 7A 14";

// The HUD in a full SBS window: ink's layer resize and layer target (layer, width, height[, target]), shared by the
// layer classes, and the generic constant buffer map (buffer, -, offset, size) that the camera constants builder
// copies its block into.
#define HASH_LAYER_RESIZE 376311189u
#define HASH_LAYER_TARGET 915085273u
#define HASH_CB_MAP 2223706027u
#define HASH_CAMERA_CONSTS 2806991262u        // the camera constants builder (camera shader constants, 0x360 bytes)
#define LAYER_RESIZE_SIZE 0x344      // 2.51: 0xC8C8F0-0xC8CC34, with its chained parts
#define LAYER_TARGET_SIZE 0xEF       // 2.51: 0xCE1B20-0xCE1C0F
#define CB_MAP_SIZE 0x179            // 2.51: 0x38E9320-0x38E9499, with its chained parts
#define CAMERA_CONSTS_SIZE 0x1022    // 2.51: 0x3487D30-0x3488D52
#define HASH_CANVAS_CONSTS 1675180874u // the canvas constants builder (ink's flat canvas camera, 0x360 bytes)
#define CANVAS_CONSTS_SIZE 0x36E     // 2.51: 0x3487940-0x3487CAE
#define LAYER_SLOT_RESIZE 30         // vtable slots (+0xF0, +0x120)
#define LAYER_SLOT_TARGET 36
#define LAYER_SIZE 0x30              // float width, height: the layer's own size (what resize and target set)
#define LAYER_TARGET 0x38            // the layer's own target, NULL if it has none (what the layer target sets)
#define INK_CAMERA_BYTES 0x360       // the camera block (CameraShaderConsts, 856 bytes, rounded up)
#define INK_CAMERA_CANVAS 188        // floats: the canvas width, height
#define INK_CAMERA_EYE 852           // int32: the eye the pass draws, 0 a flat frame, 1 left, 2 right (2.5: 848; 2.51 put
                                     // the camera's eye separation, +0x3C0, at 848)
// Where the builder's block is, from the buffer handle it passes the map: its frame has rbp = rsp + 100h (the
// prologue), the handle at rbp+818h and the block at rsp+70h.
#define CONSTS_BLOCK_FROM_BUFFER 0x8A8
// The same for the canvas constants builder: rbp = rsp + 100h, the handle at rbp+318h (its sixth argument's slot, in
// its caller's frame) and the block at rsp+20h.
#define CANVAS_BLOCK_FROM_BUFFER 0x3F8
#define HUD_RELAYOUT_MS 1000         // a layer laid out again at most this often
// The layer resize's start (layer in r15, width in edi, height in ebx), and its "same size" test of +0x30 / +0x34.
static const char AOB_LAYER_RESIZE[] =
    "48 8B C4 55 53 57 41 55 41 56 41 57 48 8D 68 A1 48 81 EC B8 00 00 00 0F 29 70 B8 45 33 F6 0F 29 78 A8 4C 8B F9";
static const char AOB_LAYER_RESIZE_SAME[] = "F3 49 0F 2C 47 30 3B C7 75 0E F3 49 0F 2C 47 34 3B C3";
// The layer target's start: it stores the target at +0x38, then the width and height as floats at +0x30 / +0x34.
static const char AOB_LAYER_TARGET[] =
    "48 89 5C 24 10 48 89 6C 24 18 48 89 74 24 20 57 48 83 EC 30 8B C2 0F 57 C9 0F 57 C0 4C 89 49 38 48 8B D9";
static const char AOB_LAYER_TARGET_SIZE[] = "F3 0F 11 49 30 F3 0F 11 4C 24 40 F3 0F 11 41 34";
// The map's start, through its first write of edx. It returns the place to copy to, or NULL.
static const char AOB_CB_MAP[] =
    "4C 8B DC 53 56 57 48 83 EC 50 48 8B F9 41 8B D9 8B 09 41 8B F0 8D 41 FF 3D FE FF FF 7F 0F 87 ?? ?? ?? ?? 83 FB 01 "
    "0F 82 ?? ?? ?? ?? 4D 89 6B 18 8D 51 FF";
// The camera constants builder's start: rbp = rsp + 100h (lea rbp,[rax-7E8h] after three pushes; sub rsp,8D0h).
static const char AOB_CAMERA_CONSTS[] =
    "48 8B C4 48 89 58 08 48 89 70 10 48 89 78 18 4C 89 68 20 55 41 56 41 57 48 8D A8 18 F8 FF FF 48 81 EC D0 08 00 00";
// In it: the canvas size stored at block float 188 (movaps [rbp+260h], xmm2: the block is at rbp-90h), and the
// upload: the camera's eye separation and eye kind into the block (+848, +852), then map(&[rbp+818h], 0, 0x360)
// (the last E8), and the copy from the block (rsp+70h), six 0x80-byte steps and the rest, after it.
static const char AOB_CONSTS_CANVAS[] = "0F 29 95 60 02 00 00";
static const char AOB_CONSTS_UPLOAD[] =
    "0F B6 87 98 03 00 00 48 8D 8D 18 08 00 00 F3 0F 10 87 C0 03 00 00 41 B9 60 03 00 00 8B 9D 28 08 00 00 45 33 C0 "
    "F3 0F 11 85 C0 02 00 00 89 85 C4 02 00 00 89 9D 18 08 00 00 E8";
static const char AOB_CONSTS_COPY[] = "48 85 C0 0F 84 ?? ?? ?? ?? 48 8D 54 24 70 B9 06 00 00 00";
// The canvas constants builder (rcx, width, height, slot, buffer handle, eye kind): its start, rbp = rsp + 100h (lea
// rbp,[rax-2E8h] after one push; sub rsp,3E0h); in it, the canvas matrix's 2 / width and -2 / height (divss by the
// width in xmm8 and the height in xmm9), its first row at block float 0 (movaps [rsp+20h], xmm3), the canvas size at
// block float 188 (movaps [rbp+210h], xmm2: the block is at rbp-0E0h), and the upload: the map's arguments (r9d
// 0x360, r8d 0, rcx &[rbp+318h]) and every instruction from them to the map call (the E8), all of it as 2.51 has it,
// so nothing changes rcx, r8 or r9 in between (movaps / movdqa of the rest of the block, the canvas size at
// [rbp+210h] among them, the eye kind into block +852, [rbp+274h], and the handle into [rbp+318h]), in two patterns
// one right after the other; and the copy from the block (rsp+20h), six 0x80-byte steps and the rest, right after the
// call.
static const char AOB_CANVAS_CONSTS[] =
    "48 8B C4 48 89 58 08 48 89 78 10 55 48 8D A8 18 FD FF FF 48 81 EC E0 03 00 00";
static const char AOB_CANVAS_MATRIX[] = "F3 41 0F 5E C1";
static const char AOB_CANVAS_MATRIX_W[] = "F3 41 0F 5E D0";
static const char AOB_CANVAS_ROW[] = "0F 29 5C 24 20";
static const char AOB_CANVAS_SIZE[] = "0F 29 95 10 02 00 00";
static const char AOB_CANVAS_ARGS[] =
    "41 B9 60 03 00 00 0F 16 D6 45 33 C0 66 0F 7F 8D 80 01 00 00 0F 28 CE 89 8D 58 02 00 00 48 8D 8D 18 03 00 00 "
    "0F 29 95 10 02 00 00 44 0F 29 9D 20 01 00 00 0F 29 B5 30 01 00 00 0F 29 BD 40 01 00 00 44 0F 29 95 50 01 00 00";
static const char AOB_CANVAS_UPLOAD[] =
    "44 0F 29 95 60 01 00 00 0F 29 85 70 01 00 00 44 0F 29 95 90 01 00 00 44 0F 29 9D A0 01 00 00 0F 29 BD B0 01 00 00 "
    "0F 29 B5 C0 01 00 00 44 0F 29 95 D0 01 00 00 0F 29 AD E0 01 00 00 0F 29 AD F0 01 00 00 0F 29 AD 00 02 00 00 "
    "44 0F 29 9D 20 02 00 00 44 0F 29 95 40 02 00 00 89 85 74 02 00 00 89 9D 18 03 00 00 E8";
static const char AOB_CANVAS_COPY[] = "48 85 C0 0F 84 ?? ?? ?? ?? 48 8D 4C 24 20 BA 06 00 00 00";

// Fixed 3D. The view producer reads these two through renderer vtable +0x440 and +0x450 (metres; the eye cameras sit
// half the separation left and right of the centre, and the convergence is the distance with no parallax between the
// eyes). Each is a getter that reads the renderer global, then the Odyssey object's field under its lock.
#define HASH_CAMERA_SEP 3240627021u    // eye separation: float (renderer)
#define HASH_CAMERA_CONV 3494908426u   // convergence: float (renderer); also renderer vtable +0x458, the weapon's
#define HASH_RENDERER 1931610229u      // the global renderer pointer
#define HASH_STEREO_UPDATE 605631106u  // the per-frame stereo update (2.51: one function with what was its body)
#define HASH_STEREO_SETTINGS 2362578306u // the Odyssey object's settings setter (Depth, Weapon Depth)
#define CAMERA_GETTER_SIZE 0x5C        // 2.51: 0x33DC320-0x33DC37C and 0x33DC400-0x33DC45C
#define STEREO_UPDATE_SIZE 0xFAD       // 2.51: 0x345BEE0-0x345CE8D
#define STEREO_SETTINGS_SIZE 0xE2      // 2.51: 0x345D8E0-0x345D9C2
#define RENDERER_ODYSSEY 0x4680        // the renderer's Odyssey object. In it, under its lock (read without: a log):
#define OD_DEPTH 0x6C                  //   float s, the Depth slider through its curve (0..2, 1 at Depth 0.7)
#define OD_WEAPON_DEPTH 0x70           //   float: the Weapon Depth slider, 0..1
#define OD_NEAR 0x78                   //   float: 5th percentile of the depth histogram, metres
#define OD_FAR 0x7C                    //   float: 95th percentile
#define OD_VALID 0x88                  //   uint8: the histogram is valid
#define OD_FAR_PIXELS 0x528            //   uint32: pixels counted for the far limit
#define OD_CONV 0x56C                  //   float: the convergence the getter returns
#define OD_SEP 0x570                   //   float: the separation the getter returns, taken to 0 while aiming
#define OD_CONV_TARGET 0x57C           //   float: what the convergence moves to
#define OD_SEP_TARGET 0x580            //   float: what the separation moves to (before the motion comfort)
#define OD_AIM 0x5A8                   //   uint8: 1 while aiming, when the game takes the separation to 0
#define OD_SIZE 0x6F4                  //   at least: the weapon getter reads +0x6F0
#define FIXED_REAL_WEAPON 0.5f         // The real weapon's share of the fixed separation at Weapon Depth 1: closer to the
                                       // game's look, about 10 mm at Immersive's 0.3 (V in the headset, 2026-11-02)
#define FADE_BACK_MS 2000              // after aiming, the fade follows the game's separation back for at most this long,
#define FADE_RAMP_MS 300               //   then ramps on to 1 over this long
#define FIXED_SEP_DEFAULT 0.065f       // The eye gap, metres
#define FIXED_SIZE_DEFAULT 50.0f       // The display size, percent. The page's defaults are the same.
// How far away Virtual Desktop's cinema screen feels, by V in the headset on 2026-11-02, at its smallest and largest
// size (V first said 5 or 10 m, then chose 5): Screen size 0% and 100%. The page goes on to DISPLAY_SIZE_MAX on the same
// curve, closer than a virtual cinema's front row, for physical screens: a 3D projector or TV a few metres away (150% is
// 2.04 m), a 3D monitor on a desk (200% is 0.83 m). A Nexus user with a 135" projector played at 2 m (2026-12-01).
#define SCREEN_BACK_ROW 30.0f
#define SCREEN_FRONT_ROW 5.0f
#define DISPLAY_SIZE_MAX 200.0f
// The getters: mov rax,[renderer global]; rdi = rax->odyssey; lock; return the float at +0x570 or +0x56C.
static const char AOB_CAMERA_SEP[] =
    "48 89 5C 24 08 57 48 83 EC 20 48 8B 05 ?? ?? ?? ?? 48 8B B8 80 46 00 00 48 8D 4F 38 E8 ?? ?? ?? ?? "
    "F3 0F 10 87 70 05 00 00";
static const char AOB_CAMERA_CONV[] =
    "48 89 5C 24 08 57 48 83 EC 20 48 8B 05 ?? ?? ?? ?? 48 8B B8 80 46 00 00 48 8D 4F 38 E8 ?? ?? ?? ?? "
    "F3 0F 10 87 6C 05 00 00";
// The stereo update's start (the object's stereo state, od+40h, in rcx), through its stack arguments' float at
// [rbp+98h] (rbp = the entry rsp - 58h: so 40h above the return address), which is 1 over the camera's projection M00
// (its caller divides by [camera+270h]), so tan(hfov / 2).
static const char AOB_STEREO_UPDATE[] =
    "48 8B C4 55 56 57 41 55 41 57 48 8D 68 A8 48 81 EC 30 01 00 00 0F 29 78 A8 48 8D 71 38 44 0F 29 90 78 FF FF FF "
    "48 8B F9 44 0F 29 98 68 FF FF FF BA 08 00 00 00 F3 44 0F 10 9D 98 00 00 00";
// In it, the aiming argument (the next one up the stack) stored at state+568h (od+5A8h), which takes both separation
// targets to 0 while it's set.
static const char AOB_STEREO_AIM[] =
    "44 0F B6 AD A0 00 00 00 89 87 5C 05 00 00 F3 41 0F 10 A0 24 08 00 00 F3 0F 11 A7 60 05 00 00 44 88 AF 68 05 00 00";
// In the settings setter (od in rbp, the settings in rsi): od+6Ch = max(Depth's curve, 0), and od+70h = Weapon Depth.
static const char AOB_STEREO_DEPTH[] = "0F 2F 06 48 8D 44 24 38 C7 44 24 38 00 00 00 00 48 0F 42 C6 8B 00 89 45 6C";
static const char AOB_STEREO_WEAPON[] = "8B 46 04 89 45 70 8B 46 08 89 85 C4 04 00 00";

typedef uintptr_t (*ResolveFn)(uint32_t hash);
typedef void (*O3dChangedFn)(uint8_t *event);
typedef uint8_t (*SetFgFn)(int32_t index, uint8_t mode);
typedef uint64_t *(*FlagComputeFn)(uint8_t *renderer, uint64_t *flags, void *frame, void *settings);
typedef void *(*RootFn)(void);
typedef void *(*FindFn)(void *parent, uint64_t cname);
typedef int64_t (*CameraBuildFn)(uint8_t *camera);
// What ink's layer tick gets: the time, the UI view, the screen the layer's controllers place things in (the render
// window's) and a flag.
typedef struct {
    void *time;
    void *view;
    float size[2];
    uint8_t flag;
    uint8_t pad[7];
} LayerTick;
typedef int64_t (*LayerTickFn)(uint8_t *layer, const LayerTick *tick, void *jobs);
typedef int64_t (*LayerResizeFn)(uint8_t *layer, int32_t width, int32_t height);
typedef int64_t (*LayerTargetFn)(uint8_t *layer, int32_t width, int32_t height, void *target);
typedef void *(*CbMapFn)(void *buffer, uintptr_t rdx, uint32_t offset, uint32_t size); // rdx: unused by the map
typedef const uint8_t *(*NativeTypeFn)(const void *object);
typedef float (*CameraFloatFn)(void *renderer);
typedef void (*BoolSetFn)(uint8_t *var, uint8_t value, uint8_t mode);
typedef void (*ListSetFn)(uint8_t *var, int32_t index, uint8_t mode);

// Frames whose frame generation feature was put back, for the log.
typedef struct {
    volatile LONG64 restored;
    LONG64 lastRestored;
    DWORD lastSummary;
} RestoreCount;

static struct {
    O3dChangedFn o3dOrig;
    SetFgFn setFgOrig;
    FlagComputeFn flagOrig;
    int fsr;                      // the FSR checks passed (else FSR keeps the game's rule)
    int xess;                     // the XeSS checks passed (else XeSS keeps the game's rule)
    uint8_t *clearJumps[3];       // FlagCompute's three stereo clears' jnz rel8 (88, 89, 75; NULL: keeps the game's)
    volatile LONG clearsOpen;     //   they're open (CLEAR_JNZ_OPEN): set while SBSDebug is on
    volatile LONG clearsBusy;     //   a thread is changing them
    RootFn root;
    FindFn group, var;
    const uint64_t *presetsName, *fgName; // the CNames SetFrameGeneration passes
    const uint8_t *sbsVar;
    int framegen;                 // the frame generation hooks are attached (not only the handler's)
    volatile DWORD handlerThread; // the thread running the 3D Mode handler, 0 when it isn't running
    int offAsked;                 // that handler call asked for Frame Generation Off (its 3D-on branch)
    uint32_t *keptFlags;          // and it was kept: Frame Generation's flags, NULL if not kept
    RestoreCount dlssgCount, fsrCount, xessCount;
    CameraFloatFn sepOrig;        // the weapon separation getter (NULL if not hooked)
    int rtRule;                   //   the ray tracing rule applies: the settings lookups were found
    volatile LONG sepZeroed;      //   it last answered 0 for ray tracing (for the log)
    uint8_t *volatile rtVars[5];  // the ray tracing settings (RT_BOOLS, then RT Lighting), found when 3D Mode goes on
    int32_t rtLightingOff;        //   RT Lighting's index of Off
    int rtSearched;               //   looked for once (the settings exist from start-up, so a miss stays a miss)
    FindFn boolFind;              // the effects off (all set when its checks passed, else NULL): the game's lookup
    BoolSetFn boolSet;            //   of a bool setting in a group, its bool setter, its list setter, and the CNames of the two
    ListSetFn listSet;            //   settings the game turns off itself (read when used: filled at run time)
    const uint64_t *gameOff[2];
    const uint64_t *effectsGroup; //   and the CName of their group ("/graphics/basic"), the group used for all six
} fg;

// Fixed 3D.
static struct {
    CameraFloatFn sepOrig, convOrig;
    uint8_t *const *renderer;  // the global renderer pointer
    volatile LONG calls;       // separation reads since the last log line
    volatile LONG logTick;     // GetTickCount of the last log line
    volatile LONG busy;        // a thread is in the tick or the keys (they share what's below with no lock)
    volatile LONG reloadTick;  // GetTickCount of the last settings check from ink's layer tick (settings_tick)
    int fadeChecked;           // the aim flag, Depth and Weapon Depth are where the checks found them (else only
                               // "faded right out" is seen, and Depth and Weapon Depth count as 1)
    volatile LONG fading;      // the fade: the game's separation is going to 0 for aiming, or coming back
    volatile float fadeFrom;   //   what it was when aiming began
    volatile float lastSep;    //   the game's separation at the last read outside a fade
    volatile DWORD aimEnded;   //   when aiming ended (0: still aiming)
    volatile DWORD rampStart;  //   when the fade's end began ramping to 1 (0: not yet)
    volatile float rampFrom;   //   the fade then
    wchar_t modIni[MAX_PATH];  // Mod Settings' user.ini ("" without a folder)
    FILETIME modIniTime;       // when it was last read
    volatile LONG fixed;       // fixed mode is on
    volatile float sep, conv;  // the eye gap, the distance from the screen
    int wasActive;             // for the log
    volatile LONG keyTick;     // GetTickCount of the last look at the keys
    int keyDown;               // Ctrl+F8 was down then
} stereo;

// The output: side by side, or the game's stock path for a glasses-free 3D monitor (framegen_set_output).
static struct {
    int monitor;               // OUTPUT_MONITOR: SBSDebug is turned off at the 3D Mode handler
    uint8_t *var;              // the [Odyssey3D] SBSDebug config var, NULL if it didn't check out
    float fullSbsAspect;       // from this window aspect side by side is full SBS (0: never)
    int autoOutput;            // what Mod Settings' Output = Auto stands for (framegen_set_output_auto)
    wchar_t modOutput[32];     // Mod Settings' Output as last read ("" before the page's first Apply)
    int modOutputSeen;         //   and whether it has been read yet (the first read only notes it)
} output;

// Full SBS (check_full_sbs).
static struct {
    CameraBuildFn buildOrig;
    volatile LONG builtLogged[2], leftLogged;     // centre, eye
    volatile float window;     // the window's aspect, from a camera's view size (0 until one has it)
    volatile LONG windowLogged;
    volatile LONG centreKey;   // the centre camera last logged (field of view and aspect, rounded)
    volatile DWORD centreTick;
    volatile LONG flatCentre;  // the last centre camera of a full SBS window kept the window's aspect (a flat frame)
    volatile LONG flatKept;    //   how many centre builds kept it since the last line about it
} full;

// Loading screens drawn flat in a wide window (check_loading), and photo mode's layer (framegen_photo_mode).
static struct {
    LayerTickFn tickOrig;
    SRWLOCK lock;                              // guards the class table
    const void *vtables[LOADING_CLASSES];      // layer vtables seen
    uint8_t kinds[LOADING_CLASSES];            //   and what they are: LAYER_*
    int count;
    volatile LONG64 upFrame;   // menus_game_frame() + 1 when the loading layer was last ticked active; 0: not up
    volatile LONG up, flat;    // logged states: the layer up, its frames drawn flat
    volatile LONG classesLogged;
    volatile LONG64 flatFrames;
    volatile LONG64 photoFrame; // menus_game_frame() + 1 when photo mode's layer was last ticked active; 0: not up
    volatile LONG photoUp;      // logged state: photo mode's layer up
} loading;
enum { LAYER_OTHER = 1, LAYER_LOADING = 2, LAYER_UNKNOWN = 3, LAYER_PER_EYE = 4, LAYER_PHOTO = 5 };

// The HUD laid out one eye wide in a full SBS window (check_hud).
static struct {
    LayerResizeFn resizeOrig;
    LayerTargetFn targetOrig;
    CbMapFn mapOrig;
    uintptr_t mapReturn;                         // where the camera constants builder's map call returns to
    uintptr_t canvasReturn;                      // where the canvas constants builder's map call returns to
    const void *resizeFn, *targetFn;             // the game's layer resize and target (what a layer's slots hold)
    volatile LONG on;                            // all three hooks are attached
    struct { const uint8_t *layer; DWORD tick; } stuck[4]; // per-eye layers whose layout didn't take, and when
    struct { const uint8_t *volatile layer; volatile LONG eyes; } laid[4]; // per-eye layers and hud_eyes at their last
                                                                            // layout (eyes_were; for the log)
    volatile LONG slotsLogged;
    uint8_t *volatile stereoVar;                 // the 3D Mode setting, NULL until found
    volatile LONG stereoSearched;
    volatile LONG oneEye;                        // the per-eye layers were last laid out one eye wide
    volatile LONG64 widened;                     // canvas cameras changed (for the log)
    volatile LONG widenedLogged;
    volatile LONG64 rejected[4];                 // the canvas builder's blocks left alone, by why (MAP_*), one eye wide
    volatile LONG rejectLogged[2][4], summaryLogged, otherCallerLogged; // [the canvas builder][why]
    float lastRow[4];                            // the last canvas builder's block that wasn't a flat canvas: row 0
    int32_t lastEye;                             // and its eye kind (diagnostics only: not read as a whole)
} hud;
enum { MAP_NOT_CANVAS, MAP_EYE, MAP_WINDOW, MAP_NO_BLOCK }; // why a builder's block wasn't widened
#define MAP_SUMMARY_AFTER 2000 // canvas builder's blocks left alone with none widened before the log sums up why

// Read by name from bd3d_stub_stereo_update.
__attribute__((used)) volatile float bd3d_stereo_tan;   // tan(hfov / 2) of the last stereo update, 0: none yet
__attribute__((used)) void *bd3d_stereo_update_orig;

// ---------------------------------------------------------------- byte patterns

// Parses "48 8B ?? 05" into bytes and a mask (0 for "??"). Returns the length, 0 if malformed or too long.
static int aob_parse(const char *s, uint8_t *bytes, uint8_t *mask, int max)
{
    int n = 0;
    while (*s) {
        if (*s == ' ') { s++; continue; }
        if (n == max || !s[1]) return 0;
        if (s[0] == '?' && s[1] == '?') {
            bytes[n] = 0;
            mask[n] = 0;
        } else {
            char hex[3] = { s[0], s[1], 0 }, *end;
            unsigned long v = strtoul(hex, &end, 16);
            if (*end) return 0;
            bytes[n] = (uint8_t)v;
            mask[n] = 1;
        }
        n++;
        s += 2;
        if (*s && *s != ' ') return 0;
    }
    return n;
}

static int aob_at(const uint8_t *p, const uint8_t *bytes, const uint8_t *mask, int n)
{
    for (int i = 0; i < n; i++)
        if (mask[i] && p[i] != bytes[i]) return 0;
    return 1;
}

// The offset of the only match of pattern in [p, p + size), or -1 if it isn't there or is there more than once.
static long aob_find_unique(const uint8_t *p, size_t size, const char *pattern)
{
    uint8_t bytes[128], mask[128];
    int n = aob_parse(pattern, bytes, mask, (int)sizeof(bytes));
    if (!n || (size_t)n > size) return -1;
    long found = -1;
    for (size_t i = 0; i + n <= size; i++) {
        if (!aob_at(p + i, bytes, mask, n)) continue;
        if (found >= 0) return -1;
        found = (long)i;
    }
    return found;
}

// The number of bytes in a pattern written as above.
static int aob_len(const char *pattern) { return (int)(strlen(pattern) + 1) / 3; }

// Where an E8 rel32 call goes, and what a 7-byte RIP-relative mov reads.
static uintptr_t call_target(const uint8_t *call) { return (uintptr_t)(call + 5) + *(const int32_t *)(call + 1); }

// How many E8 calls to target there are in [p, p + size).
static int count_calls(const uint8_t *p, size_t size, uintptr_t target)
{
    int n = 0;
    for (size_t i = 0; i + 5 <= size; i++)
        if (p[i] == 0xE8 && call_target(p + i) == target) n++;
    return n;
}
static uintptr_t rip_operand(const uint8_t *insn) { return (uintptr_t)(insn + 7) + *(const int32_t *)(insn + 3); }

// ---------------------------------------------------------------- memory checks

// Whether [p, p + size) lies inside the game exe's image.
static int in_exe(uintptr_t p, size_t size)
{
    const uint8_t *base = (const uint8_t *)GetModuleHandleW(NULL);
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)base;
    if (!base || dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    const IMAGE_NT_HEADERS64 *nt = (const IMAGE_NT_HEADERS64 *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;
    uintptr_t lo = (uintptr_t)base, hi = lo + nt->OptionalHeader.SizeOfImage;
    return p >= lo && p < hi && size <= hi - p;
}

static int readable(const void *p, size_t size)
{
    MEMORY_BASIC_INFORMATION mbi;
    if (!p || !VirtualQuery(p, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) return 0;
    if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return 0;
    return (const char *)p + size <= (const char *)mbi.BaseAddress + mbi.RegionSize;
}

static int text_is(const char *p, const char *want) { return readable(p, strlen(want) + 1) && strcmp(p, want) == 0; }

// ---------------------------------------------------------------- run-time checks

// The engine sets the var after the plugin loads and may change it at any time, so it's read anew on every call: a
// volatile read, which the compiler can't merge with an earlier one or move across a write it can't see.
static int sbs_debug(void) { return *(const volatile uint8_t *)(fg.sbsVar + VAR_VALUE) != 0; }

static float full_sbs_aspect(int o) { return o == OUTPUT_SBS ? FULL_SBS_AUTO : o == OUTPUT_FULL_SBS ? FULL_SBS_FORCED : 0.0f; }

void framegen_set_output(int o)
{
    output.monitor = o == OUTPUT_MONITOR;
    output.fullSbsAspect = full_sbs_aspect(o);
}

void framegen_set_output_auto(int o) { output.autoOutput = o; }

// Mod Settings' Output, read again: a change switches side by side between half, full and auto at once (the cameras are
// made again each frame). The first read only notes it (the auto-setup applied it at start). A 3D monitor's own output
// is decided at start: a switch to or from it is logged and waits for a restart.
static void output_reread(const wchar_t *modIni)
{
    wchar_t v[32] = L"";
    if (modIni[0]) GetPrivateProfileStringW(MOD_SETTINGS_SECTION, L"Output", L"", v, 32, modIni);
    int seen = output.modOutputSeen;
    output.modOutputSeen = 1;
    if (seen && wcscmp(v, output.modOutput) == 0) return;
    wcsncpy(output.modOutput, v, 31);
    output.modOutput[31] = 0;
    if (!seen) return;
    int o = _wcsicmp(v, L"HalfSBS") == 0 || wcscmp(v, L"1") == 0   ? OUTPUT_HALF_SBS
            : _wcsicmp(v, L"FullSBS") == 0 || wcscmp(v, L"2") == 0 ? OUTPUT_FULL_SBS
                                                                   : output.autoOutput;
    if (output.monitor || o == OUTPUT_MONITOR) {
        plugin_log(1, "output: Mod Settings' Output is now '%ls': a 3D monitor's own output is chosen at start, so this "
                      "waits for a restart",
                   v);
        return;
    }
    output.fullSbsAspect = full_sbs_aspect(o);
    plugin_log(1, "output: Mod Settings' Output is now '%ls': %s", v[0] ? v : L"Auto",
               o == OUTPUT_HALF_SBS   ? "half side by side"
               : o == OUTPUT_FULL_SBS ? "full side by side (half in a window less than twice as wide as tall)"
                                      : "side by side: full in a window at least 3 times as wide as tall, else half");
}

static int full_sbs_window(float width, float height);

int framegen_full_sbs(unsigned width, unsigned height) { return full.buildOrig && full_sbs_window((float)width, (float)height); }

int framegen_side_by_side(void) { return !fg.sbsVar || sbs_debug(); }

// For a glasses-free 3D monitor: turns SBSDebug off, which the engine ini turned on. Called on every 3D Mode handler
// call, before the handler runs: its first call, at start-up, comes after the engine ini is applied (the log shows
// SBSDebug on there), and the game asks for the monitor's weaver only when it draws a stereo frame with SBSDebug off.
// Nothing sets it back on but the ini, so in practice this writes once.
static void apply_output(void)
{
    if (!output.monitor || !output.var) return;
    volatile uint8_t *value = (volatile uint8_t *)(output.var + VAR_VALUE);
    if (!*value) return;
    *value = 0;
    plugin_log(1, "output: [Odyssey3D] SBSDebug turned off: 3D Mode uses the game's own output for a 3D monitor (no "
                  "side by side; frame generation, the weapon's depth and the screen effects keep the game's rules)");
}

// Frame Generation's settings var, found the way SetFrameGeneration finds it. NULL if it isn't readable as expected.
static uint8_t *fg_var(void)
{
    uint8_t *var = fg.var(fg.group(fg.root(), *fg.presetsName), *fg.fgName);
    return readable(var, SETTING_SIZE) ? var : NULL;
}

// Copies a CString into out (NUL-terminated). 0 if it isn't readable or doesn't fit.
static int read_cstring(const uint8_t *s, char *out, size_t size)
{
    if (!readable(s, CSTRING_SIZE)) return 0;
    uint32_t lenFlags = *(const uint32_t *)(s + CSTRING_LEN_FLAGS), len = lenFlags & 0x3FFFFFFFu;
    const char *text = lenFlags & CSTRING_HEAP ? *(const char *const *)s : (const char *)s;
    if (len >= size || (len && !readable(text, len))) return 0;
    memcpy(out, text, len);
    out[len] = 0;
    return 1;
}

// The Frame Generation value the menu shows ("Off", "DLSS", "FSR3", "FSR4" or "XESS"), logged with the var's state.
// 0 if it can't be read. (The game's own GetFrameGenerationMode reads only the value from the file, which the game
// empties once the list is built: it answers "unknown" from then on.)
static int fg_value(const uint8_t *var, char *out, size_t size)
{
    uint32_t flags = *(const uint32_t *)(var + SETTING_FLAGS);
    int32_t pending = *(const int32_t *)(var + SETTING_PENDING), applied = *(const int32_t *)(var + SETTING_APPLIED);
    const uint8_t *values = *(const uint8_t *const *)(var + SETTING_VALUES);
    uint32_t count = *(const uint32_t *)(var + SETTING_VALUES + 0xC);
    int ok = 0;
    if (flags & FLAG_LIST_BUILT)
        ok = pending >= 0 && (uint32_t)pending < count && count <= 16 &&
             read_cstring(values + (size_t)pending * CSTRING_SIZE, out, size);
    else if (flags & FLAG_FROM_FILE)
        ok = read_cstring(var + SETTING_FILE_VALUE, out, size);
    plugin_log(1, "framegen: Frame Generation setting: flags 0x%X, index %d (applied %d) of %u, value '%s'",
               (unsigned)flags, (int)pending, (int)applied, (unsigned)count, ok ? out : "?");
    return ok;
}

// Whether the setting's list offers this value (DLSS: an RTX 40 or 50; FSR3: every PC; XESS: an Intel Arc in
// practice). Before the list is built
// (at start-up) it can't tell, and the value from the file decides alone.
static int offers(const uint8_t *var, const char *name)
{
    if (!(*(const uint32_t *)(var + SETTING_FLAGS) & FLAG_LIST_BUILT)) return 1;
    const uint8_t *values = *(const uint8_t *const *)(var + SETTING_VALUES);
    uint32_t count = *(const uint32_t *)(var + SETTING_VALUES + 0xC);
    char value[32];
    for (uint32_t i = 0; i < count && count <= 16; i++)
        if (read_cstring(values + (size_t)i * CSTRING_SIZE, value, sizeof(value)) && strcmp(value, name) == 0)
            return 1;
    return 0;
}

// The values whose frame generation runs in 3D Mode with these hooks: DLSS, FSR3 and FSR4 if the FSR checks passed,
// and XESS if the XeSS checks passed.
static int is_fsr(const char *value) { return strcmp(value, "FSR3") == 0 || strcmp(value, "FSR4") == 0; }

static int runs_in_3d(const uint8_t *var, const char *value)
{
    if (strcmp(value, "DLSS") == 0) return offers(var, "DLSS");
    if (is_fsr(value)) return fg.fsr && offers(var, value);
    if (strcmp(value, "XESS") == 0) return fg.xess && offers(var, value);
    return 0;
}

// Whether 3D Mode may keep this Frame Generation setting: one that runs in 3D, or Off while one of those can be
// chosen (FSR3 is on every list that has FSR4). A value this doesn't know (a game update's new one) stays blocked in
// stereo, so the game's rule applies to it: Off, greyed out. A value that can't be read counts as Off.
static int keep_in_3d(const uint8_t *var, const char *value, int known)
{
    if (!known || strcmp(value, "Off") == 0)
        return runs_in_3d(var, "DLSS") || runs_in_3d(var, "FSR3") || runs_in_3d(var, "XESS");
    return runs_in_3d(var, value);
}

// ---------------------------------------------------------------- hooks

// The game is built with MSVC's whole-program optimiser, which lets a caller keep using a volatile register across a
// call when it knows the callee leaves it alone (2.5's FlagCompute read rcx again after calling IsDlssgEnabled). C code
// (ours, kernel32's) doesn't keep such promises, so every hook is entered through this thunk. It saves rcx, rdx,
// r8-r11 and xmm0-xmm5 around the C function and returns its rax; the arguments stay in their registers (no hooked
// function takes more than four). The unwind info covers the pushes and the stack allocation. Only the low 128 bits of
// the xmm registers are kept: the game's code around the hooks is SSE (no VEX), which doesn't keep the upper ones.
#define REGISTER_KEEPING_THUNK(thunk, impl)                                                                         \
    __asm__(".text\n.p2align 4\n.globl " #thunk "\n.def " #thunk "; .scl 2; .type 32; .endef\n"                  \
            ".seh_proc " #thunk "\n" #thunk ":\n"                                                                   \
            "push %rcx\n.seh_pushreg %rcx\npush %rdx\n.seh_pushreg %rdx\npush %r8\n.seh_pushreg %r8\n"             \
            "push %r9\n.seh_pushreg %r9\npush %r10\n.seh_pushreg %r10\npush %r11\n.seh_pushreg %r11\n"             \
            "sub $0x88, %rsp\n.seh_stackalloc 0x88\n.seh_endprologue\n" /* rsp is 16-aligned here */             \
            "movdqu %xmm0, 0x20(%rsp)\nmovdqu %xmm1, 0x30(%rsp)\nmovdqu %xmm2, 0x40(%rsp)\n"                      \
            "movdqu %xmm3, 0x50(%rsp)\nmovdqu %xmm4, 0x60(%rsp)\nmovdqu %xmm5, 0x70(%rsp)\n"                      \
            "call " #impl "\n"                                                                                      \
            "movdqu 0x20(%rsp), %xmm0\nmovdqu 0x30(%rsp), %xmm1\nmovdqu 0x40(%rsp), %xmm2\n"                      \
            "movdqu 0x50(%rsp), %xmm3\nmovdqu 0x60(%rsp), %xmm4\nmovdqu 0x70(%rsp), %xmm5\n"                      \
            "add $0x88, %rsp\npop %r11\npop %r10\npop %r9\npop %r8\npop %rdx\npop %rcx\nret\n.seh_endproc\n")

// The same for a hook that returns a float: xmm0 is its answer, so it isn't put back.
#define REGISTER_KEEPING_FLOAT_THUNK(thunk, impl)                                                                   \
    __asm__(".text\n.p2align 4\n.globl " #thunk "\n.def " #thunk "; .scl 2; .type 32; .endef\n"                  \
            ".seh_proc " #thunk "\n" #thunk ":\n"                                                                   \
            "push %rcx\n.seh_pushreg %rcx\npush %rdx\n.seh_pushreg %rdx\npush %r8\n.seh_pushreg %r8\n"             \
            "push %r9\n.seh_pushreg %r9\npush %r10\n.seh_pushreg %r10\npush %r11\n.seh_pushreg %r11\n"             \
            "sub $0x88, %rsp\n.seh_stackalloc 0x88\n.seh_endprologue\n" /* rsp is 16-aligned here */             \
            "movdqu %xmm1, 0x30(%rsp)\nmovdqu %xmm2, 0x40(%rsp)\n"                                                  \
            "movdqu %xmm3, 0x50(%rsp)\nmovdqu %xmm4, 0x60(%rsp)\nmovdqu %xmm5, 0x70(%rsp)\n"                      \
            "call " #impl "\n"                                                                                      \
            "movdqu 0x30(%rsp), %xmm1\nmovdqu 0x40(%rsp), %xmm2\n"                                                  \
            "movdqu 0x50(%rsp), %xmm3\nmovdqu 0x60(%rsp), %xmm4\nmovdqu 0x70(%rsp), %xmm5\n"                      \
            "add $0x88, %rsp\npop %r11\npop %r10\npop %r9\npop %r8\npop %rdx\npop %rcx\nret\n.seh_endproc\n")

// The same, but the C function also gets the caller's return address, as a fifth argument after the hooked function's
// four (which stay in their registers, rdx included, so the hook passes the caller's own rdx on to the original). The
// frame is 0x10 larger: the fifth argument sits at 0x20 above the shadow space, the xmm registers from 0x30, and at
// the call the return address is 0xC8 up: six pushes and 0x98.
#define REGISTER_KEEPING_CALLER_THUNK(thunk, impl)                                                                  \
    __asm__(".text\n.p2align 4\n.globl " #thunk "\n.def " #thunk "; .scl 2; .type 32; .endef\n"                  \
            ".seh_proc " #thunk "\n" #thunk ":\n"                                                                   \
            "push %rcx\n.seh_pushreg %rcx\npush %rdx\n.seh_pushreg %rdx\npush %r8\n.seh_pushreg %r8\n"             \
            "push %r9\n.seh_pushreg %r9\npush %r10\n.seh_pushreg %r10\npush %r11\n.seh_pushreg %r11\n"             \
            "sub $0x98, %rsp\n.seh_stackalloc 0x98\n.seh_endprologue\n" /* rsp is 16-aligned here */             \
            "movdqu %xmm0, 0x30(%rsp)\nmovdqu %xmm1, 0x40(%rsp)\nmovdqu %xmm2, 0x50(%rsp)\n"                      \
            "movdqu %xmm3, 0x60(%rsp)\nmovdqu %xmm4, 0x70(%rsp)\nmovdqu %xmm5, 0x80(%rsp)\n"                      \
            "mov 0xc8(%rsp), %rax\nmov %rax, 0x20(%rsp)\n"                                                         \
            "call " #impl "\n"                                                                                      \
            "movdqu 0x30(%rsp), %xmm0\nmovdqu 0x40(%rsp), %xmm1\nmovdqu 0x50(%rsp), %xmm2\n"                      \
            "movdqu 0x60(%rsp), %xmm3\nmovdqu 0x70(%rsp), %xmm4\nmovdqu 0x80(%rsp), %xmm5\n"                      \
            "add $0x98, %rsp\npop %r11\npop %r10\npop %r9\npop %r8\npop %rdx\npop %rcx\nret\n.seh_endproc\n")

#define HOOK __attribute__((used, noinline, noclone)) static // called by name from its thunk

// Clears Frame Generation's greyed flag. In the game's code only the 3D Mode handler greys it, so with a setting kept
// it's choosable again (also after an earlier run greyed it, e.g. under the 0.3.0 rule).
static void ungrey(uint32_t *flags)
{
    uint32_t before = *flags;
    *flags = before & ~FLAG_GREYED;
    plugin_log(before != *flags ? 1 : 2, "framegen: Frame Generation flags 0x%X -> 0x%X (not greyed)", (unsigned)before,
               (unsigned)*flags);
}

// Runs the game's handler with this thread marked as running it. *offAsked: it asked for Frame Generation Off;
// *kept: the flags of the Frame Generation setting that was kept (NULL if none). The marks are saved and put back, in
// case the game ever runs the handler from inside itself.
static void run_handler(uint8_t *event, int *offAsked, uint32_t **kept)
{
    int outerOffAsked = fg.offAsked;
    uint32_t *outerKept = fg.keptFlags;
    DWORD outerThread = fg.handlerThread;
    fg.offAsked = 0;
    fg.keptFlags = NULL;
    fg.handlerThread = GetCurrentThreadId();
    fg.o3dOrig(event);
    *offAsked = fg.offAsked;
    *kept = fg.keptFlags;
    fg.offAsked = outerOffAsked;
    fg.keptFlags = outerKept;
    fg.handlerThread = outerThread;
}

// The CName of a name: the engine's hash, 64-bit FNV-1a.
static uint64_t cname(const char *s)
{
    uint64_t h = 0xCBF29CE484222325ull;
    while (*s) h = (h ^ (uint8_t)*s++) * 0x100000001B3ull;
    return h;
}

// A bool setting's var, found the way the 3D Mode handler finds its two: find(group(root(), group), name).
static uint8_t *bool_var(uint64_t group, uint64_t name) { return (uint8_t *)fg.boolFind(fg.group(fg.root(), group), name); }

// The screen effects that ghost or blur in side by side, all in /graphics/basic. The game itself turns the first two
// off; they're set again (to the value it just set) so the list doesn't depend on which two those are.
static const char *const EFFECTS[] = { "ChromaticAberration", "FilmGrain", "DepthOfField", "LensFlares", "Vignette" };
#define EFFECT_COUNT 5

// The name of the setting with this CName, if it's one of ours.
static const char *effect_name(uint64_t name)
{
    for (int i = 0; i < EFFECT_COUNT; i++)
        if (cname(EFFECTS[i]) == name) return EFFECTS[i];
    return name == cname("MotionBlur") ? "MotionBlur" : NULL;
}

// Where a list setting's list has this value, -1 if it doesn't (or is empty). Logs the list's state when it doesn't
// find it. FLAG_LIST_BUILT isn't needed: only lists the game fills in at run time (Frame Generation's) have it; a fixed
// list (Motion Blur's: flags 0x8F) has its values from the start.
static int32_t list_index(const uint8_t *var, const char *name)
{
    uint32_t flags = *(const uint32_t *)(var + SETTING_FLAGS);
    const uint8_t *values = *(const uint8_t *const *)(var + SETTING_VALUES);
    uint32_t count = *(const uint32_t *)(var + SETTING_VALUES + 0xC);
    char value[32];
    int read = 0;
    for (uint32_t i = 0; i < count && count <= 16; i++)
        if (read_cstring(values + (size_t)i * CSTRING_SIZE, value, sizeof(value))) {
            read++;
            if (strcmp(value, name) == 0) return (int32_t)i;
        }
    // When no value could be read as text, the first one's bytes show what the list holds instead.
    char bytes[3 * 8 + 1] = "unreadable";
    if (count && !read && readable(values, 8))
        for (int i = 0; i < 8; i++) snprintf(bytes + 3 * i, 4, i < 7 ? "%02X " : "%02X", values[i]);
    plugin_log(1, "settings: no '%s' in the list (flags 0x%X, %u values, %d read as text%s%s)", name, (unsigned)flags,
               (unsigned)count, read, count && !read ? "; the first one's bytes: " : "", count && !read ? bytes : "");
    return -1;
}

// The HUD's own effects, which ghost in opposite directions in each eye: Accessibility > Interface "Remove HUD Visual
// Effects" (its blur and glow) and "Remove HUD Lens Distortion", bools in /accessibility/interface (true = removed).
static const char *const HUD_REMOVALS[] = { "PostProcessingReduction", "LensDistortionOverride" };
#define HUD_REMOVAL_COUNT 2

// Turns the HUD's effects off: both removals on, through the game's bool setter (as the menu would).
static void hud_effects_off(void)
{
    uint64_t group = cname("/accessibility/interface");
    for (int i = 0; i < HUD_REMOVAL_COUNT; i++) {
        uint8_t *var = bool_var(group, cname(HUD_REMOVALS[i]));
        if (!readable(var, SETTING_SIZE)) {
            plugin_log(1, "effects: couldn't find the %s setting, left as it is", HUD_REMOVALS[i]);
            continue;
        }
        fg.boolSet(var, 1, SET_FROM_MENU);
        plugin_log(1, "effects: %s on (the HUD's %s removed; can be turned back off)", HUD_REMOVALS[i],
                   i ? "lens distortion" : "visual effects");
    }
}

// Turns the effects off the way the game's handler turns its two off: the bools through its bool setter, Motion Blur
// (a list: Off, Low, High) to Off through its list setter. Called right after the handler, on its thread.
static void effects_off(void)
{
    uint64_t basic = *fg.effectsGroup;
    if (basic != cname("/graphics/basic"))
        plugin_log(1, "effects: the game's group for its two isn't /graphics/basic (0x%016llX), using it anyway",
                   (unsigned long long)basic);
    const char *a = effect_name(*fg.gameOff[0]), *b = effect_name(*fg.gameOff[1]);
    plugin_log(1, "effects: 3D Mode switched on in the menu: the game turned off %s and %s, turning off the rest",
               a ? a : "a setting this doesn't know", b ? b : "a setting this doesn't know");
    char done[160] = "";
    int count = 0;
    for (int i = 0; i < EFFECT_COUNT; i++) {
        uint8_t *var = bool_var(basic, cname(EFFECTS[i]));
        if (!readable(var, SETTING_SIZE)) {
            plugin_log(1, "effects: couldn't find the %s setting, left as it is", EFFECTS[i]);
            continue;
        }
        fg.boolSet(var, 0, SET_FROM_MENU);
        plugin_log(2, "effects: %s off", EFFECTS[i]);
        snprintf(done + strlen(done), sizeof(done) - strlen(done), "%s%s", count++ ? ", " : "", EFFECTS[i]);
    }
    uint8_t *blur = fg.var(fg.group(fg.root(), basic), cname("MotionBlur"));
    int32_t off = readable(blur, SETTING_SIZE) ? list_index(blur, "Off") : -1;
    if (off < 0)
        plugin_log(1, "effects: couldn't find the Motion Blur setting or its Off, left as it is");
    else {
        fg.listSet(blur, off, SET_FROM_MENU);
        plugin_log(2, "effects: MotionBlur off");
        snprintf(done + strlen(done), sizeof(done) - strlen(done), "%sMotionBlur", count++ ? ", " : "");
    }
    plugin_log(1, "effects: %d of 6 off (%s; each can be turned back on)", count, count ? done : "none");
    hud_effects_off();
}

// The ray tracing settings that make the weapon's light or shadows differ between the eyes (seen in game), all in
// /graphics/raytracing: the master switch, path tracing (on its own: it can be on with the master off), Sun Shadows
// and Local Shadows under the master, and RT Lighting (a list: Off, Medium, Ultra, Psycho), also under the master.
// Reflections isn't here: the weapon keeps its depth with it (tested in game: both eyes look right).
static const char *const RT_BOOLS[] = { "RayTracing", "RayTracedPathTracing", "RayTracedSunShadows",
                                        "RayTracedLocalShadows" };
#define RT_MASTER 0
#define RT_PATH 1
#define RT_BOOL_COUNT 4
#define RT_LIGHTING RT_BOOL_COUNT // fg.rtVars: RT Lighting's var after the bools
_Static_assert(sizeof(fg.rtVars) / sizeof(fg.rtVars[0]) == RT_BOOL_COUNT + 1, "fg.rtVars: RT_BOOLS and RT Lighting");

// Finds the ray tracing settings vars, once (they live as long as the game). Called from the 3D Mode handler hook on
// the handler's thread, right after the handler turned 3D Mode on, so before any eye camera exists: the weapon separation hook on
// the render threads only reads what this found. Asks only for names the 2.51 game has (its options.json): the game's lookups stop the
// game on a name they don't know. Does nothing if the lookups weren't found at load (their checks failed).
static void find_rt_vars(void)
{
    if (fg.rtSearched || !fg.boolFind || !fg.var) return;
    fg.rtSearched = 1; // only the handler's thread gets here
    uint64_t group = cname("/graphics/raytracing");
    uint8_t *vars[RT_BOOL_COUNT + 1];
    for (int i = 0; i < RT_BOOL_COUNT; i++)
        if (!readable(vars[i] = bool_var(group, cname(RT_BOOLS[i])), BOOL_SETTING_VALUE + 1)) {
            plugin_log(1, "gun: couldn't find the %s setting: the weapon stays flat", RT_BOOLS[i]);
            return;
        }
    vars[RT_LIGHTING] = fg.var(fg.group(fg.root(), group), cname("RayTracedLighting"));
    if (!readable(vars[RT_LIGHTING], SETTING_SIZE)) {
        plugin_log(1, "gun: couldn't find the RayTracedLighting setting: the weapon stays flat");
        return;
    }
    // Off by name (the list is fixed: Off, Medium, Ultra, Psycho).
    int32_t off = list_index(vars[RT_LIGHTING], "Off");
    if (off < 0) {
        plugin_log(1, "gun: RayTracedLighting has no Off: the weapon stays flat");
        return;
    }
    fg.rtLightingOff = off;
    for (int i = 0; i < RT_BOOL_COUNT; i++) fg.rtVars[i] = vars[i];
    MemoryBarrier();
    fg.rtVars[RT_LIGHTING] = vars[RT_LIGHTING]; // last: the weapon separation hook reads the others once it sees this
    plugin_log(2, "gun: found the ray tracing settings (RayTracedLighting's Off at %d)", (int)off);
}

static int rt_bool(int i) { return *(const volatile uint8_t *)(fg.rtVars[i] + BOOL_SETTING_VALUE) != 0; }

// Which ray tracing setting is on, NULL if none. *found is 0 if the settings weren't found.
static const char *ray_tracing_on(int *found)
{
    *found = fg.rtVars[RT_LIGHTING] != NULL;
    if (!*found) return NULL;
    if (rt_bool(RT_PATH)) return RT_BOOLS[RT_PATH];
    if (!rt_bool(RT_MASTER)) return NULL; // the rest only count under the master switch
    for (int i = RT_PATH + 1; i < RT_BOOL_COUNT; i++)
        if (rt_bool(i)) return RT_BOOLS[i];
    // RT Lighting's applied index.
    return *(const volatile int32_t *)(fg.rtVars[RT_LIGHTING] + SETTING_APPLIED) != fg.rtLightingOff
               ? "RayTracedLighting" : NULL;
}

HOOK void hook_o3d_changed(uint8_t *event)
{
    // event[1] is 1 when 3D Mode was switched in the menu, 0 at start-up and on a display change. Read before the
    // handler runs: it clears it on the way out.
    int ev1 = readable(event, 2) ? event[1] : -1;
    int ev0 = ev1 >= 0 ? event[0] : -1;
    int offAsked;
    uint32_t *flags;
    apply_output();
    run_handler(event, &offAsked, &flags);
    // Its branch for "3D Mode on and the 3D display available" starts with its only SetFrameGeneration call (checked at
    // load), and it has no other way out than that branch or the 3D-off one, so the call tells which way it set 3D
    // Mode. The menu squeeze follows it.
    plugin_log(1, "framegen: 3D Mode settings handler ran (event %d): 3D Mode %s (SBSDebug %s)", ev1,
               offAsked ? "on" : "off", !fg.framegen ? "not checked" : sbs_debug() ? "on" : "off");
    menus_note_3d_mode(offAsked);
    if (flags) ungrey(flags);
    // The game's own effects off ran under the same condition, in the branch that asked for Frame Generation Off.
    if (offAsked && ev1 == EVENT_MENU && ev0 == EVENT_NO_MENU && fg.boolFind && fg.framegen && sbs_debug())
        effects_off();
    // The weapon separation hook's ray tracing check: its settings, found here (on this thread) before any eye camera
    // exists.
    if (offAsked && fg.rtRule) find_rt_vars();
}

// Whether this SetFrameGeneration call is the 3D Mode handler's own "Off": (0, 1), on its thread, while it runs.
static int is_handlers_off(int32_t index, uint8_t mode)
{
    return index == 0 && mode == 1 && fg.handlerThread == GetCurrentThreadId();
}

// Whether to skip the handler's Off (and so its grey) and keep Frame Generation as it is; then fg.keptFlags says
// which flags to ungrey after the handler.
static int keep_frame_generation(void)
{
    if (!fg.framegen || !sbs_debug()) return 0; // the game's rule (a real 3D monitor)
    uint8_t *var = fg_var();
    if (!var) {
        plugin_log(1, "framegen: couldn't find the Frame Generation setting, so the game turns it off in 3D Mode");
        return 0;
    }
    char value[32];
    int known = fg_value(var, value, sizeof(value));
    if (!keep_in_3d(var, value, known)) {
        const char *why = "";
        if (!known || strcmp(value, "Off") == 0 || strcmp(value, "DLSS") == 0) {
            if (!offers(var, "DLSS"))
                why = fg.fsr ? (fg.xess ? " (the game offers neither DLSS frame generation, FSR3 nor XESS)"
                                               : " (the game offers neither DLSS frame generation nor FSR3, and the "
                                                 "XeSS checks at start-up failed)")
                                    : " (the game offers no DLSS frame generation: not an RTX 40 or 50, or another mod "
                                      "such as OptiScaler holds DLSS-G; and the FSR checks at start-up failed)";
        } else if (is_fsr(value) && !fg.fsr)
            why = " (the FSR checks at start-up failed, see above)";
        else if (strcmp(value, "XESS") == 0 && !fg.xess)
            why = " (the XeSS checks at start-up failed, see above)";
        plugin_log(1, "framegen: 3D Mode is on and Frame Generation is %s, which can't run in 3D, so the game turns it "
                      "off%s", known ? value : "?", why);
        return 0;
    }
    fg.keptFlags = (uint32_t *)(var + SETTING_FLAGS); // the grey comes later in the handler: undone after it
    plugin_log(1, "framegen: 3D Mode is on, Frame Generation kept and choosable (the game would turn it off)");
    return 1;
}

HOOK uint8_t hook_set_fg(int32_t index, uint8_t mode)
{
    if (is_handlers_off(index, mode)) {
        fg.offAsked = 1;
        if (keep_frame_generation()) return 1; // what SetFrameGeneration always returns
    }
    return fg.setFgOrig(index, mode);
}

// FlagCompute's stereo clears follow SBSDebug: open while it's on (each feature set from the game's own decision for the
// view), as the game has them while it's off. Called before every FlagCompute: changes bytes only when SBSDebug changed
// since the last change (in practice once, at start). One thread changes them; the others run FlagCompute meanwhile with
// each jump either way, both whole jumps of the game's own. That is safe as cross-modifying code: each change is one
// byte, the jnz's displacement, inside one instruction that doesn't cross a cache line or a 16-byte fetch block by
// itself being changed, so another core executes either the old or the new instruction, never a mix (and either is
// valid); FlushInstructionCache then makes the new one current. A byte that doesn't hold the value it should have
// before the change (another mod's patch, or a game update the checks missed) is left as it is and never touched again
// (logged once): its feature keeps whatever that byte does.
static const char *const CLEAR_NAMES[3] = { "DLSS-G", "FSR", "XeSS" };

static void flag_compute_rule(void)
{
    LONG open = sbs_debug();
    if (fg.clearsOpen == open || InterlockedCompareExchange(&fg.clearsBusy, 1, 0) != 0) return;
    DWORD err = GetLastError(); // the game's code around the hooks may use it
    uint8_t want = open ? CLEAR_JNZ_GAME : CLEAR_JNZ_OPEN, write = open ? CLEAR_JNZ_OPEN : CLEAR_JNZ_GAME;
    uint8_t *lo = NULL, *hi = NULL;
    for (int i = 0; i < 3; i++)
        if (fg.clearJumps[i]) {
            if (*fg.clearJumps[i] != want) {
                plugin_log(1, "framegen: FlagCompute's %s stereo clear holds %02X, not %02X: left as it is (another mod?)",
                           CLEAR_NAMES[i], (unsigned)*fg.clearJumps[i], (unsigned)want);
                fg.clearJumps[i] = NULL;
                continue;
            }
            if (!lo || fg.clearJumps[i] < lo) lo = fg.clearJumps[i];
            if (!hi || fg.clearJumps[i] > hi) hi = fg.clearJumps[i];
        }
    DWORD old;
    if (lo && VirtualProtect(lo, (SIZE_T)(hi - lo + 1), PAGE_EXECUTE_READWRITE, &old)) {
        for (int i = 0; i < 3; i++)
            if (fg.clearJumps[i]) *(volatile uint8_t *)fg.clearJumps[i] = write;
        VirtualProtect(lo, (SIZE_T)(hi - lo + 1), old, &old);
        FlushInstructionCache(GetCurrentProcess(), lo, (SIZE_T)(hi - lo + 1));
        plugin_log(1, open ? "framegen: SBSDebug is on: FlagCompute sets frame generation on stereo frames as on flat ones"
                           : "framegen: SBSDebug is off: FlagCompute keeps frame generation off on stereo frames, the "
                             "game's rule");
    } else if (lo) {
        plugin_log(1, "framegen: couldn't change FlagCompute's stereo rule (error %lu)", (unsigned long)GetLastError());
    }
    InterlockedExchange(&fg.clearsOpen, open); // also when it failed: not tried again every frame
    fg.clearsBusy = 0;
    SetLastError(err);
}

// Counts a frame with frame generation on in 3D; logs the first one and then a count once a minute.
static void count_restored(RestoreCount *c, const char *name)
{
    LONG64 n = InterlockedIncrement64(&c->restored);
    DWORD now = GetTickCount();
    if (n == 1) {
        plugin_log(1, "framegen: %s frame generation running on a 3D frame (first one)", name);
        c->lastSummary = now;
    } else if (now - c->lastSummary >= 60000) { // from several threads: a count can be off by a few, harmless
        plugin_log(1, "framegen: %lld frames with %s frame generation in 3D (%lld in the last minute)", (long long)n,
                   name, (long long)(n - c->lastRestored));
        c->lastSummary = now;
        c->lastRestored = n;
    }
}

static void loading_flags(uint64_t *bits);

// Returns what the original returns (the flags): its caller reads the bits through it.
HOOK uint64_t *hook_flag_compute(uint8_t *renderer, uint64_t *flags, void *frame, void *settings)
{
    flag_compute_rule();
    uint64_t *ret = fg.flagOrig(renderer, flags, frame, settings);
    uint64_t *bits = ret ? ret : flags;
    if ((bits[1] & FEATURE_BIT(FEATURE_STEREO)) && fg.clearsOpen) {
        if (fg.clearJumps[0] && (bits[1] & FEATURE_BIT(FEATURE_DLSSG))) count_restored(&fg.dlssgCount, "DLSS");
        if (fg.clearJumps[1] && (bits[1] & FEATURE_BIT(FEATURE_FSR_FG))) count_restored(&fg.fsrCount, "FSR");
        if (fg.clearJumps[2] && (bits[1] & FEATURE_BIT(FEATURE_XESS_FG))) count_restored(&fg.xessCount, "XeSS");
    }
    loading_flags(bits); // last: frame generation goes on as in any flat frame
    return ret;
}

// The weapon's eye gap as the view producer reads it each frame. While ray tracing would light the two eyes' weapon
// differently (ray_tracing_on's settings on, or not found yet; in side by side) it answers 0, as if Weapon Depth were 0:
// the plane rebuild then puts both eye cameras at the centre, and the weapon sits flat at screen depth. The setting
// itself keeps its value, so once those are off the weapon gets its depth from it again. Without the settings lookups
// (rtRule 0) the rule is off and only Fixed 3D's share applies.
static int stereo_active(void);
static float stereo_weapon_sep(int flat);

HOOK float hook_weapon_sep(void *renderer)
{
    int found = 0;
    const char *on = NULL;
    LONG zero = 0;
    if (fg.rtRule && sbs_debug()) {
        on = ray_tracing_on(&found);
        zero = !found || on; // settings not found: kept flat
    }
    if (fg.sepZeroed != zero && InterlockedExchange(&fg.sepZeroed, zero) != zero) {
        if (!zero)
            plugin_log(1, "gun: no path tracing, RT Lighting or RT shadows: the weapon's eye gap follows Weapon Depth "
                          "again");
        else if (!found)
            plugin_log(1, "gun: the ray tracing settings weren't found: the weapon's eye gap is 0 (as Weapon Depth 0)");
        else
            plugin_log(1, "gun: ray tracing is on (%s): the weapon's eye gap is 0 (as Weapon Depth 0; its ray-traced "
                          "light and shadows would differ between the eyes)",
                       on);
    }
    float sep = zero ? 0.0f : fg.sepOrig(renderer);
    return stereo.sepOrig && stereo_active() ? stereo_weapon_sep(zero) : sep;
}

// ---------------------------------------------------------------- full side by side

// Whether a window this wide and high gets full SBS now: the output allows it, SBSDebug is on, and the window is at
// least output.fullSbsAspect and at most FULL_SBS_MAX_ASPECT times as wide as it is high.
static int full_sbs_window(float width, float height)
{
    if (output.fullSbsAspect <= 0.0f || !fg.sbsVar || !sbs_debug() || !(height > 0.0f)) return 0;
    float aspect = width / height;
    return aspect >= output.fullSbsAspect && aspect <= FULL_SBS_MAX_ASPECT;
}

// Logs a centre camera's field of view and aspect (with eyes: the frame's main ones) as the game set them, when they
// change, at most once a second: what the game gives a window this wide, which full SBS builds every eye from.
static void log_centre_camera(const uint8_t *camera)
{
    float fov = *(const float *)(camera + CAMERA_FOV), aspect = *(const float *)(camera + CAMERA_ASPECT);
    LONG key = (LONG)(fov * 100.0f + 0.5f) * 1000 + (LONG)(aspect * 100.0f + 0.5f);
    DWORD now = GetTickCount();
    if (key == full.centreKey || now - full.centreTick < 1000) return;
    full.centreKey = key; // from several threads: at worst a line too many, harmless
    full.centreTick = now;
    float t = tanf(fov * 0.00872664626f);
    plugin_log(2, "fullsbs: centre camera: field of view %.2f (vertical, tan %.4f), aspect %.4f, horizontal tan %.4f",
               fov, t, aspect, t * aspect);
}

// Whether a camera's aspect is still the window's (not halved yet): the window's aspect is learnt from the size the
// main view renders at, which its cameras carry (the upscaler's input size: the window's shape, within rounding; logged
// when it first changes by more than 1%, so dynamic resolution doesn't fill the log); before any camera has it, an
// aspect wide enough for full SBS counts as the window's.
static int window_aspect(const uint8_t *camera, float aspect)
{
    const int32_t *size = (const int32_t *)(camera + CAMERA_VIEW_SIZE);
    if (size[0] > 1 && size[1] > 1) {
        float w = (float)size[0] / (float)size[1], known = full.window;
        if (fabsf(w - known) > 0.01f * w) {
            full.window = w;
            plugin_log(1, "fullsbs: the 3D view renders at %dx%d (aspect %.4f): the window's shape", (int)size[0],
                       (int)size[1], w);
        }
    }
    float w = full.window;
    return w > 0.0f ? fabsf(aspect - w) <= 0.01f * w : 1;
}

// Whether a centre camera of a full SBS window keeps the window's aspect now: the game's last frame was flat (a menu,
// the map, a loading screen, photo mode: the menu squeeze's menus_flat_frame), drawn once over the whole window by the
// centre. Halved there, each of the map's icons sat twice as far from the middle sideways as the place it marks, so
// they slid off their places as the map was dragged (a Nexus user's report, 2026-12-01; their own build kept the
// window's aspect in menus, 2026-12-25), and photo mode's picture was stretched to twice its width (tested in game,
// 2.51, 2026-12-25). Logs each change, with how many centre
// builds the flat frames kept the window's aspect for, and the game frame, so the log shows when a menu's first and
// the world's first frames were built.
static int centre_keeps_window(void)
{
    int flat = menus_flat_frame() != 0;
    if (flat) InterlockedIncrement(&full.flatKept);
    if (InterlockedExchange(&full.flatCentre, flat) != flat) {
        if (flat)
            plugin_log(1, "fullsbs: a flat frame (a menu, the map, a loading screen, photo mode): the centre camera "
                          "keeps the window's aspect (game frame %lld)",
                       menus_game_frame());
        else
            plugin_log(1, "fullsbs: frames in 3D again: the centre camera is built for one eye again (game frame %lld, "
                          "%ld centre builds kept the window's aspect)",
                       menus_game_frame(), (long)InterlockedExchange(&full.flatKept, 0));
    }
    return flat;
}

// Builds a camera of the 3D frame in a full SBS window for one eye's picture: the centre camera with eyes, or one of
// its eye cameras, with half the window's aspect (the field of view is vertical, so the vertical view stays the
// window's). The centre gets it too because the game's shared screen effects and the world markers work from the
// centre's projection over each eye's half, as they do in half SBS. The aspect stays halved: the game copies built
// cameras within the frame and builds or reads them again (a copy of a halved camera is left as it is, since its
// aspect isn't the window's any more). In a flat frame the centre keeps the window's aspect (centre_keeps_window);
// eye cameras are still halved, as only a frame in 3D draws through them: the flat frame is the game's last one, so
// the first frame or two back in 3D get eyes of the right shape, and only their centre is the window's. Logs the first
// centre and eye build it changed and the first it left alone.
HOOK int64_t hook_camera_build(uint8_t *camera)
{
    int kind = -1; // 0 centre, 1 eye
    if (camera && (camera[CAMERA_FLAGS] & CAMERA_HAS_EYES)) kind = 0;
    else if (camera && (camera[CAMERA_FLAGS] & CAMERA_IS_EYE) &&
             (camera[CAMERA_EYE_KIND] == 1 || camera[CAMERA_EYE_KIND] == 2))
        kind = 1;
    if (kind >= 0) {
        float *aspect = (float *)(camera + CAMERA_ASPECT), a = *aspect;
        int fresh = window_aspect(camera, a);
        if (fresh && kind == 0) log_centre_camera(camera);
        if (fresh && full_sbs_window(a, 1.0f) && kind == 0 && centre_keeps_window()) {
            // a flat frame: drawn over the whole window
        } else if (fresh && full_sbs_window(a, 1.0f)) {
            *aspect = 0.5f * a;
            if (!full.builtLogged[kind] && !InterlockedExchange(&full.builtLogged[kind], 1))
                plugin_log(1, "fullsbs: first %s camera built for one eye of the window (aspect %.4f -> %.4f, field of "
                              "view %.2f kept)",
                           kind ? (camera[CAMERA_EYE_KIND] == 1 ? "left eye" : "right eye") : "centre", a, 0.5f * a,
                           *(const float *)(camera + CAMERA_FOV));
        } else if (fresh && !full.leftLogged && !InterlockedExchange(&full.leftLogged, 1)) {
            plugin_log(1, "fullsbs: %s camera kept the window's aspect %.4f: half SBS", kind ? "an eye" : "a centre", a);
        }
    }
    return full.buildOrig(camera);
}

// ---------------------------------------------------------------- loading screens in a wide window

// What class the layer behind vtable is: LAYER_LOADING (inkLoadingLayer), LAYER_PER_EYE (inkHUDLayer or
// inkGameNotificationsLayer, the two a 3D frame draws once per eye), LAYER_PHOTO (inkPhotoModeLayer), LAYER_OTHER
// (another of ink's layers), or LAYER_UNKNOWN (its class doesn't read as one of ink's: inkLayer isn't among its parents).
static int layer_class(const void *vtable, const uint8_t *layer)
{
    void *const *slots = (void *const *)vtable;
    if (!in_exe((uintptr_t)vtable, sizeof(void *)) || !in_exe((uintptr_t)slots[0], 1)) return LAYER_UNKNOWN;
    const uint8_t *cls = ((NativeTypeFn)slots[0])(layer);
    int kind = LAYER_OTHER;
    for (int depth = 0; depth < CLASS_DEPTH && cls && readable(cls, CLASS_NAME + sizeof(uint64_t)); depth++) {
        uint64_t name = *(const uint64_t *)(cls + CLASS_NAME);
        if (depth == 0 && name == cname("inkLoadingLayer")) kind = LAYER_LOADING;
        if (depth == 0 && name == cname("inkPhotoModeLayer")) kind = LAYER_PHOTO;
        if (depth == 0 && (name == cname("inkHUDLayer") || name == cname("inkGameNotificationsLayer")))
            kind = LAYER_PER_EYE;
        if (name == cname("inkLayer")) return kind;
        cls = *(const uint8_t *const *)(cls + CLASS_PARENT);
    }
    return LAYER_UNKNOWN;
}

// The layer's class (LAYER_*), looked up once per vtable.
static int layer_kind(const uint8_t *layer)
{
    const void *vtable = *(const void *const *)layer;
    int kind = 0;
    AcquireSRWLockShared(&loading.lock);
    for (int i = 0; i < loading.count && !kind; i++)
        if (loading.vtables[i] == vtable) kind = loading.kinds[i];
    ReleaseSRWLockShared(&loading.lock);
    if (kind) return kind;
    kind = layer_class(vtable, layer);
    AcquireSRWLockExclusive(&loading.lock);
    int known = 0;
    for (int i = 0; i < loading.count; i++) known |= loading.vtables[i] == vtable;
    if (!known && loading.count < LOADING_CLASSES) {
        loading.vtables[loading.count] = vtable;
        loading.kinds[loading.count++] = (uint8_t)kind;
    }
    ReleaseSRWLockExclusive(&loading.lock);
    if (known) return kind;
    if (kind == LAYER_LOADING) plugin_log(1, "loading: found the loading layer (vtable %p)", vtable);
    else if (kind == LAYER_PER_EYE) plugin_log(1, "hud: found a layer drawn once per eye (vtable %p)", vtable);
    else if (kind == LAYER_PHOTO) plugin_log(1, "photo mode: found photo mode's layer (vtable %p)", vtable);
    else if (kind == LAYER_UNKNOWN && !InterlockedExchange(&loading.classesLogged, 1))
        plugin_log(1, "loading: a layer's class doesn't read as one of ink's (vtable %p, game update?): loading screens "
                      "stay as the game draws them",
                   vtable);
    return kind;
}

// Whether a layer last ticked active at upFrame (menus_game_frame() + 1 then, 0 if not active) was in the last
// LOADING_TICK_FRAMES game frames.
static int layer_up(LONG64 upFrame) { return upFrame && menus_game_frame() + 1 - upFrame <= LOADING_TICK_FRAMES; }

// Whether the loading layer was ticked active in the last LOADING_TICK_FRAMES game frames.
static int loading_up(void) { return layer_up(loading.upFrame); }

static int64_t hud_tick(uint8_t *layer, const LayerTick *tick, void *jobs);
static void settings_tick(void);

// Notes whether the loading layer or photo mode's layer is up, each time ink ticks it. ink stops ticking photo mode's
// layer when photo mode closes, so it is gone once LOADING_TICK_FRAMES game frames pass without a tick: logged from the
// next tick of another layer (framegen_photo_mode goes by the frames, not by this). A layer drawn per eye goes to
// hud_tick. Also checks the settings files once a second (settings_tick), so Output switches in menus too and without
// the Fixed 3D hooks.
HOOK int64_t hook_layer_tick(uint8_t *layer, const LayerTick *tick, void *jobs)
{
    settings_tick();
    int kind = layer ? layer_kind(layer) : 0;
    if (kind != LAYER_PHOTO && loading.photoUp && !layer_up(loading.photoFrame) &&
        InterlockedExchange(&loading.photoUp, 0))
        plugin_log(1, "photo mode: its layer is gone (not ticked for %d game frames, game frame %lld)",
                   LOADING_TICK_FRAMES, (long long)menus_game_frame());
    if (kind == LAYER_LOADING) {
        LONG active = layer[LAYER_ACTIVE] != 0;
        InterlockedExchange64(&loading.upFrame, active ? menus_game_frame() + 1 : 0);
        if (InterlockedExchange(&loading.up, active) != active)
            plugin_log(1, "loading: the loading screen is %s (game frame %lld)", active ? "up" : "gone",
                       (long long)menus_game_frame());
    } else if (kind == LAYER_PHOTO) {
        LONG active = layer[LAYER_ACTIVE] != 0;
        InterlockedExchange64(&loading.photoFrame, active ? menus_game_frame() + 1 : 0);
        if (InterlockedExchange(&loading.photoUp, active) != active)
            plugin_log(1, "photo mode: its layer is %s (game frame %lld)", active ? "up" : "gone",
                       (long long)menus_game_frame());
    } else if (kind == LAYER_PER_EYE && hud.on && tick) {
        return hud_tick(layer, tick, jobs);
    }
    return loading.tickOrig(layer, tick, jobs);
}

int framegen_loading_flat(void)
{
    if (!loading.tickOrig || !fg.sbsVar || !sbs_debug() || !loading_up()) return 0;
    unsigned w, h;
    return menus_window_size(&w, &h) && (float)w > WIDE_WINDOW_ASPECT * (float)h;
}

int framegen_photo_mode(void) { return loading.tickOrig && layer_up(loading.photoFrame); }

// In FlagCompute's result: clears the stereo features while framegen_loading_flat says so. Logs each change.
static void loading_flags(uint64_t *bits)
{
    const uint64_t stereo = FEATURE_BIT(FEATURE_STEREO) | FEATURE_BIT(FEATURE_STEREO_TOO);
    LONG flat = framegen_loading_flat();
    if (flat && (bits[1] & stereo)) {
        bits[1] &= ~stereo;
        InterlockedIncrement64(&loading.flatFrames);
    }
    if (InterlockedExchange(&loading.flat, flat) != flat) {
        unsigned w = 0, h = 0;
        menus_window_size(&w, &h);
        if (flat)
            plugin_log(1, "loading: loading screen in a %ux%u window: drawn flat, so each eye shows it whole (the game's "
                          "3D puts its black bars across the window)",
                       w, h);
        else
            plugin_log(1, "loading: drawn as the game has it again (%lld view frames made flat)",
                       (long long)loading.flatFrames);
    }
}

// ---------------------------------------------------------------- the HUD in a full SBS window

// Whether 3D Mode is on, from the game's own setting (/video/display Odyssey3D_StereoEnabled, which its 3D Mode handler
// keeps), found the first time it's asked through the effects checks' lookup. 0 if it can't be found (logged once): the
// HUD then keeps the window's layout, so 2D in a wide window is never laid out one eye wide.
static int three_d_mode_on(void)
{
    uint8_t *var = hud.stereoVar;
    if (!var && !hud.stereoSearched && !InterlockedExchange(&hud.stereoSearched, 1)) {
        var = fg.boolFind ? bool_var(cname("/video/display"), cname("Odyssey3D_StereoEnabled")) : NULL;
        if (readable(var, BOOL_SETTING_VALUE + 1)) hud.stereoVar = var;
        else {
            var = NULL;
            plugin_log(1, "hud: couldn't find the 3D Mode setting: the HUD stays laid out over the whole window");
        }
    }
    return var && *(const volatile uint8_t *)(var + BOOL_SETTING_VALUE) != 0;
}

// Whether a window this size draws the per-eye layers once per eye in 3D frames: full SBS, with 3D Mode on.
static int hud_eyes(float width, float height) { return full_sbs_window(width, height) && three_d_mode_on(); }

// Whether the per-eye layers of a window this size are laid out one eye wide now: hud_eyes, and the game's last frame
// was drawn in 3D. A flat frame (a menu, the map, a loading screen) draws them once over the whole window, which the
// menu squeeze then shows the middle of in each eye: laid out one eye wide there, the game's popups (a quantity picker
// in crafting or at a vendor, which the notifications layer holds) sat in the window's left half, half outside what
// each eye sees (a Nexus user's report, 2026-12-01). Flat frames are the menu squeeze's (menus_flat_frame): with
// [Menus] Squeeze not auto nothing tells them apart, and the layers stay one eye wide as before.
static int hud_one_eye(float width, float height) { return hud_eyes(width, height) && !menus_flat_frame(); }

// Whether full SBS with 3D Mode on (hud_eyes) held when this per-eye layer was last laid out: 1 or 0, -1 if it wasn't
// seen yet (or there's no room to keep it). Keeps eyes for the next time. For the log only.
static int eyes_were(const uint8_t *layer, int eyes)
{
    int at = -1;
    for (int i = 0; i < 4 && at < 0; i++)
        if (hud.laid[i].layer == layer) at = i;
    int was = at >= 0 ? (int)hud.laid[at].eyes : -1;
    for (int i = 0; i < 4 && at < 0; i++)
        if (!hud.laid[i].layer && !InterlockedCompareExchangePointer((void *volatile *)&hud.laid[i].layer,
                                                                      (void *)layer, NULL))
            at = i;
    if (at >= 0) InterlockedExchange(&hud.laid[at].eyes, eyes);
    return was;
}

// The width a layer is laid out at: one eye's for a per-eye layer when hud_one_eye says so, else the window's. Logged
// each time a per-eye layer is sized (when the window, its target, the output or 3D Mode changes, or a menu opens or
// closes, not every frame), but not for a layer whose layout didn't take, which relayout retries once a second.
static int32_t layer_width(uint8_t *layer, int32_t width, int32_t height, const char *how)
{
    if (!hud.on || !layer || layer_kind(layer) != LAYER_PER_EYE) return width;
    int wide = full_sbs_window((float)width, (float)height), eyes = wide && three_d_mode_on();
    int on = eyes && !menus_flat_frame();
    InterlockedExchange(&hud.oneEye, on);
    eyes_were(layer, eyes);
    for (int i = 0; i < 4; i++)
        if (hud.stuck[i].layer == layer) return on ? width / 2 : width; // retried quietly (relayout)
    if (!on) {
        plugin_log(1, "hud: per-eye layer %p %s %dx%d (the window's: %s)", (void *)layer, how, (int)width, (int)height,
                   !wide ? "not full SBS" : !eyes ? "3D Mode is off" : "a flat frame, such as a menu");
        return width;
    }
    plugin_log(1, "hud: per-eye layer %p %s %dx%d, one eye of the %dx%d window", (void *)layer, how, (int)(width / 2),
               (int)height, (int)width, (int)height);
    return width / 2;
}

HOOK int64_t hook_layer_resize(uint8_t *layer, int32_t width, int32_t height)
{
    return hud.resizeOrig(layer, layer_width(layer, width, height, "laid out at"), height);
}

HOOK int64_t hook_layer_target(uint8_t *layer, int32_t width, int32_t height, void *target)
{
    return hud.targetOrig(layer, layer_width(layer, width, height, "drawn into its target at"), height, target);
}

// Lays a per-eye layer out again for this window, when its width is the other of the window's and one eye's: through
// the originals of its own resize and target (only while its slots hold the hooked functions), with the width decided
// here once, so a menu opening or closing between the two calls can't leave them at different widths. A layout that
// doesn't take isn't tried again for a while. Logged at level 1, or 2 when only the flat or 3D frame changed (a menu
// opening or closing: full SBS with 3D Mode on held at the layer's last layout too), which is twice per menu; an
// Output switch into full SBS or 3D Mode turned on is level 1.
static void relayout(uint8_t *layer, float width, float height)
{
    const volatile float *own = (const volatile float *)(layer + LAYER_SIZE);
    int eyes = hud_eyes(width, height), one = hud_one_eye(width, height);
    int have = (int)own[0], wanted = one ? (int)width / 2 : (int)width;
    int slot = -1, empty = -1;
    for (int i = 0; i < 4; i++) {
        if (hud.stuck[i].layer == layer) slot = i;
        else if (!hud.stuck[i].layer && empty < 0) empty = i;
    }
    if (have == wanted) {
        if (slot >= 0) hud.stuck[slot].layer = NULL; // laid out right by the game itself: no longer stuck
        return;
    }
    if (!(own[1] == height) || (have != (int)width && have != (int)width / 2)) return;
    DWORD now = GetTickCount();
    if (slot >= 0 && now - hud.stuck[slot].tick < HUD_RELAYOUT_MS) return;
    void *const *slots = *(void *const *const *)layer;
    if (slots[LAYER_SLOT_RESIZE] != hud.resizeFn) {
        if (!InterlockedExchange(&hud.slotsLogged, 1))
            plugin_log(1, "hud: a per-eye layer's class (vtable %p) has another resize: it isn't laid out again here",
                       (const void *)slots);
        return;
    }
    void *target = slots[LAYER_SLOT_TARGET] == hud.targetFn ? *(void *const *)(layer + LAYER_TARGET) : NULL;
    int was = eyes_were(layer, eyes);
    if (slot < 0)
        plugin_log(eyes && was == 1 ? 2 : 1, "hud: per-eye layer %p is %d wide, should be %d (%s): laying it out again%s",
                   (void *)layer, have, wanted,
                   one ? "one eye" : eyes ? "the window's: a flat frame, such as a menu" : "the window's",
                   target ? " (and its target)" : "");
    InterlockedExchange(&hud.oneEye, one);
    hud.resizeOrig(layer, (int32_t)wanted, (int32_t)height);
    if (target) hud.targetOrig(layer, (int32_t)wanted, (int32_t)height, target);
    if ((int)own[0] == wanted) {
        if (slot >= 0) hud.stuck[slot].layer = NULL;
        return;
    }
    if (slot < 0 && empty >= 0) {
        slot = empty;
        hud.stuck[slot].layer = layer;
        plugin_log(1, "hud: it stayed %d wide: tried again once a second, without logging", (int)own[0]);
    }
    if (slot >= 0) hud.stuck[slot].tick = now;
}

// A per-eye layer's tick: laid out again if the window, the output or 3D Mode changed (relayout), then, laid out one eye
// wide, ticked with its own size instead of the window's (where its controllers place things, world markers too).
static int64_t hud_tick(uint8_t *layer, const LayerTick *tick, void *jobs)
{
    float w = tick->size[0], h = tick->size[1];
    if (w > 0.0f && h > 0.0f) relayout(layer, w, h);
    const volatile float *own = (const volatile float *)(layer + LAYER_SIZE);
    float ow = own[0], oh = own[1];
    int oneEye = ow > 0.0f && oh == h && fabsf(w - 2.0f * ow) <= 2.0f;
    InterlockedExchange(&hud.oneEye, oneEye); // the canvas widening follows the layer's real layout
    if (oneEye) {
        LayerTick one = *tick;
        one.size[0] = ow;
        return loading.tickOrig(layer, &one, jobs);
    }
    return loading.tickOrig(layer, tick, jobs);
}

// Whether m is a flat canvas matrix, as ink's canvas camera has it: x' = 2x / w - 1, y' = 1 - 2y / h (or y flipped), no
// rotation and no perspective; of the z row only m[8] and m[9] are looked at (0). Its canvas size goes to *w and *h. The size is the matrix's
// own, not the builder's canvas field (the size of the target it draws into, which can be an eye's).
static int canvas_matrix(const float *m, float *w, float *h)
{
    static const int zero[] = { 1, 2, 4, 6, 8, 9, 12, 13, 14 };
    for (size_t i = 0; i < sizeof(zero) / sizeof(zero[0]); i++)
        if (!(fabsf(m[zero[i]]) <= 1e-7f)) return 0;
    if (!(m[0] > 0.0f) || !(fabsf(m[5]) > 0.0f) || !(fabsf(m[3] + 1.0f) <= 1e-6f) || !(fabsf(m[15] - 1.0f) <= 1e-6f))
        return 0;
    if (!(fabsf(m[7] + (m[5] < 0.0f ? -1.0f : 1.0f)) <= 1e-6f)) return 0; // y' = 1 - 2y / h, or -1 + 2y / h
    *w = 2.0f / m[0];
    *h = 2.0f / fabsf(m[5]);
    return 1;
}

// Maps the left half of the canvas to the whole view in every copy of the block's first matrix, the canvas matrix
// (x' = 4x / w - 1): the per-eye layers fill only that half, one eye wide. Returns the copies changed.
static int widen_canvas(float *block, size_t floats)
{
    float first[16];
    memcpy(first, block, sizeof(first));
    int copies = 0;
    for (size_t m = 0; m + 16 <= floats; m += 16) {
        int same = 1;
        for (int i = 0; i < 16 && same; i++) same = fabsf(block[m + i] - first[i]) <= 1e-7f;
        if (!same) continue;
        block[m] *= 2.0f;
        block[m + 3] = 2.0f * block[m + 3] + 1.0f;
        copies++;
    }
    return copies;
}

// A builder's block left alone while the per-eye layers are laid out one eye wide (canvas: the canvas constants
// builder's), so a run with a HUD that stays squashed says why. The first of each kind is logged per builder with what
// was seen, except a block that isn't a flat canvas (most of the camera builder's: the world views) and an eye-0 block
// (the canvas builder's flat passes have eye 0 by design), logged only for the canvas builder, a full SBS canvas and
// while none was widened. Only the canvas builder's are counted: if none was widened after MAP_SUMMARY_AFTER of them,
// the counts. ok: the canvas is a full SBS window with 3D Mode on.
static void map_rejected(int why, int canvas, const float *p, int32_t eye, float w, float h, int ok)
{
    const char *who = canvas ? "canvas" : "camera";
    int log = why != MAP_NOT_CANVAS && (why != MAP_EYE || (canvas && ok && !hud.widened));
    if (log && !hud.rejectLogged[canvas][why] && !InterlockedExchange(&hud.rejectLogged[canvas][why], 1)) {
        if (why == MAP_EYE)
            plugin_log(1, "hud: a canvas camera block from the %s constants builder (canvas %.0fx%.0f, the builder's "
                          "field %.0fx%.0f) has eye %ld, not 1 or 2, and none was widened yet: not widened",
                       who, w, h, p[INK_CAMERA_CANVAS], p[INK_CAMERA_CANVAS + 1], (long)eye);
        else if (why == MAP_WINDOW)
            plugin_log(1, "hud: an eye's canvas camera block from the %s constants builder (%s eye) has a %.0fx%.0f "
                          "canvas (the builder's field %.0fx%.0f), not a full SBS window with 3D Mode on: not widened",
                       who, eye == 1 ? "left" : "right", w, h, p[INK_CAMERA_CANVAS], p[INK_CAMERA_CANVAS + 1]);
        else
            plugin_log(1, "hud: the %s constants builder mapped no block of its own here: not widened", who);
    }
    if (!canvas) return;
    if (why == MAP_NOT_CANVAS && p) {
        memcpy(hud.lastRow, p, sizeof(hud.lastRow));
        hud.lastEye = eye;
    }
    InterlockedIncrement64(&hud.rejected[why]);
    LONG64 total = hud.rejected[0] + hud.rejected[1] + hud.rejected[2] + hud.rejected[3];
    if (!hud.widened && total >= MAP_SUMMARY_AFTER && !hud.summaryLogged && !InterlockedExchange(&hud.summaryLogged, 1))
        plugin_log(1, "hud: %lld of the canvas constants builder's blocks seen while the HUD is one eye wide, none "
                      "widened: %lld not a canvas camera (the last's first row %.6g %.6g %.6g %.6g, eye %ld), %lld with "
                      "another eye, %lld not a full SBS canvas, %lld without a block",
                   (long long)total, (long long)hud.rejected[MAP_NOT_CANVAS], hud.lastRow[0], hud.lastRow[1],
                   hud.lastRow[2], hud.lastRow[3], (long)hud.lastEye, (long long)hud.rejected[MAP_EYE],
                   (long long)hud.rejected[MAP_WINDOW], (long long)hud.rejected[MAP_NO_BLOCK]);
}

// The constant buffer map: when the camera or the canvas constants builder maps its buffer (the call's return address
// says which), its block, on its stack (CONSTS_ or CANVAS_BLOCK_FROM_BUFFER below the buffer handle) and copied in
// right after the map, is changed first if it's an eye's ink canvas camera in a full SBS window while the per-eye
// layers are laid out one eye wide (widen_canvas, in place: the builder doesn't read the block again). Every other map
// goes on as it is, with all four arguments as the caller passed them. ret is the caller's return address, a fifth
// argument from bd3d_thunk_cb_map. If another plugin hooks the map after this one, its detour is the caller this sees,
// so the filter never matches and the HUD's canvas isn't widened (the HUD stays squashed in full SBS; nothing else
// changes).
// It follows the layout (hud.oneEye, set from the layer's own size each tick), not the last frame: when a menu
// closes, the first 3D frames are drawn before the layers are laid out one eye wide again (widened, the left half of a
// window-wide layout would fill each eye), and when one opens, the render thread can still be drawing a 3D frame laid
// out one eye wide.
HOOK void *hook_cb_map(void *buffer, uintptr_t rdx, uint32_t offset, uint32_t size, uintptr_t ret)
{
    size_t from = ret == hud.mapReturn ? CONSTS_BLOCK_FROM_BUFFER : ret == hud.canvasReturn ? CANVAS_BLOCK_FROM_BUFFER : 0;
    if (from && hud.oneEye) {
        int canvas = from == CANVAS_BLOCK_FROM_BUFFER;
        if (size != INK_CAMERA_BYTES || offset != 0 || !buffer) {
            map_rejected(MAP_NO_BLOCK, canvas, NULL, 0, 0.0f, 0.0f, 0);
        } else {
            float *p = (float *)((uint8_t *)buffer - from);
            int32_t eye = *(const int32_t *)((const uint8_t *)p + INK_CAMERA_EYE);
            float w = 0.0f, h = 0.0f;
            int flat = canvas_matrix(p, &w, &h);
            int ok = flat && w >= 640.0f && h >= 360.0f && hud_eyes(w, h);
            if (!flat)
                map_rejected(MAP_NOT_CANVAS, canvas, p, eye, 0.0f, 0.0f, 0);
            else if (eye != 1 && eye != 2)
                map_rejected(MAP_EYE, canvas, p, eye, w, h, ok);
            else if (!ok)
                map_rejected(MAP_WINDOW, canvas, p, eye, w, h, 0);
            else {
                int copies = widen_canvas(p, INK_CAMERA_BYTES / sizeof(float));
                LONG64 n = InterlockedIncrement64(&hud.widened);
                if (!hud.widenedLogged && !InterlockedExchange(&hud.widenedLogged, 1))
                    plugin_log(1, "hud: first eye canvas camera widened (%s eye, from the %s constants builder, canvas "
                                  "%.0fx%.0f, the builder's field %.0fx%.0f, %d copies of its matrix): the HUD laid out "
                                  "one eye wide fills the eye",
                               eye == 1 ? "left" : "right", canvas ? "canvas" : "camera", w, h,
                               p[INK_CAMERA_CANVAS], p[INK_CAMERA_CANVAS + 1], copies);
                else if ((n & (n - 1)) == 0)
                    plugin_log(2, "hud: %lld eye canvas cameras widened", (long long)n);
            }
        }
    } else if (!from && size == INK_CAMERA_BYTES && offset == 0 && hud.oneEye && !hud.widened &&
               !hud.otherCallerLogged && !InterlockedExchange(&hud.otherCallerLogged, 1)) {
        plugin_log(1, "hud: a 0x360-byte map called from %p, not the camera or canvas constants builder's (%p, %p; "
                      "another mod's hook on the map, or another builder): its blocks aren't widened",
                   (void *)ret, (void *)hud.mapReturn, (void *)hud.canvasReturn);
    }
    return hud.mapOrig(buffer, rdx, offset, size);
}

// A float from an ini file, or fallback (logged) if it's missing, malformed or outside lo..hi.
static float stereo_float(const wchar_t *file, const wchar_t *section, const wchar_t *key, float fallback, float lo,
                          float hi)
{
    wchar_t v[64], *end;
    GetPrivateProfileStringW(section, key, L"", v, 64, file);
    double d = wcstod(v, &end);
    if (end == v || !(d >= lo && d <= hi)) {
        plugin_log(1, "fixed: [%ls] %ls = '%ls' isn't a number from %.3f to %.3f: using %.3f", section, key, v, lo, hi,
                   fallback);
        return fallback;
    }
    return (float)d;
}

// The distance from the screen, metres: from the back row (size 0) to the front row (size 100) in equal ratios, as
// sliders for size feel even, and on at the same rate past 100 (up to DISPLAY_SIZE_MAX), so a saved size keeps its
// distance.
static float stereo_distance(float size)
{
    return SCREEN_BACK_ROW * (float)pow(SCREEN_FRONT_ROW / SCREEN_BACK_ROW, size / 100.0f);
}

static void stereo_read_settings(void)
{
    wchar_t v[64];
    int fixed = 0;
    float sep = FIXED_SEP_DEFAULT, size = FIXED_SIZE_DEFAULT;
    // Mod Settings' file has nothing of ours until the first Apply, and the page shows these same defaults till then.
    int applied = stereo.modIni[0] && GetPrivateProfileStringW(MOD_SETTINGS_SECTION, L"Fixed", L"", v, 64, stereo.modIni);
    if (applied) {
        fixed = _wcsicmp(v, L"true") == 0;
        sep = 0.001f * stereo_float(stereo.modIni, MOD_SETTINGS_SECTION, L"EyeGapMm", 1000.0f * sep, 0.0f, 300.0f);
        size = stereo_float(stereo.modIni, MOD_SETTINGS_SECTION, L"DisplaySize", size, 0.0f, DISPLAY_SIZE_MAX);
    }
    float conv = stereo_distance(size);
    stereo.sep = sep;
    stereo.conv = conv;
    stereo.fixed = fixed;
    output_reread(stereo.modIni);
    plugin_log(1, "fixed: settings read: Fixed = %s, eye gap %.1f mm, display size %.0f: distance %.2f m%s",
               fixed ? "on" : "off", 1000.0f * sep, size, conv, applied ? "" : " (nothing applied on the page yet)");
}

// Whether the file's time isn't the one noted in *seen, which then becomes its time. A missing file has time 0.
static int stereo_file_changed(const wchar_t *path, FILETIME *seen)
{
    WIN32_FILE_ATTRIBUTE_DATA a;
    FILETIME now = { 0, 0 };
    if (path[0] && GetFileAttributesExW(path, GetFileExInfoStandard, &a)) now = a.ftLastWriteTime;
    if (CompareFileTime(&now, seen) == 0) return 0;
    *seen = now;
    return 1;
}

// Reads the settings again if Mod Settings' file changed.
static void stereo_reload(void)
{
    if (stereo_file_changed(stereo.modIni, &stereo.modIniTime)) stereo_read_settings();
}

// Reads the settings again if Mod Settings' file changed, at most once a second, from ink's layer tick (which runs in menus too).
// Shares stereo.busy with stereo_tick, so the two never read at once.
static void settings_tick(void)
{
    LONG now = (LONG)GetTickCount(), last = stereo.reloadTick;
    if ((DWORD)(now - last) < 1000 || InterlockedCompareExchange(&stereo.reloadTick, now, last) != last) return;
    if (InterlockedCompareExchange(&stereo.busy, 1, 0) != 0) return;
    DWORD err = GetLastError(); // the game's code around the hooks may use it
    stereo_reload();
    stereo.busy = 0;
    SetLastError(err);
}

void stereo_settings_load(const wchar_t *installDir)
{
    if (_snwprintf(stereo.modIni, MAX_PATH, L"%ls" MOD_SETTINGS_FROM_MOD_DIR, installDir) < 0)
        stereo.modIni[0] = 0;
    stereo.modIni[MAX_PATH - 1] = 0;
    stereo_file_changed(stereo.modIni, &stereo.modIniTime);
    stereo_read_settings(); // even without the file: the defaults
}

// Fixed values are in use: Fixed 3D on, and the getters hooked. In side by side and on a 3D monitor alike: the
// getters are read by the view producer, before the eyes are drawn (and on a monitor, woven).
static int stereo_active(void) { return stereo.fixed && stereo.convOrig; }

// The Odyssey object, or NULL. (While the game's in the getters, it's there: the getters read it the same way.)
static const uint8_t *stereo_object(void)
{
    const uint8_t *renderer = *stereo.renderer;
    return renderer ? *(const uint8_t *const *)(renderer + RENDERER_ODYSSEY) : NULL;
}

// The game's fade while aiming, 1 (none) to 0. In 2.51 the stereo update takes the separation's target to 0 while the
// aim flag is set, and the separation follows it there and back with the game's own smoothing; there's no fade factor
// to read. So from the moment aiming begins the fade is the game's separation over what it was just before, until it's
// back. If it isn't back FADE_BACK_MS after aiming ended (the game's target may have moved meanwhile), the fade ramps
// on to 1 over FADE_RAMP_MS instead of jumping. Called every frame by the separation hook, Fixed 3D on or off, so
// "just before" is known when Fixed 3D is turned on while aiming. If the aim flag's check failed, only "the game's
// separation is 0" counts.
static float stereo_fade(void)
{
    const uint8_t *od = stereo_object();
    if (!od) return 1.0f;
    float sep = *(const volatile float *)(od + OD_SEP);
    if (!stereo.fadeChecked) return sep > 0.0f ? 1.0f : 0.0f;
    int aim = *(const volatile uint8_t *)(od + OD_AIM) != 0;
    DWORD now = GetTickCount();
    if (!stereo.fading) {
        if (!aim) {
            stereo.lastSep = sep;
            return 1.0f;
        }
        stereo.fadeFrom = stereo.lastSep;
        stereo.rampStart = 0;
        stereo.aimEnded = 0;
        stereo.fading = 1; // from several threads: at worst a frame's fade read twice, harmless
    }
    float from = stereo.fadeFrom;
    float x = from > 0.0f ? sep / from : aim ? 0.0f : 1.0f;
    x = !(x > 0.0f) ? 0.0f : x > 1.0f ? 1.0f : x; // not a number counts as 0
    DWORD rampStart = stereo.rampStart;
    float ramp = 0.0f;
    if (rampStart) {
        float t = (float)(now - rampStart) / (float)FADE_RAMP_MS;
        ramp = t >= 1.0f ? 1.0f : stereo.rampFrom + (1.0f - stereo.rampFrom) * t;
    }
    if (aim) {
        stereo.aimEnded = 0;
        if (rampStart) { // aiming again while the end ramps: go on from where the ramp is
            stereo.rampStart = 0;
            if (ramp > x && sep > 0.0f) {
                stereo.fadeFrom = sep / ramp;
                x = ramp;
            }
        }
        return x;
    }
    if (!stereo.aimEnded) stereo.aimEnded = now ? now : 1;
    if (!rampStart && x < 0.99f && now - stereo.aimEnded >= FADE_BACK_MS) {
        stereo.rampFrom = x;
        stereo.rampStart = now ? now : 1;
        return x;
    }
    if (x >= 0.99f || ramp >= 1.0f) {
        stereo.fading = 0;
        stereo.rampStart = 0;
        stereo.lastSep = sep;
        return 1.0f;
    }
    return x > ramp ? x : ramp;
}

// The game's Depth setting through its curve: 1 at Immersive, 0 to 2 (1 if the object's fields can't be trusted).
static float stereo_depth(void)
{
    const uint8_t *od = stereo_object();
    if (!od || !stereo.fadeChecked) return 1.0f;
    float s = *(const volatile float *)(od + OD_DEPTH);
    if (s != s) return 1.0f; // not a number: not the field it should be
    return s < 0.0f ? 0.0f : s > 2.0f ? 2.0f : s;
}

// The eye separation in fixed mode: the IPD, scaled by Depth, faded while aiming.
static float stereo_separation(void) { return stereo.sep * stereo_depth() * stereo_fade(); }

// The Weapon Depth slider, 0 to 1 (1 if its field's check failed).
static float stereo_weapon_depth(void)
{
    const uint8_t *od = stereo_object();
    if (!od || !stereo.fadeChecked) return 1.0f;
    float depth = *(const volatile float *)(od + OD_WEAPON_DEPTH);
    return !(depth > 0.0f) ? 0.0f : depth > 1.0f ? 1.0f : depth; // not a number counts as 0
}

// The weapon's separation in fixed mode, scaled by the Weapon Depth slider: the gap between its eye cameras, which the
// plane rebuild places half of it left and right of the centre. Flat (ray tracing in side by side): 0, both at the
// centre, so the weapon sits at the screen.
static float stereo_weapon_sep(int flat)
{
    return flat ? 0.0f : stereo_separation() * stereo_weapon_depth() * FIXED_REAL_WEAPON;
}

// On-screen parallax at depth z as a fraction of the image width, the game's own expression (2.5: 0x142285E8B):
// sep * (1 - conv / z) / (2 * conv * tan(hfov / 2)). Positive behind the screen, negative in front. 0 if unknown.
static float stereo_parallax(float sep, float conv, float tan2, float z)
{
    float width = 2.0f * conv * tan2; // the width of the view at the convergence distance
    return width > 0.0f && z > 0.0f ? sep * (1.0f - conv / z) / width : 0.0f;
}

// Once a second: picks up settings changes and logs (level 2) the game's stereo state
// and what the hooks return. Reads floats without the object's lock: at worst a line mixes two frames.
static void stereo_tick(float gameSep)
{
    LONG calls = InterlockedIncrement(&stereo.calls);
    LONG now = (LONG)GetTickCount(), last = stereo.logTick;
    if ((DWORD)(now - last) < 1000 || InterlockedCompareExchange(&stereo.logTick, now, last) != last) return;
    if (InterlockedCompareExchange(&stereo.busy, 1, 0) != 0) return;
    InterlockedExchange(&stereo.calls, 0);
    DWORD err = GetLastError(); // the game's code around the hooks may use it
    stereo_reload();
    int active = stereo_active();
    if (active != stereo.wasActive) {
        stereo.wasActive = active;
        plugin_log(1, active ? "fixed: on: the world's eye separation and convergence are the fixed values"
                             : "fixed: off: the game's own stereo");
    }
    const uint8_t *renderer = *stereo.renderer;
    const uint8_t *od = renderer ? *(const uint8_t *const *)(renderer + RENDERER_ODYSSEY) : NULL;
    if (!readable(od, OD_SIZE)) {
        plugin_log(1, "fixed: the Odyssey object isn't readable (%p)", (const void *)od);
        stereo.busy = 0;
        SetLastError(err);
        return;
    }
#define OD_FLOAT(field) (*(const volatile float *)(od + (field)))
    float conv = OD_FLOAT(OD_CONV), nearZ = OD_FLOAT(OD_NEAR), farZ = OD_FLOAT(OD_FAR), tan2 = bd3d_stereo_tan;
    float farParallax = stereo_parallax(gameSep, conv, tan2, farZ), nearParallax = stereo_parallax(gameSep, conv, tan2, nearZ);
    plugin_log(2, "fixed: game sep %.1f mm (target %.1f) conv %.2f m (target %.2f) near %.2f far %.2f s %.2f valid %d "
                  "far pixels %u | parallax near %.2f%% far %.2f%% | Weapon Depth %.2f aim %d | tan %.4f hfov "
                  "%.1f | %ld reads",
               1000.0f * gameSep, 1000.0f * OD_FLOAT(OD_SEP_TARGET), conv, OD_FLOAT(OD_CONV_TARGET), nearZ, farZ,
               OD_FLOAT(OD_DEPTH), od[OD_VALID], (unsigned)*(const volatile uint32_t *)(od + OD_FAR_PIXELS),
               100.0f * nearParallax, 100.0f * farParallax, OD_FLOAT(OD_WEAPON_DEPTH), od[OD_AIM], tan2,
               2.0 * atan(tan2) * 57.29578, (long)calls);
#undef OD_FLOAT
    if (active) {
        float sep = stereo_separation(), fixedConv = stereo.conv, fixedWidth = 2.0f * fixedConv * tan2;
        plugin_log(2, "fixed: returning sep %.1f mm conv %.2f m | parallax near %.2f%% far %.2f%% infinity %.2f%% | image "
                      "%.2f m wide at that distance | Weapon Depth %.2f: weapon sep %.1f mm",
                   1000.0f * sep, fixedConv,
                   100.0f * stereo_parallax(sep, fixedConv, tan2, nearZ), 100.0f * stereo_parallax(sep, fixedConv, tan2, farZ),
                   fixedWidth > 0.0f ? 100.0f * sep / fixedWidth : 0.0f, fixedWidth, stereo_weapon_depth(),
                   1000.0f * stereo_weapon_sep(0));
    }
    stereo.busy = 0;
    SetLastError(err);
}

// A change of the keys: pressing them turns fixed mode over, at once (the next read logs it and sets the weapon).
static void stereo_key(int down)
{
    if (down == stereo.keyDown) return;
    stereo.keyDown = down;
    if (!down) return;
    LONG fixed = !stereo.fixed;
    stereo.fixed = fixed;
    stereo.logTick = (LONG)GetTickCount() - 2000;
    plugin_log(1, "fixed: Ctrl+F8: Fixed = %s", fixed ? "on" : "off");
}

// Whether the game has the keyboard: the same keys in another window aren't for it.
static int game_in_front(void)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

// Looks at the keys about 30 times a second (the separation is read about 1000 times).
static void stereo_hotkey(void)
{
    LONG now = (LONG)GetTickCount(), last = stereo.keyTick;
    if (!stereo.convOrig || (DWORD)(now - last) < 30 || InterlockedCompareExchange(&stereo.keyTick, now, last) != last) return;
    if (InterlockedCompareExchange(&stereo.busy, 1, 0) != 0) return;
    DWORD err = GetLastError();
    int down = (GetAsyncKeyState(VK_F8) & 0x8000) && (GetAsyncKeyState(VK_CONTROL) & 0x8000);
    LONG fixed = stereo.fixed;
    stereo_key(down && game_in_front());
    if (stereo.fixed != fixed) menus_notice(stereo.fixed);
    stereo.busy = 0;
    SetLastError(err);
}

HOOK float hook_camera_sep(void *renderer)
{
    float sep = stereo.sepOrig(renderer);
    stereo_hotkey();
    stereo_tick(sep);
    if (stereo_active()) return stereo_separation();
    stereo_fade(); // the fade follows the game's separation also while Fixed 3D is off
    return sep;
}

HOOK float hook_camera_conv(void *renderer)
{
    float conv = stereo.convOrig(renderer);
    return stereo_active() ? stereo.conv : conv;
}

REGISTER_KEEPING_THUNK(bd3d_thunk_o3d_changed, hook_o3d_changed);
REGISTER_KEEPING_THUNK(bd3d_thunk_set_fg, hook_set_fg);
REGISTER_KEEPING_THUNK(bd3d_thunk_flag_compute, hook_flag_compute);
void bd3d_thunk_o3d_changed(uint8_t *event);
uint8_t bd3d_thunk_set_fg(int32_t index, uint8_t mode);
uint64_t *bd3d_thunk_flag_compute(uint8_t *renderer, uint64_t *flags, void *frame, void *settings);
REGISTER_KEEPING_FLOAT_THUNK(bd3d_thunk_weapon_sep, hook_weapon_sep);
float bd3d_thunk_weapon_sep(void *renderer);
REGISTER_KEEPING_THUNK(bd3d_thunk_camera_build, hook_camera_build);
int64_t bd3d_thunk_camera_build(uint8_t *camera);
REGISTER_KEEPING_THUNK(bd3d_thunk_layer_tick, hook_layer_tick);
int64_t bd3d_thunk_layer_tick(uint8_t *layer, const LayerTick *tick, void *jobs);
REGISTER_KEEPING_THUNK(bd3d_thunk_layer_resize, hook_layer_resize);
int64_t bd3d_thunk_layer_resize(uint8_t *layer, int32_t width, int32_t height);
REGISTER_KEEPING_THUNK(bd3d_thunk_layer_target, hook_layer_target);
int64_t bd3d_thunk_layer_target(uint8_t *layer, int32_t width, int32_t height, void *target);
REGISTER_KEEPING_CALLER_THUNK(bd3d_thunk_cb_map, hook_cb_map);
void *bd3d_thunk_cb_map(void *buffer, uintptr_t unused, uint32_t offset, uint32_t size);
REGISTER_KEEPING_FLOAT_THUNK(bd3d_thunk_camera_sep, hook_camera_sep);
float bd3d_thunk_camera_sep(void *renderer);
REGISTER_KEEPING_FLOAT_THUNK(bd3d_thunk_camera_conv, hook_camera_conv);
float bd3d_thunk_camera_conv(void *renderer);

// On entry to the stereo update: notes its tan(hfov / 2) argument (on the stack, 0x40 above the return address)
// and goes on to the original. No C and no other register touched: the update's caller is the kind of code
// REGISTER_KEEPING_THUNK is for, and that thunk can't pass stack arguments on.
__asm__(".text\n.p2align 4\n.globl bd3d_stub_stereo_update\n"
        ".def bd3d_stub_stereo_update; .scl 2; .type 32; .endef\n"
        "bd3d_stub_stereo_update:\n"
        "push %rax\nmov 0x48(%rsp), %eax\nmov %eax, bd3d_stereo_tan(%rip)\npop %rax\n"
        "jmp *bd3d_stereo_update_orig(%rip)\n");
void bd3d_stub_stereo_update(void);

// ---------------------------------------------------------------- set-up

// Logs why a check failed (a game update, most likely). Returns 0 so callers can `return fail(...)`.
static int fail(const char *what)
{
    plugin_log(1, "framegen: %s (game update?)", what);
    return 0;
}

enum { T_SET_FG, T_O3D, T_FLAG_COMPUTE, T_COUNT }; // in attach order

// The 3D Mode handler and its SetFrameGeneration call: enough to see which way 3D Mode is set (for the menu squeeze).
static int check_handler(ResolveFn resolve, uint8_t **t)
{
    uint8_t *o3d = t[T_O3D] = (uint8_t *)resolve(HASH_O3D_CHANGED);
    uint8_t *setFg = t[T_SET_FG] = (uint8_t *)resolve(HASH_SET_FG);
    plugin_log(1, "framegen: resolved 3D Mode handler %p, SetFrameGeneration %p", (void *)o3d, (void *)setFg);
    if (!in_exe((uintptr_t)o3d, O3D_SIZE) || !in_exe((uintptr_t)setFg, SET_FG_SIZE))
        return fail("3D Mode handler or SetFrameGeneration didn't resolve into the game exe");
    if (aob_find_unique(o3d, O3D_SIZE, AOB_O3D) != 0) return fail("3D Mode handler: start doesn't match");
    long off = aob_find_unique(o3d, O3D_SIZE, AOB_O3D_FG_OFF);
    if (off < 0) return fail("3D Mode handler: the Frame Generation Off call isn't there");
    const uint8_t *call = o3d + off + aob_len(AOB_O3D_FG_OFF) - 1;
    if (call_target(call) != (uintptr_t)setFg) return fail("3D Mode handler: the Off call doesn't go to SetFrameGeneration");
    if (count_calls(o3d, O3D_SIZE, (uintptr_t)setFg) != 1)
        return fail("3D Mode handler: it calls SetFrameGeneration somewhere else too");
    plugin_log(2, "framegen: 3D Mode handler checked (Off call at +0x%lX)", (long)(call - o3d));
    return 1;
}

// How SetFrameGeneration finds its settings var: var(group(root(), *presets), *name).
typedef struct {
    uintptr_t root, group, var, presets, name;
} SettingsLookup;

// SetFrameGeneration's start, and its settings lookup (into l) pointing into the exe.
static int check_settings_lookup(const uint8_t *setFg, SettingsLookup *l)
{
    if (aob_find_unique(setFg, SET_FG_SIZE, AOB_SET_FG) != 0) return fail("SetFrameGeneration: start doesn't match");
    l->root = call_target(setFg + SET_FG_ROOT);
    l->group = call_target(setFg + SET_FG_GROUP);
    l->var = call_target(setFg + SET_FG_VAR);
    l->presets = rip_operand(setFg + SET_FG_PRESETS);
    l->name = rip_operand(setFg + SET_FG_NAME);
    if (!in_exe(l->root, 1) || !in_exe(l->group, 1) || !in_exe(l->var, 1) || !in_exe(l->presets, 8) || !in_exe(l->name, 8))
        return fail("SetFrameGeneration: its settings lookup points outside the exe");
    return 1;
}

// FlagCompute's start, its DLSS-G check and the stereo clear of feature 88 after it. Notes the clear's jnz.
static int check_flag_compute(const uint8_t *flagCompute)
{
    if (aob_find_unique(flagCompute, FLAG_COMPUTE_SIZE, AOB_FLAG_COMPUTE) != 0) return fail("FlagCompute: start doesn't match");
    long off = aob_find_unique(flagCompute, FLAG_COMPUTE_SIZE, AOB_FLAG_DLSSG);
    if (off < 0) return fail("FlagCompute: the DLSS-G check isn't there");
    long clear = aob_find_unique(flagCompute, FLAG_COMPUTE_SIZE, AOB_FLAG_CLEAR);
    if (clear < 0) return fail("FlagCompute: the stereo clear of feature 88 isn't there");
    if (clear < off) return fail("FlagCompute: the stereo clear comes before the DLSS-G check");
    fg.clearJumps[0] = (uint8_t *)flagCompute + clear + CLEAR_JNZ;
    plugin_log(2, "framegen: FlagCompute checked (DLSS-G check at +0x%lX, stereo clear at +0x%lX)", off, clear);
    return 1;
}

// The FSR part of FlagCompute (already checked by check_flag_compute): its check between the DLSS-G check and the
// clear of 88, and the clear of 89 right after the one of 88. Returns 1 and notes the clear's jnz, or 0 (logged) if
// something doesn't match: then only FSR3 and FSR4 keep the game's rule.
static int check_fsr(const uint8_t *flagCompute)
{
    long dlssg = aob_find_unique(flagCompute, FLAG_COMPUTE_SIZE, AOB_FLAG_DLSSG);
    long clear = aob_find_unique(flagCompute, FLAG_COMPUTE_SIZE, AOB_FLAG_CLEAR);
    long off = aob_find_unique(flagCompute, FLAG_COMPUTE_SIZE, AOB_FLAG_FSR);
    long clearFsr = aob_find_unique(flagCompute, FLAG_COMPUTE_SIZE, AOB_FLAG_CLEAR_FSR);
    const char *why = NULL;
    if (off < 0) why = "the FSR frame generation check isn't there";
    else if (off < dlssg || off > clear) why = "the FSR frame generation check isn't between the DLSS-G check and the clear";
    else if (clearFsr < 0) why = "the stereo clear of feature 89 isn't there";
    else if (clearFsr != clear + aob_len(AOB_FLAG_CLEAR)) why = "the stereo clear of feature 89 isn't right after the one of 88";
    if (why) {
        fail(why);
        plugin_log(1, "framegen: FSR frame generation stays off in 3D Mode (DLSS isn't affected)");
        return 0;
    }
    fg.clearJumps[1] = (uint8_t *)flagCompute + clearFsr + CLEAR_FSR_JNZ;
    plugin_log(2, "framegen: FSR checked (its check at +0x%lX, stereo clear at +0x%lX)", off, clearFsr);
    return 1;
}

// The XeSS part of FlagCompute (already checked by check_flag_compute): the read of the XeSS flag between the DLSS-G
// check and the clear of 88, and the clear of 75 after the one of 88. Returns 1 and notes the clear's jnz, or 0 (logged)
// if something doesn't match: then only XeSS keeps the game's rule.
static int check_xess(const uint8_t *flagCompute)
{
    long dlssg = aob_find_unique(flagCompute, FLAG_COMPUTE_SIZE, AOB_FLAG_DLSSG);
    long clear = aob_find_unique(flagCompute, FLAG_COMPUTE_SIZE, AOB_FLAG_CLEAR);
    long off = aob_find_unique(flagCompute, FLAG_COMPUTE_SIZE, AOB_FLAG_XESS);
    long clearXess = aob_find_unique(flagCompute, FLAG_COMPUTE_SIZE, AOB_FLAG_CLEAR_XESS);
    const char *why = NULL;
    if (off < 0) why = "the XeSS frame generation check isn't there";
    else if (off < dlssg || off > clear) why = "the XeSS frame generation check isn't between the DLSS-G check and the clear";
    else if (clearXess < 0) why = "the stereo clear of feature 75 isn't there";
    else if (clearXess < clear) why = "the stereo clear of feature 75 isn't after the one of 88";
    if (why) {
        fail(why);
        plugin_log(1, "framegen: XeSS frame generation stays off in 3D Mode (DLSS and FSR aren't affected)");
        return 0;
    }
    fg.clearJumps[2] = (uint8_t *)flagCompute + clearXess + CLEAR_JNZ;
    plugin_log(2, "framegen: XeSS checked (its check at +0x%lX, stereo clear at +0x%lX)", off, clearXess);
    return 1;
}

// Whether the config var is [Odyssey3D] SBSDebug.
static int is_sbs_var(const uint8_t *sbs)
{
    const char *const *names = (const char *const *)sbs;
    return text_is(names[VAR_NAME / 8], "SBSDebug") && text_is(names[VAR_GROUP / 8], "Odyssey3D");
}

static int check_sbs_var(const uint8_t *sbs)
{
    return is_sbs_var(sbs) || fail("the SBSDebug config var isn't named [Odyssey3D] SBSDebug");
}

// The effects off: in the handler, its own effects off (the bool lookup, the CNames of its two settings and their
// group, the bool setter), and SetFrameGeneration's list setter. Fills fg's effects fields when they all pass, else
// logs which didn't and leaves them NULL: then only the game's two go off. Reads SetFrameGeneration's code, so it runs
// before the hooks are attached.
static void check_effects(const uint8_t *o3d, const uint8_t *setFg)
{
    long vars = aob_find_unique(o3d, O3D_SIZE, AOB_O3D_EFFECT_VARS);
    long off = aob_find_unique(o3d, O3D_SIZE, AOB_O3D_EFFECTS_OFF);
    long set = in_exe((uintptr_t)setFg, SET_FG_SIZE) ? aob_find_unique(setFg, SET_FG_SIZE, AOB_SET_FG_SET) : -1;
    const char *why = NULL;
    uintptr_t boolFind = 0, boolSet = 0, listSet = 0, slots[4] = { 0 };
    if (vars < 0) why = "the 3D Mode handler: the settings it turns off aren't looked up where expected";
    else if (off < 0) why = "the 3D Mode handler: its own effects off isn't there";
    else if (off < vars) why = "the 3D Mode handler: its effects off comes before the lookup";
    else if (set < 0) why = "SetFrameGeneration: the list setter call isn't there";
    else if (!fg.root || !fg.group) why = "SetFrameGeneration's settings lookup wasn't found";
    else {
        const uint8_t *v = o3d + vars, *o = o3d + off;
        boolFind = call_target(v + EFFECT_VARS_FIND1);
        boolSet = call_target(o + EFFECTS_OFF_SET1);
        listSet = call_target(setFg + set + aob_len(AOB_SET_FG_SET) - 1);
        slots[0] = rip_operand(v + EFFECT_VARS_NAME1);
        slots[1] = rip_operand(v + EFFECT_VARS_GROUP1);
        slots[2] = rip_operand(v + EFFECT_VARS_NAME2);
        slots[3] = rip_operand(v + EFFECT_VARS_GROUP2);
        if (call_target(v + EFFECT_VARS_FIND2) != boolFind)
            why = "the 3D Mode handler: its two settings aren't looked up the same way";
        else if (call_target(v + EFFECT_VARS_ROOT1) != (uintptr_t)fg.root ||
                 call_target(v + EFFECT_VARS_ROOT2) != (uintptr_t)fg.root ||
                 call_target(v + EFFECT_VARS_GROUP_CALL1) != (uintptr_t)fg.group ||
                 call_target(v + EFFECT_VARS_GROUP_CALL2) != (uintptr_t)fg.group)
            why = "the 3D Mode handler: its settings' groups aren't found the way SetFrameGeneration finds its own";
        else if (call_target(o + aob_len(AOB_O3D_EFFECTS_OFF) - 1) != boolSet)
            why = "the 3D Mode handler: its two settings aren't turned off the same way";
        else if (!in_exe(boolFind, 16) || !in_exe(boolSet, 16) || !in_exe(listSet, 16))
            why = "the settings lookup or setters point outside the exe";
        else
            for (int i = 0; i < 4 && !why; i++)
                if (!in_exe(slots[i], 8)) why = "the 3D Mode handler: its settings' names point outside the exe";
    }
    if (why) {
        plugin_log(1, "effects: %s (game update?)", why);
        plugin_log(1, "effects: switching 3D Mode on turns off only what the game turns off (Chromatic Aberration and "
                      "Film Grain)");
        return;
    }
    fg.boolFind = (FindFn)boolFind;
    fg.boolSet = (BoolSetFn)boolSet;
    fg.listSet = (ListSetFn)listSet;
    fg.gameOff[0] = (const uint64_t *)slots[0];
    fg.gameOff[1] = (const uint64_t *)slots[2];
    fg.effectsGroup = (const uint64_t *)slots[1];
    plugin_log(2, "effects: checked (the handler's lookup at +0x%lX, its effects off at +0x%lX)", vars, off);
}

// The rest that frame generation in 3D needs: the grey, the settings lookup, FlagCompute and the SBSDebug var. Fills
// fg's lookup and SBSDebug fields when they all pass.
static int check_framegen(ResolveFn resolve, uint8_t **t)
{
    uint8_t *o3d = t[T_O3D], *setFg = t[T_SET_FG];
    uint8_t *flagCompute = t[T_FLAG_COMPUTE] = (uint8_t *)resolve(HASH_FLAG_COMPUTE);
    uint8_t *sbs = (uint8_t *)resolve(HASH_VAR_SBSDEBUG);
    plugin_log(1, "framegen: resolved FlagCompute %p, SBSDebug var %p", (void *)flagCompute, (void *)sbs);
    if (!in_exe((uintptr_t)flagCompute, FLAG_COMPUTE_SIZE) || !in_exe((uintptr_t)sbs, VAR_VALUE + 1))
        return fail("FlagCompute or the SBSDebug var didn't resolve into the game exe");
    if (aob_find_unique(o3d, O3D_SIZE, AOB_O3D_GREY) < 0) return fail("3D Mode handler: the greyed flag isn't set where expected");
    SettingsLookup l = { 0 };
    if (!check_settings_lookup(setFg, &l) || !check_flag_compute(flagCompute) || !check_sbs_var(sbs)) return 0;
    fg.root = (RootFn)l.root;
    fg.group = (FindFn)l.group;
    fg.var = (FindFn)l.var;
    fg.presetsName = (const uint64_t *)l.presets;
    fg.fgName = (const uint64_t *)l.name;
    fg.sbsVar = sbs;
    fg.fsr = check_fsr(flagCompute);
    fg.xess = check_xess(flagCompute);
    check_effects(o3d, setFg);
    return 1;
}

// Attaches hooks first to last; on a failure detaches the ones attached and returns 0.
static int attach_range(void *pluginHandle, R4eHooking *h, uint8_t **t, int first, int last)
{
    static const char *const names[T_COUNT] = { "SetFrameGeneration", "the 3D Mode handler", "FlagCompute" };
    void *const detours[T_COUNT] = { (void *)bd3d_thunk_set_fg, (void *)bd3d_thunk_o3d_changed,
                                     (void *)bd3d_thunk_flag_compute };
    void **const origs[T_COUNT] = { (void **)&fg.setFgOrig, (void **)&fg.o3dOrig, (void **)&fg.flagOrig };
    for (int i = first; i <= last; i++) {
        if (h->Attach(pluginHandle, t[i], detours[i], origs[i])) continue;
        plugin_log(1, "framegen: couldn't hook %s", names[i]);
        while (i-- > first) h->Detach(pluginHandle, t[i]);
        return 0;
    }
    return 1;
}

// Two groups: the handler hooks (the menu squeeze follows 3D Mode switches through them), then, if all their checks
// pass, the frame generation hooks. Either group is attached whole or not at all. Both groups are checked before
// anything is attached: the frame generation checks read SetFrameGeneration's first bytes, which the handler group's
// hook replaces with its jump.
static int attach_hooks(void *pluginHandle, R4eHooking *h, ResolveFn resolve)
{
    uint8_t *t[T_COUNT];
    int handlerOk = check_handler(resolve, t);
    int framegenOk = handlerOk && check_framegen(resolve, t);
    if (!handlerOk || !attach_range(pluginHandle, h, t, T_SET_FG, T_O3D)) {
        plugin_log(1, "framegen: nothing attached: frame generation stays off in 3D Mode, and the menu squeeze sees 3D "
                      "Mode switches only once gameplay shows them");
        if (output.monitor) plugin_log(1, "output: without the 3D Mode handler hook SBSDebug stays on: side by side");
        return 0;
    }
    if (!framegenOk || !attach_range(pluginHandle, h, t, T_FLAG_COMPUTE, T_FLAG_COMPUTE)) {
        plugin_log(1, "framegen: only the 3D Mode handler is hooked (the menu squeeze follows it); frame generation "
                      "stays off in 3D Mode, as in the game");
        return 0;
    }
    fg.framegen = 1;
    plugin_log(1, "framegen: hooks attached; %s frame generation stays available in 3D Mode while [Odyssey3D] "
                  "SBSDebug is on (checked on every call: the engine ini sets it after this)",
               fg.fsr ? (fg.xess ? "DLSS, FSR and XeSS" : "DLSS and FSR") : (fg.xess ? "DLSS and XeSS" : "DLSS"));
    return 1;
}

// A renderer getter: its pattern at the start, and its first mov reading the renderer global. 0 if it doesn't match.
static int check_getter(const uint8_t *getter, size_t size, const char *aob, uintptr_t renderer)
{
    return in_exe((uintptr_t)getter, size) && aob_find_unique(getter, size, aob) == 0 &&
           rip_operand(getter + GETTER_RENDERER) == renderer;
}

// The gun group: the weapon separation getter (renderer vtable +0x448), checked, then hooked, with the SBSDebug var.
// Returns 1 when attached. Without it, the weapon keeps its depth under ray tracing too (its light and shadows may then
// differ between the eyes).
static int attach_gun(void *pluginHandle, R4eHooking *h, ResolveFn resolve)
{
    uint8_t *sep = (uint8_t *)resolve(HASH_WEAPON_SEP);
    uintptr_t renderer = resolve(HASH_RENDERER);
    plugin_log(1, "gun: resolved the weapon separation getter %p", (void *)sep);
    const char *why = NULL;
    if (!fg.sbsVar) why = "the SBSDebug var wasn't found";
    else if (!in_exe(renderer, 8)) why = "the renderer global didn't resolve into the game exe";
    else if (!check_getter(sep, WEAPON_SEP_SIZE, AOB_WEAPON_SEP, renderer)) why = "the weapon separation getter doesn't match";
    else if (!h->Attach(pluginHandle, sep, (void *)bd3d_thunk_weapon_sep, (void **)&fg.sepOrig)) {
        fg.sepOrig = NULL;
        why = "couldn't hook the weapon separation getter";
    }
    if (why) {
        plugin_log(1, "gun: %s (game update?): the weapon keeps the game's depth, also under path tracing or RT Lighting "
                      "or Shadows and with Fixed 3D",
                   why);
        return 0;
    }
    fg.rtRule = fg.boolFind && fg.var;
    if (fg.rtRule)
        plugin_log(1, "gun: weapon separation hooked %p: in side by side the weapon has the game's depth unless path "
                      "tracing, RT Lighting or Shadows is on (then its eye gap is 0: flat; while [Odyssey3D] SBSDebug is on)",
                   (void *)sep);
    else
        plugin_log(1, "gun: weapon separation hooked %p for Fixed 3D only: the ray tracing settings can't be read (the "
                      "frame generation or screen effects checks failed), so the weapon keeps the game's depth under path "
                      "tracing or RT Lighting or Shadows",
                   (void *)sep);
    return 1;
}

// The full SBS group: the camera build (its start, the eye branch and the eye's aspect). Fills in *build and returns 1,
// or logs why not and returns 0.
static int check_full_sbs(ResolveFn resolve, uint8_t **build)
{
    *build = (uint8_t *)resolve(HASH_CAMERA_BUILD);
    plugin_log(1, "fullsbs: resolved camera build %p", (void *)*build);
    const char *why = NULL;
    if (!fg.sbsVar) why = "the SBSDebug var wasn't found";
    else if (!in_exe((uintptr_t)*build, CAMERA_BUILD_SIZE)) why = "the camera build didn't resolve into the game exe";
    else if (aob_find_unique(*build, CAMERA_BUILD_SIZE, AOB_CAMERA_BUILD) != 0) why = "the camera build: start doesn't match";
    else if (aob_find_unique(*build, CAMERA_BUILD_SIZE, AOB_CAMERA_EYE) < 0) why = "the camera build: the eye branch isn't there";
    else if (aob_find_unique(*build, CAMERA_BUILD_SIZE, AOB_CAMERA_EYE_ASPECT) < 0)
        why = "the camera build: the eye's aspect isn't read where expected";
    if (why) {
        plugin_log(1, "fullsbs: %s (game update?): not hooked, side by side stays half SBS in any window", why);
        return 0;
    }
    return 1;
}

// The full SBS group: not with a 3D monitor's own output (Half SBS too, so Output can switch to Full SBS live). Returns 1
// when attached.
static int attach_full_sbs(void *pluginHandle, R4eHooking *h, ResolveFn resolve)
{
    if (output.monitor) {
        plugin_log(1, "fullsbs: not hooked: the output is a 3D monitor's own");
        return 0;
    }
    uint8_t *build;
    if (!check_full_sbs(resolve, &build)) return 0;
    if (!h->Attach(pluginHandle, build, (void *)bd3d_thunk_camera_build, (void **)&full.buildOrig)) {
        full.buildOrig = NULL;
        plugin_log(1, "fullsbs: couldn't hook the camera build: not hooked, side by side stays half SBS in any window");
        return 0;
    }
    if (output.fullSbsAspect > 0.0f)
        plugin_log(1, "fullsbs: camera build hooked; side by side is full SBS in a window at least %.0f times as wide as "
                      "it is high (while [Odyssey3D] SBSDebug is on)",
                   output.fullSbsAspect);
    else
        plugin_log(1, "fullsbs: camera build hooked; side by side is half SBS until Mod Settings' Output changes");
    return 1;
}

// The loading screen group: ink's layer tick (its start). Fills in *tick and returns 1, or logs why not and returns 0.
static int check_loading(ResolveFn resolve, uint8_t **tick)
{
    *tick = (uint8_t *)resolve(HASH_LAYER_TICK);
    const char *why = NULL;
    if (!fg.sbsVar) why = "the SBSDebug var wasn't found";
    else if (!fg.flagOrig) why = "FlagCompute isn't hooked";
    else if (!in_exe((uintptr_t)*tick, LAYER_TICK_SIZE)) why = "the layer tick didn't resolve into the game exe";
    else if (aob_find_unique(*tick, LAYER_TICK_SIZE, AOB_LAYER_TICK) != 0) why = "the layer tick: start doesn't match";
    if (why) {
        plugin_log(1, "loading: %s (game update?): not hooked, loading screens stay as the game draws them", why);
        return 0;
    }
    return 1;
}

// The loading screen group: not with a 3D monitor's own output (no side by side). Returns 1 when attached.
static int attach_loading(void *pluginHandle, R4eHooking *h, ResolveFn resolve)
{
    if (output.monitor) return 0;
    uint8_t *tick;
    if (!check_loading(resolve, &tick)) return 0;
    InitializeSRWLock(&loading.lock);
    if (!h->Attach(pluginHandle, tick, (void *)bd3d_thunk_layer_tick, (void **)&loading.tickOrig)) {
        loading.tickOrig = NULL;
        plugin_log(1, "loading: couldn't hook the layer tick: loading screens stay as the game draws them");
        return 0;
    }
    plugin_log(1, "loading: layer tick hooked; in a window wider than 16:9 loading screens are drawn flat (while "
                  "[Odyssey3D] SBSDebug is on and the menu squeeze runs)");
    return 1;
}

// The HUD group (see the top): the layer resize and target (their starts and where they store the size), and the
// constant buffer map the camera constants builder copies the canvas camera into (its start; in the builder, its frame,
// the canvas size and the eye where the block layout above has them, the map call and the copy from the block after
// it; the same for the canvas constants builder, and its canvas matrix). Fills in t[0..2] (resize, target, map),
// hud.mapReturn and hud.canvasReturn and returns 1, or logs why not and returns 0.
static int check_hud(ResolveFn resolve, uint8_t **t)
{
    t[0] = (uint8_t *)resolve(HASH_LAYER_RESIZE);
    t[1] = (uint8_t *)resolve(HASH_LAYER_TARGET);
    t[2] = (uint8_t *)resolve(HASH_CB_MAP);
    const uint8_t *consts = (const uint8_t *)resolve(HASH_CAMERA_CONSTS);
    const uint8_t *canvas = (const uint8_t *)resolve(HASH_CANVAS_CONSTS);
    const char *why = NULL;
    long at = -1;
    const uint8_t *call = NULL, *canvasCall = NULL;
    if (!loading.tickOrig) why = "the layer tick isn't hooked";
    else if (!fg.boolFind) why = "the settings lookup wasn't found (for 3D Mode)";
    else if (!in_exe((uintptr_t)t[0], LAYER_RESIZE_SIZE) || !in_exe((uintptr_t)t[1], LAYER_TARGET_SIZE) ||
             !in_exe((uintptr_t)t[2], CB_MAP_SIZE) || !in_exe((uintptr_t)consts, CAMERA_CONSTS_SIZE) ||
             !in_exe((uintptr_t)canvas, CANVAS_CONSTS_SIZE))
        why = "a function didn't resolve into the game exe";
    else if (aob_find_unique(t[0], LAYER_RESIZE_SIZE, AOB_LAYER_RESIZE) != 0) why = "the layer resize: start doesn't match";
    else if (aob_find_unique(t[0], LAYER_RESIZE_SIZE, AOB_LAYER_RESIZE_SAME) < 0)
        why = "the layer resize: its size isn't at +0x30";
    else if (aob_find_unique(t[1], LAYER_TARGET_SIZE, AOB_LAYER_TARGET) != 0) why = "the layer target: start doesn't match";
    else if (aob_find_unique(t[1], LAYER_TARGET_SIZE, AOB_LAYER_TARGET_SIZE) < 0)
        why = "the layer target: its size isn't at +0x30";
    else if (aob_find_unique(t[2], CB_MAP_SIZE, AOB_CB_MAP) != 0) why = "the constant buffer map: start doesn't match";
    else if (aob_find_unique(consts, CAMERA_CONSTS_SIZE, AOB_CAMERA_CONSTS) != 0)
        why = "the camera constants: start doesn't match";
    else if (aob_find_unique(consts, CAMERA_CONSTS_SIZE, AOB_CONSTS_CANVAS) < 0)
        why = "the camera constants: the canvas size isn't stored where expected";
    else if ((at = aob_find_unique(consts, CAMERA_CONSTS_SIZE, AOB_CONSTS_UPLOAD)) < 0 ||
             call_target(call = consts + at + aob_len(AOB_CONSTS_UPLOAD) - 1) != (uintptr_t)t[2])
        why = "the camera constants: the camera block isn't mapped where expected";
    else if (aob_find_unique(consts, CAMERA_CONSTS_SIZE, AOB_CONSTS_COPY) != (long)(call + 5 - consts))
        why = "the camera constants: the block isn't copied from where expected";
    else if (aob_find_unique(canvas, CANVAS_CONSTS_SIZE, AOB_CANVAS_CONSTS) != 0)
        why = "the canvas constants: start doesn't match";
    else if (aob_find_unique(canvas, CANVAS_CONSTS_SIZE, AOB_CANVAS_MATRIX) < 0 ||
             aob_find_unique(canvas, CANVAS_CONSTS_SIZE, AOB_CANVAS_MATRIX_W) < 0 ||
             aob_find_unique(canvas, CANVAS_CONSTS_SIZE, AOB_CANVAS_ROW) < 0)
        why = "the canvas constants: the canvas matrix isn't built where expected";
    else if (aob_find_unique(canvas, CANVAS_CONSTS_SIZE, AOB_CANVAS_SIZE) < 0)
        why = "the canvas constants: the canvas size isn't stored where expected";
    else if ((at = aob_find_unique(canvas, CANVAS_CONSTS_SIZE, AOB_CANVAS_ARGS)) < 0 ||
             aob_find_unique(canvas, CANVAS_CONSTS_SIZE, AOB_CANVAS_UPLOAD) != at + aob_len(AOB_CANVAS_ARGS) ||
             call_target(canvasCall = canvas + at + aob_len(AOB_CANVAS_ARGS) + aob_len(AOB_CANVAS_UPLOAD) - 1) !=
                 (uintptr_t)t[2])
        why = "the canvas constants: the canvas block isn't mapped where expected";
    else if (aob_find_unique(canvas, CANVAS_CONSTS_SIZE, AOB_CANVAS_COPY) != (long)(canvasCall + 5 - canvas))
        why = "the canvas constants: the block isn't copied from where expected";
    if (why) {
        plugin_log(1, "hud: %s (game update?): not hooked, the HUD stays laid out over the whole window in full SBS", why);
        return 0;
    }
    hud.resizeFn = t[0];
    hud.targetFn = t[1];
    hud.mapReturn = (uintptr_t)call + 5;
    hud.canvasReturn = (uintptr_t)canvasCall + 5;
    return 1;
}

// The HUD group: with the full SBS and loading groups (it needs the layer tick). All three hooks or none. Returns 1 when
// attached.
static int attach_hud(void *pluginHandle, R4eHooking *h, ResolveFn resolve)
{
    if (output.monitor || !full.buildOrig) return 0;
    uint8_t *t[3];
    if (!check_hud(resolve, t)) return 0;
    void *thunks[3] = { (void *)bd3d_thunk_layer_resize, (void *)bd3d_thunk_layer_target, (void *)bd3d_thunk_cb_map };
    void **origs[3] = { (void **)&hud.resizeOrig, (void **)&hud.targetOrig, (void **)&hud.mapOrig };
    int n = 0;
    while (n < 3 && h->Attach(pluginHandle, t[n], thunks[n], origs[n])) n++;
    if (n < 3) {
        // A hook that can't be taken off keeps its original, so it passes everything on (hud.on stays 0).
        while (n-- > 0)
            if (h->Detach(pluginHandle, t[n])) *origs[n] = NULL;
        plugin_log(1, "hud: couldn't hook the layers or the constant buffer map: the HUD stays laid out over the whole window");
        return 0;
    }
    hud.on = 1;
    plugin_log(1, "hud: layer resize, layer target and constant buffer map hooked; in full SBS with 3D Mode on the HUD and "
                  "notifications are laid out one eye wide");
    return 1;
}

// RED4ext's address lookup, or NULL if this RED4ext has none.
static ResolveFn red4ext_resolver(void)
{
    HMODULE r4e = GetModuleHandleW(L"RED4ext.dll");
    return r4e ? (ResolveFn)(void *)GetProcAddress(r4e, "RED4ext_ResolveAddress") : NULL;
}

// What the fixed mode reads besides the getters: the aim flag (in the stereo update), Depth and Weapon Depth (in the
// settings setter). If one fails, only the fade's details and the two sliders are lost (logged).
static void check_stereo_extras(ResolveFn resolve)
{
    uint8_t *update = (uint8_t *)resolve(HASH_STEREO_UPDATE);
    uint8_t *settings = (uint8_t *)resolve(HASH_STEREO_SETTINGS);
    stereo.fadeChecked = in_exe((uintptr_t)update, STEREO_UPDATE_SIZE) &&
                         aob_find_unique(update, STEREO_UPDATE_SIZE, AOB_STEREO_AIM) >= 0 &&
                         in_exe((uintptr_t)settings, STEREO_SETTINGS_SIZE) &&
                         aob_find_unique(settings, STEREO_SETTINGS_SIZE, AOB_STEREO_DEPTH) >= 0 &&
                         aob_find_unique(settings, STEREO_SETTINGS_SIZE, AOB_STEREO_WEAPON) >= 0;
    if (!stereo.fadeChecked)
        plugin_log(1, "fixed: the aim flag, Depth or Weapon Depth isn't where expected: only the fade's end is seen, and "
                      "Depth and Weapon Depth count as their middle");
}

// The field of view for the log. If it fails, only the log loses it.
static void attach_stereo_update(void *pluginHandle, R4eHooking *h, ResolveFn resolve)
{
    uint8_t *update = (uint8_t *)resolve(HASH_STEREO_UPDATE);
    if (!in_exe((uintptr_t)update, STEREO_UPDATE_SIZE) ||
        aob_find_unique(update, STEREO_UPDATE_SIZE, AOB_STEREO_UPDATE) != 0)
        plugin_log(1, "fixed: the stereo update doesn't match (game update?): no field of view in the log");
    else if (!h->Attach(pluginHandle, update, (void *)bd3d_stub_stereo_update, &bd3d_stereo_update_orig))
        plugin_log(1, "fixed: couldn't hook the stereo update: no field of view in the log");
    else
        plugin_log(1, "fixed: stereo update hooked %p", (void *)update);
}

// The camera's two getters, checked, then attached as a group of their own. Needs fg.sbsVar (find_output_var).
static int attach_stereo(void *pluginHandle, R4eHooking *h, ResolveFn resolve)
{
    uint8_t *sep = (uint8_t *)resolve(HASH_CAMERA_SEP), *conv = (uint8_t *)resolve(HASH_CAMERA_CONV);
    uintptr_t renderer = resolve(HASH_RENDERER);
    plugin_log(1, "fixed: resolved getters %p %p, renderer %p", (void *)sep, (void *)conv, (void *)renderer);
    const char *why = NULL;
    if (!fg.sbsVar) why = "the SBSDebug var wasn't found";
    else if (!in_exe(renderer, 8)) why = "the renderer global didn't resolve into the game exe";
    else if (!check_getter(sep, CAMERA_GETTER_SIZE, AOB_CAMERA_SEP, renderer)) why = "the separation getter doesn't match";
    else if (!check_getter(conv, CAMERA_GETTER_SIZE, AOB_CAMERA_CONV, renderer)) why = "the convergence getter doesn't match";
    else if (!h->Attach(pluginHandle, sep, (void *)bd3d_thunk_camera_sep, (void **)&stereo.sepOrig))
        why = "couldn't hook the separation getter";
    else {
        stereo.renderer = (uint8_t *const *)renderer; // nothing renders yet: plugins load before the game's first frame
        if (!h->Attach(pluginHandle, conv, (void *)bd3d_thunk_camera_conv, (void **)&stereo.convOrig)) {
            why = "couldn't hook the convergence getter";
            // If it stays attached it still needs its original; Ctrl+F8 stays off with no convergence hook.
            if (h->Detach(pluginHandle, sep)) stereo.sepOrig = NULL;
            stereo.convOrig = NULL;
        }
    }
    if (why) {
        plugin_log(1, "fixed: %s (game update?): not hooked, stereo stays as the game sets it", why);
        return 0;
    }
    plugin_log(1, "fixed: camera separation and convergence hooked (the convergence getter is the weapon's too)");
    check_stereo_extras(resolve);
    attach_stereo_update(pluginHandle, h, resolve);
    return 1;
}

// The SBSDebug var, for the output and for Fixed 3D (which needs it to know whether the weapon is flat). Checked on its
// own, so a 3D monitor's output doesn't depend on the frame generation or gun checks.
static void find_output_var(ResolveFn resolve)
{
    uint8_t *sbs = (uint8_t *)resolve(HASH_VAR_SBSDEBUG);
    if (!in_exe((uintptr_t)sbs, VAR_VALUE + 1) || !is_sbs_var(sbs)) {
        plugin_log(1, "output: the SBSDebug config var doesn't check out (game update?): 3D Mode stays as the engine ini "
                      "sets it%s", output.monitor ? " (side by side, also on this 3D monitor)" : "");
        return;
    }
    output.var = sbs;
    fg.sbsVar = sbs;
    plugin_log(1, "output: %s", output.monitor ? "a 3D monitor's own SDK is registered: SBSDebug goes off at the 3D Mode "
                                                 "handler, so the game uses its own output for it"
                                               : "side by side (SBSDebug as the engine ini sets it)");
}

int framegen_load(void *pluginHandle, const R4eSdk *sdk)
{
    if (!sdk || !sdk->hooking || !sdk->hooking->Attach || !sdk->hooking->Detach)
        return fail("RED4ext didn't pass a hooking interface");
    ResolveFn resolve = red4ext_resolver();
    if (!resolve) return fail("RED4ext.dll has no RED4ext_ResolveAddress");
    find_output_var(resolve);
    int attached = attach_hooks(pluginHandle, sdk->hooking, resolve);
    attach_gun(pluginHandle, sdk->hooking, resolve);
    attach_full_sbs(pluginHandle, sdk->hooking, resolve);
    attach_loading(pluginHandle, sdk->hooking, resolve);
    attach_hud(pluginHandle, sdk->hooking, resolve);
    attach_stereo(pluginHandle, sdk->hooking, resolve);
    return attached;
}
