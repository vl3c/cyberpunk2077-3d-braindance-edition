// White-box tests for the frame generation hooks: this file #includes src/braindance3d_framegen.c so it can run
// the byte-pattern checks against a fake copy of the game's code and drive the hooks with fake originals.
// Whether frame generation really runs in 3D is only tested in game: DLSS and FSR3 are; FSR4 and XeSS are untested.
//
// Run: test_framegen.exe [--list] [name filters...]

#include <stdio.h>
#include <stdarg.h>

#include "../../src/braindance3d_framegen.c"

#define TT_IMPLEMENTATION
#include "tinytest.h"
#include "testutil.h"

// ===================================================================================== fakes

static char ft_log[8192];
static int f_noted3d = -1; // what the menu squeeze was last told

void menus_note_3d_mode(int on) { f_noted3d = on; }
void menus_notice(int on) { (void)on; }
// The menu squeeze's game frame count and back buffer, as braindance3d_menus.c would answer.
static long long f_gameFrame;
static unsigned f_winW, f_winH;
long long menus_game_frame(void) { return f_gameFrame; }
static int f_flatFrame; // the menu squeeze saw the game's last frame drawn flat (a menu)
int menus_flat_frame(void) { return f_flatFrame; }
int menus_window_size(unsigned *width, unsigned *height)
{
    *width = f_winW;
    *height = f_winH;
    return f_winW && f_winH;
}

void plugin_log(int level, const char *fmt, ...)
{
    size_t n = strlen(ft_log);
    if (n + 2 >= sizeof(ft_log)) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(ft_log + n, sizeof(ft_log) - n - 1, fmt, ap);
    va_end(ap);
    strcat(ft_log, "\n");
}

// A fake copy of the game's code and data, inside this exe's image (like the real targets are inside the game's).
static uint8_t f_o3d[O3D_SIZE], f_setFg[SET_FG_SIZE], f_other[16], f_flag[FLAG_COMPUTE_SIZE], f_dlssg[16], f_lookup[3][16];
static uint8_t f_fsrCode[FSR_ENABLED_SIZE]; // IsFsrFgEnabled's bytes (never run: the hook tests call fake_fsr_enabled)
static uint64_t f_cnames[2];
static uint8_t f_override[PLANE_OVERRIDE_SIZE], f_rebuild[PLANE_REBUILD_SIZE], f_buildCode[CAMERA_BUILD_SIZE], f_sep[WEAPON_SEP_SIZE];
static uint8_t f_boolVarCode[16], f_boolSetCode[16], f_listSetCode[16];
static uint64_t f_effectSlots[4]; // the handler's CNames: its two settings and their group, twice
static const char *f_sbsVar[8];
static int f_attachFails; // which Attach call fails (1-based), 0 = none
static int f_attached, f_detached;

// Writes pattern at p ("??" bytes become 0) and returns the byte after it.
static uint8_t *put(uint8_t *p, const char *pattern)
{
    uint8_t bytes[128], mask[128];
    int n = aob_parse(pattern, bytes, mask, (int)sizeof(bytes));
    memcpy(p, bytes, n);
    return p + n;
}

static void put_rel32(uint8_t *insnEnd, const void *target) { ((int32_t *)insnEnd)[-1] = (int32_t)((const uint8_t *)target - insnEnd); }

// Lays the fake functions out the way the 2.5 exe has them.
static void fake_game(void)
{
    memset(f_o3d, 0xCC, sizeof(f_o3d));
    memset(f_flag, 0xCC, sizeof(f_flag));
    put(f_o3d, AOB_O3D);
    uint8_t *end = put(f_o3d + 0x188, AOB_O3D_FG_OFF);
    memset(end, 0, 4);
    put_rel32(end + 4, f_setFg); // the trailing E8's rel32
    put(f_o3d + 0x2FE, AOB_O3D_GREY);
    uint8_t *v = f_o3d + 0xDF;
    put(v, AOB_O3D_EFFECT_VARS);
    put_rel32(v + EFFECT_VARS_NAME1 + 7, &f_effectSlots[0]);
    put_rel32(v + EFFECT_VARS_GROUP1 + 7, &f_effectSlots[1]);
    put_rel32(v + EFFECT_VARS_CALL1 + 5, f_boolVarCode);
    put_rel32(v + EFFECT_VARS_NAME2 + 7, &f_effectSlots[2]);
    put_rel32(v + EFFECT_VARS_GROUP2 + 7, &f_effectSlots[3]);
    put_rel32(v + aob_len(AOB_O3D_EFFECT_VARS) + 4, f_boolVarCode);
    uint8_t *o = f_o3d + 0x2D2;
    put(o, AOB_O3D_EFFECTS_OFF);
    put_rel32(o + EFFECTS_OFF_SET1 + 5, f_boolSetCode);
    put_rel32(o + aob_len(AOB_O3D_EFFECTS_OFF) + 4, f_boolSetCode);

    put(f_setFg, AOB_SET_FG);
    put_rel32(f_setFg + SET_FG_ROOT + 5, f_lookup[0]);
    put_rel32(f_setFg + SET_FG_PRESETS + 7, &f_cnames[0]);
    put_rel32(f_setFg + SET_FG_GROUP + 5, f_lookup[1]);
    put_rel32(f_setFg + SET_FG_NAME + 7, &f_cnames[1]);
    put_rel32(f_setFg + SET_FG_VAR + 5, f_lookup[2]);
    put_rel32(put(f_setFg + 0x90, AOB_SET_FG_SET) + 4, f_listSetCode);

    put(f_flag, AOB_FLAG_COMPUTE);
    put(f_flag + 0x5BC, AOB_FLAG_DLSSG);
    put_rel32(f_flag + 0x5BC + FLAG_DLSSG_CALL + 5, f_dlssg);
    put(f_flag + 0x660, AOB_FLAG_FSR);
    put_rel32(f_flag + 0x660 + FLAG_FSR_CALL + 5, f_fsrCode);
    put(f_flag + 0x6A0, AOB_FLAG_XESS);
    put(f_flag + 0x6F0, AOB_FLAG_CLEAR);
    put(f_flag + 0x707, AOB_FLAG_CLEAR_FSR);
    put(f_flag + 0x730, AOB_FLAG_CLEAR_XESS);
    put(f_fsrCode, AOB_FSR_ENABLED);

    memset(f_override, 0xCC, sizeof(f_override));
    memset(f_rebuild, 0xCC, sizeof(f_rebuild));
    put(f_override, AOB_PLANE_OVERRIDE);
    put_rel32(put(f_override + 0xCB, AOB_OVERRIDE_REBUILD) + 4, f_rebuild);
    put(f_rebuild, AOB_PLANE_REBUILD);
    put(f_rebuild + 0xE2, AOB_REBUILD_EYES);
    put_rel32(f_rebuild + 0xE2 + REBUILD_EYES_CALL + 5, f_rebuild); // the left eye: the rebuild calls itself
    put_rel32(put(f_rebuild + 0x19E, AOB_REBUILD_BUILD) + 4, f_buildCode);
    put(f_rebuild + 0x201, AOB_REBUILD_LOOP);
    memset(f_sep, 0xCC, sizeof(f_sep));
    put(f_sep, AOB_WEAPON_SEP);

    f_sbsVar[VAR_NAME / 8] = "SBSDebug";
    f_sbsVar[VAR_GROUP / 8] = "Odyssey3D";
    ((uint8_t *)f_sbsVar)[VAR_VALUE] = 1;
}

static uintptr_t fake_resolve(uint32_t hash)
{
    switch (hash) {
    case HASH_O3D_CHANGED: return (uintptr_t)f_o3d;
    case HASH_SET_FG: return (uintptr_t)f_setFg;
    case HASH_FLAG_COMPUTE: return (uintptr_t)f_flag;
    case HASH_DLSSG_ENABLED: return (uintptr_t)f_dlssg;
    case HASH_VAR_SBSDEBUG: return (uintptr_t)f_sbsVar;
    case HASH_PLANE_OVERRIDE: return (uintptr_t)f_override;
    case HASH_PLANE_REBUILD: return (uintptr_t)f_rebuild;
    case HASH_WEAPON_SEP: return (uintptr_t)f_sep;
    }
    return 0;
}

static uintptr_t resolve_nothing(uint32_t hash) { return 0; }

// Like RED4ext's: the target starts with a jump to the detour from then on (here only the jump's opcode and a zero
// offset, enough to change the bytes the checks read).
static bool fake_attach(void *handle, void *target, void *detour, void **original)
{
    if (++f_attached == f_attachFails) return false;
    memcpy(target, "\xE9\0\0\0\0", 5);
    *original = target;
    return true;
}

static bool fake_detach(void *handle, void *target)
{
    f_detached++;
    return true;
}

static bool fake_detach_fails(void *handle, void *target) { return false; }

static R4eHooking f_hooking = { fake_attach, fake_detach };

// Fake originals and game functions for the hook tests.
static int f_setFgCalls, f_setFgIndex, f_o3dSetsFgOff, f_o3dGreys, f_eligible, f_dlssgOn, f_dlssgCalls;
static uint8_t f_var[SETTING_SIZE];
static uint8_t f_values[5][CSTRING_SIZE]; // the setting's list, as the game builds it

// Puts a short CString (inline) or a long one (on the heap) at p.
static void put_cstring(uint8_t *p, const char *text)
{
    static char heap[5][64];
    static int next;
    memset(p, 0, CSTRING_SIZE);
    uint32_t len = (uint32_t)strlen(text);
    if (len < 16) {
        memcpy(p, text, len);
        *(uint32_t *)(p + CSTRING_LEN_FLAGS) = len;
    } else {
        char *h = heap[next++ % 5];
        strcpy(h, text);
        *(char **)p = h;
        *(uint32_t *)(p + CSTRING_LEN_FLAGS) = len | CSTRING_HEAP;
    }
}

// The menu shows `value` from a built list (Off, DLSS, FSR3, XESS on this "PC"), or, with list < 0, the setting still
// holds the value read from the file.
static void set_fg_value(const char *value, int list)
{
    static const char *const names[] = { "Off", "DLSS", "FSR3", "XESS" };
    uint32_t *flags = (uint32_t *)(f_var + SETTING_FLAGS);
    *flags &= ~(FLAG_FROM_FILE | FLAG_LIST_BUILT);
    if (list < 0) {
        *flags |= FLAG_FROM_FILE;
        put_cstring(f_var + SETTING_FILE_VALUE, value);
        return;
    }
    *flags |= FLAG_LIST_BUILT;
    int index = -1;
    for (int i = 0; i < 4; i++) {
        put_cstring(f_values[i], names[i]);
        if (!strcmp(names[i], value)) index = i;
    }
    *(uint8_t **)(f_var + SETTING_VALUES) = &f_values[0][0];
    *(uint32_t *)(f_var + SETTING_VALUES + 0xC) = 4;
    *(int32_t *)(f_var + SETTING_PENDING) = index;
    *(int32_t *)(f_var + SETTING_APPLIED) = index;
}

static uint8_t orig_set_fg(int32_t index, uint8_t mode)
{
    f_setFgCalls++;
    f_setFgIndex = index;
    return 1;
}

// Does what the game's handler does with 3D Mode on: Frame Generation Off, then the greyed flag.
// Clears event[1] on the way out, as the game's does (the thunk test passes a junk event).
static void orig_o3d(uint8_t *event)
{
    if (f_o3dSetsFgOff) bd3d_thunk_set_fg(0, 1); // the game calls the patched function, so through the thunk
    if (f_o3dGreys) *(uint32_t *)(f_var + SETTING_FLAGS) |= FLAG_GREYED;
    if (readable(event, 2)) event[1] = 0;
}

// The screen effect settings: five bools and Motion Blur (a list: Off, Low, High), and what was set.
static uint8_t f_bools[EFFECT_COUNT][SETTING_SIZE], f_blur[SETTING_SIZE], f_blurValues[3][CSTRING_SIZE];
static int f_boolSets, f_listSets, f_missingBool = -1;
static uint8_t *f_boolSetVar[8], f_boolSetValue[8], f_boolSetMode[8];
static int32_t f_listSetIndex;
static uint8_t f_listSetMode;
static uint8_t *f_listSetVar;

// The ray tracing settings: RT_BOOLS, then RT Lighting (a list), and how often they were looked up.
static uint8_t f_rtBools[RT_BOOL_COUNT][SETTING_SIZE], f_rtLighting[SETTING_SIZE], f_rtGroup[8];
static int f_rtLookups;
static uint8_t f_hud[HUD_REMOVAL_COUNT][SETTING_SIZE]; // the HUD removals in /accessibility/interface

static uint8_t *fake_bool_var(uint64_t group, uint64_t name)
{
    if (group == cname("/graphics/raytracing")) {
        f_rtLookups++;
        for (int i = 0; i < RT_BOOL_COUNT; i++)
            if (name == cname(RT_BOOLS[i])) return f_rtBools[i];
        CHECK_MSG(0, "looked up a ray tracing setting the 2.5 game doesn't have (the game would stop)");
        return NULL;
    }
    if (group == cname("/accessibility/interface")) {
        for (int i = 0; i < HUD_REMOVAL_COUNT; i++)
            if (name == cname(HUD_REMOVALS[i])) return f_hud[i];
        CHECK_MSG(0, "looked up an interface setting the 2.5 game doesn't have (the game would stop)");
        return NULL;
    }
    if (group != cname("/graphics/basic")) return NULL;
    for (int i = 0; i < EFFECT_COUNT; i++)
        if (name == cname(EFFECTS[i])) return i == f_missingBool ? NULL : f_bools[i];
    return NULL;
}

static void fake_bool_set(uint8_t *var, uint8_t value, uint8_t mode)
{
    if (f_boolSets < 8) {
        f_boolSetVar[f_boolSets] = var;
        f_boolSetValue[f_boolSets] = value;
        f_boolSetMode[f_boolSets] = mode;
    }
    f_boolSets++;
}

static void fake_list_set(uint8_t *var, int32_t index, uint8_t mode)
{
    f_listSets++;
    f_listSetVar = var;
    f_listSetIndex = index;
    f_listSetMode = mode;
}

static void fake_effects(void)
{
    static const char *const names[] = { "Off", "Low", "High" };
    memset(f_bools, 0, sizeof(f_bools));
    memset(f_blur, 0, sizeof(f_blur));
    for (int i = 0; i < 3; i++) put_cstring(f_blurValues[i], names[i]);
    *(uint32_t *)(f_blur + SETTING_FLAGS) = 0x8F; // as in the game: a fixed list, without FLAG_LIST_BUILT
    *(uint8_t **)(f_blur + SETTING_VALUES) = &f_blurValues[0][0];
    *(uint32_t *)(f_blur + SETTING_VALUES + 0xC) = 3;
    f_effectSlots[0] = cname("ChromaticAberration");
    f_effectSlots[1] = f_effectSlots[3] = cname("/graphics/basic");
    f_effectSlots[2] = cname("FilmGrain");
    f_boolSets = f_listSets = 0;
    f_missingBool = -1;
    f_listSetVar = NULL;
    f_listSetIndex = -1;
    fg.boolVar = fake_bool_var;
    fg.boolSet = fake_bool_set;
    fg.listSet = fake_list_set;
    fg.gameOff[0] = &f_effectSlots[0];
    fg.gameOff[1] = &f_effectSlots[2];
    fg.effectsGroup = &f_effectSlots[1];
    memset(f_rtBools, 0, sizeof(f_rtBools)); // all ray tracing off
    static uint8_t lightingValues[4][CSTRING_SIZE];
    static const char *const lighting[] = { "Off", "Medium", "Ultra", "Psycho" };
    memset(f_rtLighting, 0, sizeof(f_rtLighting));
    for (int i = 0; i < 4; i++) put_cstring(lightingValues[i], lighting[i]);
    *(uint32_t *)(f_rtLighting + SETTING_FLAGS) = 0x8F; // a fixed list, as Motion Blur's
    *(uint8_t **)(f_rtLighting + SETTING_VALUES) = &lightingValues[0][0];
    *(uint32_t *)(f_rtLighting + SETTING_VALUES + 0xC) = 4;
    f_rtLookups = 0;
    memset((void *)fg.rtVars, 0, sizeof(fg.rtVars));
    fg.rtSearched = 0;
    fg.rtState = RT_UNKNOWN;
}

static uint8_t f_basicGroup[8];
static void *fake_root(void) { return f_lookup; }
static void *fake_find(void *parent, uint64_t name)
{
    if (name == cname("/graphics/basic")) return f_basicGroup;
    if (name == cname("/graphics/raytracing")) return f_rtGroup;
    if (name == cname("RayTracedLighting")) return parent == f_rtGroup ? f_rtLighting : NULL;
    if (name == cname("MotionBlur")) return parent == f_basicGroup ? f_blur : NULL;
    return name == f_cnames[1] ? (void *)f_var : (void *)f_lookup;
}
static void *fake_find_nothing(void *parent, uint64_t cname) { return NULL; }

// Like the game's IsFsrFgEnabled: fsr[0x59] && !fsr[0x5A]. f_renderer's FSR object is f_fsr, its XeSS object f_xess.
static uint8_t f_fsr[0x100], f_xess[0x100], f_renderer[RENDERER_XESS + 8];
static uint8_t fake_fsr_enabled(const uint8_t *fsr) { return fsr[0x59] && !fsr[0x5A]; }

static uint8_t fake_dlssg(uint8_t *sl)
{
    f_dlssgCalls++;
    return (uint8_t)f_dlssgOn;
}

// Like the game's: asks IsDlssgEnabled (through the hook, as it would be patched) only for an eligible view.
static uint64_t f_flagsAfterOrig[2];
static DWORD f_pauseThread;           // this thread's FlagCompute pauses after asking, until f_resume is set
static HANDLE f_asked, f_resume;
static uint64_t *orig_flag_compute(uint8_t *renderer, uint64_t *flags, void *frame, void *settings)
{
    if (f_eligible) hook_dlssg_enabled(NULL);
    if (f_pauseThread == GetCurrentThreadId()) {
        SetEvent(f_asked);
        WaitForSingleObject(f_resume, 10000);
    }
    flags[0] = f_flagsAfterOrig[0];
    flags[1] = f_flagsAfterOrig[1];
    return flags; // the game's caller reads the bits through this
}

// A centre camera with two eye cameras, a plane override that moves them to the centre (like the game's rebuild), and
// a camera build that notes what it was given.
static _Alignas(16) uint8_t f_centre[0x400], f_eyes[2][0x400];
static int f_overrideCalls, f_rebuildMoves, f_builds;
static uint8_t *f_built[4];
static int32_t f_builtAt[4][3]; // each built eye's position when it was built
static float *f_overrideSeen;
static uint8_t *f_cameraSeen;

static void place(uint8_t *camera, int32_t x, int32_t y, int32_t z)
{
    int32_t *p = (int32_t *)(camera + CAMERA_POSITION);
    float *w = (float *)(camera + CAMERA_WORLD);
    p[0] = x, p[1] = y, p[2] = z;
    w[0] = x / 131072.0f, w[1] = y / 131072.0f, w[2] = z / 131072.0f, w[3] = 1.0f;
}

static void fake_cameras(void)
{
    memset(f_centre, 0, sizeof(f_centre));
    memset(f_eyes, 0, sizeof(f_eyes));
    f_centre[CAMERA_FLAGS] = CAMERA_HAS_EYES;
    *(uint8_t **)(f_centre + CAMERA_LEFT_EYE) = f_eyes[0];
    *(uint8_t **)(f_centre + CAMERA_RIGHT_EYE) = f_eyes[1];
    f_eyes[0][CAMERA_FLAGS] = f_eyes[1][CAMERA_FLAGS] = 0x02; // eye cameras
    place(f_centre, 131072, 262144, 65536);
    place(f_eyes[0], 131072 - 4194, 262144, 65536); // 32 mm left and right of the centre
    place(f_eyes[1], 131072 + 4194, 262144, 65536);
}

static int64_t orig_plane_override(float *override, uint8_t *camera)
{
    f_overrideCalls++;
    f_overrideSeen = override;
    f_cameraSeen = camera;
    if (f_rebuildMoves && camera && (camera[CAMERA_FLAGS] & CAMERA_HAS_EYES))
        for (int e = 0; e < 2; e++) {
            uint8_t *eye = *(uint8_t **)(camera + (e ? CAMERA_RIGHT_EYE : CAMERA_LEFT_EYE));
            memcpy(eye + CAMERA_POSITION, camera + CAMERA_POSITION, CAMERA_POSITION_SIZE);
            memcpy(eye + CAMERA_WORLD, camera + CAMERA_WORLD, CAMERA_WORLD_SIZE);
        }
    return 0x5678;
}

static int64_t fake_camera_build(uint8_t *camera)
{
    if (f_builds < 4) {
        f_built[f_builds] = camera;
        memcpy(f_builtAt[f_builds], camera + CAMERA_POSITION, CAMERA_POSITION_SIZE);
    }
    f_builds++;
    return 0;
}

static void ft_begin(void)
{
    static DWORD tls = TLS_OUT_OF_INDEXES;
    if (tls == TLS_OUT_OF_INDEXES) tls = TlsAlloc();
    memset(&fg, 0, sizeof(fg));
    memset(&output, 0, sizeof(output));
    fg.tls = tls;
    fg.framegen = 1;
    f_noted3d = -1;
    ft_log[0] = 0;
    fake_game();
    f_attachFails = f_attached = f_detached = 0;
    f_setFgCalls = f_setFgIndex = 0;
    f_o3dSetsFgOff = f_o3dGreys = 1;
    f_eligible = f_dlssgOn = 1;
    f_dlssgCalls = 0;
    memset(f_var, 0, sizeof(f_var));
    set_fg_value("DLSS", 1);
    f_cnames[0] = 0x1AF15AB3D7A612E0ull;
    f_cnames[1] = 0x1ACE52F474ADA088ull;
    fg.setFgOrig = orig_set_fg;
    fg.o3dOrig = orig_o3d;
    fg.flagOrig = orig_flag_compute;
    fg.dlssgOrig = fake_dlssg;
    fg.fsrEnabled = fake_fsr_enabled;
    memset(f_fsr, 0, sizeof(f_fsr));
    f_fsr[0x59] = 1; // FSR frame generation on
    *(uint8_t **)(f_renderer + RENDERER_FSR) = f_fsr;
    fg.xess = 1;
    memset(f_xess, 0, sizeof(f_xess)); // XeSS frame generation off (the tests that want it on set XESS_FG_ON)
    *(uint8_t **)(f_renderer + RENDERER_XESS) = f_xess;
    fg.root = fake_root;
    fg.group = fake_find;
    fg.var = fake_find;
    fg.presetsName = &f_cnames[0];
    fg.fgName = &f_cnames[1];
    fg.sbsVar = (const uint8_t *)f_sbsVar;
    f_flagsAfterOrig[0] = 0;
    f_flagsAfterOrig[1] = FEATURE_BIT(FEATURE_STEREO);
    fake_cameras();
    fg.planeOrig = orig_plane_override;
    fg.cameraBuild = fake_camera_build;
    f_overrideCalls = f_builds = 0;
    f_rebuildMoves = 1;
    f_overrideSeen = NULL;
    f_cameraSeen = NULL;
    fake_effects();
    find_rt_vars(); // as the handler hook does when 3D Mode goes on
    f_rtLookups = 0;
}

static void set_sbs_debug(int on) { ((uint8_t *)f_sbsVar)[VAR_VALUE] = (uint8_t)on; }

// The 3D Mode handler hook, called with this event (bytes [0] and [1]).
static void menu_switch(uint8_t ev0, uint8_t ev1)
{
    uint8_t event[8] = { ev0, ev1 };
    hook_o3d_changed(event);
}

// ===================================================================================== byte patterns

TEST(aob_finds_the_only_match_with_wildcards)
{
    const uint8_t code[] = { 0x90, 0x48, 0x8B, 0x05, 0x11, 0x22, 0xC3, 0x90 };
    CHECK_EQ_INT(aob_find_unique(code, sizeof(code), "48 8B ?? 11 22 C3"), 1);
    CHECK_EQ_INT(aob_find_unique(code, sizeof(code), "48 8B 05"), 1);
    CHECK_EQ_INT(aob_find_unique(code, sizeof(code), "C3 90"), 6); // right at the end
    CHECK_EQ_INT(aob_find_unique(code, sizeof(code), "90"), -1);    // twice
    CHECK_EQ_INT(aob_find_unique(code, sizeof(code), "48 8B 06"), -1);
    CHECK_EQ_INT(aob_find_unique(code, sizeof(code), "C3 90 90"), -1); // would run past the end
}

TEST(aob_rejects_malformed_patterns)
{
    const uint8_t code[] = { 0x48, 0x8B, 0x05 };
    CHECK_EQ_INT(aob_find_unique(code, sizeof(code), ""), -1);
    CHECK_EQ_INT(aob_find_unique(code, sizeof(code), "48 8"), -1);
    CHECK_EQ_INT(aob_find_unique(code, sizeof(code), "488B"), -1);
    CHECK_EQ_INT(aob_find_unique(code, sizeof(code), "48 XY"), -1);
    CHECK_EQ_INT(aob_len(AOB_FLAG_CLEAR), 19);
    CHECK_EQ_INT(aob_len(AOB_SET_FG), 62);
}

TEST(call_and_rip_targets_are_relative_to_the_next_instruction)
{
    uint8_t code[16] = { 0xE8, 0x10, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x15, 0xF0, 0xFF, 0xFF, 0xFF };
    CHECK(call_target(code) == (uintptr_t)code + 5 + 0x10);
    CHECK(rip_operand(code + 5) == (uintptr_t)code + 12 - 0x10);
}

// ===================================================================================== checks before attaching

TEST(all_four_hooks_attach_when_every_check_passes)
{
    ft_begin();
    memset(&fg, 0, sizeof(fg));
    CHECK_EQ_INT(attach_hooks(NULL, &f_hooking, fake_resolve), 1);
    CHECK_EQ_INT(f_attached, 4);
    CHECK_EQ_INT(f_detached, 0);
    CHECK_EQ_INT(fg.framegen, 1);
    CHECK(fg.setFgOrig == (SetFgFn)(void *)f_setFg);
    CHECK(fg.o3dOrig == (O3dChangedFn)(void *)f_o3d);
    CHECK(fg.flagOrig == (FlagComputeFn)(void *)f_flag);
    CHECK(fg.root == (RootFn)(void *)f_lookup[0]);
    CHECK(fg.group == (FindFn)(void *)f_lookup[1]);
    CHECK(fg.var == (FindFn)(void *)f_lookup[2]);
    CHECK(fg.presetsName == &f_cnames[0]);
    CHECK(fg.fgName == &f_cnames[1]);
    CHECK(fg.dlssgOrig == (DlssgEnabledFn)(void *)f_dlssg);
    CHECK(fg.fsrEnabled == (FsrFgEnabledFn)(void *)f_fsrCode);
    CHECK_EQ_INT(fg.xess, 1);
    CHECK(strstr(ft_log, "hooks attached; DLSS, FSR and XeSS frame generation stays available") != NULL);
    CHECK_EQ_INT(f_setFg[0], 0xE9); // checked before the handler group's hook patched it
}

// A broken handler check: nothing is attached and the log names it.
static void expect_no_hooks(const char *why)
{
    memset(&fg, 0, sizeof(fg));
    ft_log[0] = 0;
    CHECK_EQ_INT(attach_hooks(NULL, &f_hooking, fake_resolve), 0);
    CHECK_EQ_INT(f_attached, 0);
    CHECK_MSG(strstr(ft_log, why) != NULL, "log should say '%s', got: %s", why, ft_log);
    CHECK(strstr(ft_log, "nothing attached") != NULL);
}

// A broken frame generation check: only the handler's two hooks are attached (the menu squeeze still follows 3D Mode),
// and SetFrameGeneration passes everything through.
static void expect_handler_hooks_only(const char *why)
{
    memset(&fg, 0, sizeof(fg));
    ft_log[0] = 0;
    CHECK_EQ_INT(attach_hooks(NULL, &f_hooking, fake_resolve), 0);
    CHECK_EQ_INT(f_attached, 2);
    CHECK_EQ_INT(fg.framegen, 0);
    CHECK_MSG(strstr(ft_log, why) != NULL, "log should say '%s', got: %s", why, ft_log);
    CHECK(strstr(ft_log, "only the 3D Mode handler is hooked") != NULL);
    // With the handler running and asking for Off, the game's rule applies and the squeeze hears "on".
    fg.setFgOrig = orig_set_fg;
    fg.o3dOrig = orig_o3d;
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 1);
    CHECK_EQ_INT(f_noted3d, 1);
}

TEST(nothing_attaches_when_a_hash_does_not_resolve)
{
    ft_begin();
    CHECK_EQ_INT(attach_hooks(NULL, &f_hooking, resolve_nothing), 0);
    CHECK_EQ_INT(f_attached, 0);
    CHECK(strstr(ft_log, "didn't resolve into the game exe") != NULL);
}

TEST(nothing_attaches_when_the_handler_changed)
{
    ft_begin();
    f_o3d[0] = 0x48;
    expect_no_hooks("3D Mode handler: start doesn't match");
    ft_begin();
    memset(f_o3d + 0x188, 0xCC, 8);
    expect_no_hooks("the Frame Generation Off call isn't there");
    ft_begin();
    put(f_o3d + 0x400, AOB_O3D_FG_OFF); // twice: not sure which one
    expect_no_hooks("the Frame Generation Off call isn't there");
    ft_begin();
    put_rel32(f_o3d + 0x188 + aob_len(AOB_O3D_FG_OFF) + 4, f_other);
    expect_no_hooks("doesn't go to SetFrameGeneration");
    ft_begin();
    f_o3d[0x500] = 0xE8; // a second call to SetFrameGeneration
    put_rel32(f_o3d + 0x505, f_setFg);
    expect_no_hooks("it calls SetFrameGeneration somewhere else too");
}

TEST(only_the_handler_is_hooked_when_the_grey_or_set_frame_generation_changed)
{
    ft_begin();
    f_o3d[0x2FE + 7] = 0x0C; // bts eax,0Ch
    expect_handler_hooks_only("the greyed flag isn't set where expected");
    ft_begin();
    f_setFg[SET_FG_PRESETS] = 0x4C;
    expect_handler_hooks_only("SetFrameGeneration: start doesn't match");
    ft_begin();
    put_rel32(f_setFg + SET_FG_GROUP + 5, (uint8_t *)GetModuleHandleW(NULL) - 0x1000);
    expect_handler_hooks_only("its settings lookup points outside the exe");
}

TEST(only_the_handler_is_hooked_when_flag_compute_changed)
{
    ft_begin();
    f_flag[1] = 0;
    expect_handler_hooks_only("FlagCompute: start doesn't match");
    ft_begin();
    f_flag[0x5BC + 3] = 0x60; // another renderer offset
    expect_handler_hooks_only("the DLSS-G check isn't there");
    ft_begin();
    put_rel32(f_flag + 0x5BC + FLAG_DLSSG_CALL + 5, f_other);
    expect_handler_hooks_only("doesn't call IsDlssgEnabled");
    ft_begin();
    f_flag[0x6F0 + 14] = 0x59; // feature 89
    expect_handler_hooks_only("the stereo clear of feature 88 isn't there");
    ft_begin();
    f_flag[0x900] = 0xE8; // a second call to IsDlssgEnabled: its answer wouldn't be the DLSS-G decision
    put_rel32(f_flag + 0x905, f_dlssg);
    expect_handler_hooks_only("IsDlssgEnabled is called somewhere else in it too");
}

TEST(only_the_handler_is_hooked_when_the_sbsdebug_var_is_another_var)
{
    ft_begin();
    f_sbsVar[VAR_NAME / 8] = "StereoEnabled";
    expect_handler_hooks_only("isn't named [Odyssey3D] SBSDebug");
    ft_begin();
    f_sbsVar[VAR_GROUP / 8] = NULL;
    expect_handler_hooks_only("isn't named [Odyssey3D] SBSDebug");
}

TEST(a_failed_attach_detaches_the_hooks_of_its_group)
{
    for (int failAt = 1; failAt <= T_COUNT; failAt++) {
        ft_begin();
        memset(&fg, 0, sizeof(fg));
        f_attachFails = failAt;
        CHECK_EQ_INT(attach_hooks(NULL, &f_hooking, fake_resolve), 0);
        // The handler group is hooks 1-2, the frame generation group 3-4.
        CHECK_EQ_INT(f_detached, failAt <= 2 ? failAt - 1 : failAt - 3);
        CHECK_EQ_INT(fg.framegen, 0);
        CHECK(strstr(ft_log, "couldn't hook") != NULL);
    }
}

TEST(framegen_load_without_red4ext_attaches_nothing)
{
    ft_begin();
    R4eSdk sdk = { 0 };
    sdk.hooking = &f_hooking;
    CHECK_EQ_INT(framegen_load(NULL, &sdk), 0); // no RED4ext.dll in this process
    CHECK_EQ_INT(f_attached, 0);
    CHECK_EQ_INT(framegen_load(NULL, NULL), 0);
}

// ===================================================================================== the 3D Mode handler

TEST(handler_with_sbs_keeps_dlss_frame_generation_and_its_greyed_flag)
{
    ft_begin();
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 0); // the Off was skipped
    CHECK_EQ_INT(*(uint32_t *)(f_var + SETTING_FLAGS) & FLAG_GREYED, 0);
    CHECK_EQ_INT(fg.handlerThread, 0);
    CHECK(strstr(ft_log, "Frame Generation kept and choosable") != NULL);
    CHECK(strstr(ft_log, "index 1 (applied 1) of 4, value 'DLSS'") != NULL);
    CHECK_EQ_INT(f_noted3d, 1); // the menu squeeze hears 3D Mode is on
}

TEST(handler_logs_a_menu_switch_though_the_game_clears_it)
{
    ft_begin();
    uint8_t event[8] = { 0, 1 };
    hook_o3d_changed(event);
    CHECK_EQ_INT(event[1], 0);
    CHECK_MSG(strstr(ft_log, "handler ran (event 1): 3D Mode on (SBSDebug on)") != NULL, "got: %s", ft_log);
}

TEST(handler_ungreys_frame_generation_greyed_by_an_earlier_run)
{
    // Saved as XESS, with the XeSS checks failed: turned Off and greyed at start-up. The next run sees Off and makes it
    // choosable again.
    ft_begin();
    fg.xess = 0;
    set_fg_value("XESS", 1);
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(*(uint32_t *)(f_var + SETTING_FLAGS) & FLAG_GREYED, FLAG_GREYED);
    set_fg_value("Off", 1);
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(*(uint32_t *)(f_var + SETTING_FLAGS) & FLAG_GREYED, 0);
    CHECK_EQ_INT(*(uint32_t *)(f_var + SETTING_FLAGS) & FLAG_LIST_BUILT, FLAG_LIST_BUILT); // other flags kept
}

TEST(handler_does_what_the_game_does_when_the_setting_isnt_found)
{
    ft_begin();
    fg.var = fake_find_nothing;
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 1);
    CHECK(strstr(ft_log, "couldn't find the Frame Generation setting") != NULL);
    CHECK_EQ_INT(f_noted3d, 1);
}

TEST(handler_keeps_off_choosable_on_a_pc_without_dlss_frame_generation)
{
    // An RX 9000 (Off, FSR4, FSR3, XESS): the list has no DLSS, but FSR runs in stereo. Same on any PC without DLSS.
    ft_begin();
    set_fg_value("Off", 1);
    put_cstring(f_values[1], "FSR4");
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 0);
    CHECK_EQ_INT(*(uint32_t *)(f_var + SETTING_FLAGS) & FLAG_GREYED, 0);
}

TEST(handler_says_why_off_is_turned_off_when_the_list_has_neither_dlss_nor_fsr3)
{
    // A list (made up) of Off and XESS only, with the XeSS checks failed: nothing in it runs in 3D, though the FSR checks
    // passed.
    ft_begin();
    fg.xess = 0;
    set_fg_value("Off", 1);
    put_cstring(f_values[1], "XESS");
    put_cstring(f_values[2], "XESS");
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 1);
    CHECK(strstr(ft_log, "Frame Generation is Off, which can't run in 3D, so the game turns it off (the game offers "
                         "neither DLSS frame generation nor FSR3, and the XeSS checks at start-up failed)") != NULL);
    ft_begin(); // the same list with an Intel Arc's XESS left out
    set_fg_value("Off", 1);
    put_cstring(f_values[1], "XeSS2");
    put_cstring(f_values[2], "XeSS2");
    put_cstring(f_values[3], "XeSS2");
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 1);
    CHECK(strstr(ft_log, "(the game offers neither DLSS frame generation, FSR3 nor XESS)") != NULL);
}

TEST(handler_keeps_off_choosable_when_only_xess_runs_in_3d)
{
    // An Intel Arc whose FSR checks failed (made up: a list of Off and XESS), so only XeSS can be picked in 3D Mode.
    ft_begin();
    fg.fsrEnabled = NULL;
    set_fg_value("Off", 1);
    put_cstring(f_values[1], "XESS");
    put_cstring(f_values[2], "XESS");
    CHECK(keep_in_3d(f_var, "Off", 1));
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 0);
    CHECK_EQ_INT(*(uint32_t *)(f_var + SETTING_FLAGS) & FLAG_GREYED, 0);
}

TEST(handler_does_what_the_game_does_when_nothing_offered_runs_in_3d)
{
    // No DLSS in the list, and the FSR and XeSS checks failed at start-up.
    ft_begin();
    fg.fsrEnabled = NULL;
    fg.xess = 0;
    set_fg_value("Off", 1);
    put_cstring(f_values[1], "FSR4");
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 1);
    CHECK_EQ_INT(*(uint32_t *)(f_var + SETTING_FLAGS) & FLAG_GREYED, FLAG_GREYED);
    CHECK(strstr(ft_log, "Frame Generation is Off, which can't run in 3D, so the game turns it off (the game "
                         "offers no DLSS") != NULL);
}

TEST(handler_keeps_the_value_from_the_file_before_the_list_is_built)
{
    // At start-up the list isn't there yet, so it can't tell whether the PC offers DLSS: the saved value decides.
    ft_begin();
    set_fg_value("DLSS", -1);
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 0);
    ft_begin();
    set_fg_value("FSR3", -1);
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 0);
    ft_begin();
    set_fg_value("FSR4", -1);
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 0);
    ft_begin();
    set_fg_value("XESS", -1);
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 0);
    ft_begin();
    set_fg_value("XeSS2", -1); // a value it doesn't know
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 1);
}

TEST(handler_does_what_the_game_does_with_a_value_it_doesnt_know)
{
    // A game update's new value: it may not run in stereo either.
    ft_begin();
    set_fg_value("DLSS", 1);
    put_cstring(f_values[3], "XeSS2");
    *(int32_t *)(f_var + SETTING_PENDING) = 3;
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 1);
    CHECK(strstr(ft_log, "Frame Generation is XeSS2, which can't run in 3D") != NULL);
}

TEST(keep_in_3d_allows_only_off_dlss_fsr_and_xess)
{
    ft_begin();
    set_fg_value("DLSS", 1);
    CHECK(keep_in_3d(f_var, "DLSS", 1));
    CHECK(keep_in_3d(f_var, "FSR3", 1));
    CHECK(keep_in_3d(f_var, "Off", 1));
    CHECK(keep_in_3d(f_var, "", 0)); // unreadable counts as Off
    CHECK(!keep_in_3d(f_var, "FSR4", 1)); // not on this PC's list (no RX 9000)
    CHECK(keep_in_3d(f_var, "XESS", 1));
    CHECK(!keep_in_3d(f_var, "DLSS2", 1));
    fg.xess = 0; // the XeSS checks failed
    CHECK(!keep_in_3d(f_var, "XESS", 1));
    fg.xess = 1;
    put_cstring(f_values[3], "XeSS2"); // a list without XESS
    CHECK(!keep_in_3d(f_var, "XESS", 1));
    fg.xess = 0;
    fg.fsrEnabled = NULL; // the FSR checks failed
    CHECK(!keep_in_3d(f_var, "FSR3", 1));
    CHECK(keep_in_3d(f_var, "Off", 1)); // DLSS can still be chosen
    put_cstring(f_values[1], "FSR4");   // no DLSS either: an RX 9000
    CHECK(!keep_in_3d(f_var, "Off", 1));
    CHECK(!keep_in_3d(f_var, "DLSS", 1));
    CHECK(!keep_in_3d(f_var, "FSR4", 1));
    fg.fsrEnabled = fake_fsr_enabled;
    CHECK(keep_in_3d(f_var, "Off", 1));
    CHECK(keep_in_3d(f_var, "FSR4", 1));
    CHECK(!keep_in_3d(f_var, "DLSS", 1));
    put_cstring(f_values[2], "FSR2"); // a list without FSR3
    CHECK(!keep_in_3d(f_var, "FSR3", 1));
    CHECK(!keep_in_3d(f_var, "Off", 1));
}

TEST(a_handler_run_inside_another_leaves_the_outer_ones_state)
{
    ft_begin();
    fg.offAsked = 1;
    fg.keptFlags = (uint32_t *)(f_var + SETTING_FLAGS);
    fg.handlerThread = 1234;
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(fg.offAsked, 1);
    CHECK(fg.keptFlags == (uint32_t *)(f_var + SETTING_FLAGS));
    CHECK_EQ_INT((int)fg.handlerThread, 1234);
}

TEST(handler_without_sbs_debug_does_what_the_game_does)
{
    ft_begin();
    set_sbs_debug(0);
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 1);
    CHECK_EQ_INT(f_setFgIndex, 0);
    CHECK_EQ_INT(*(uint32_t *)(f_var + SETTING_FLAGS) & FLAG_GREYED, FLAG_GREYED);
    CHECK_EQ_INT(f_noted3d, 1); // the squeeze still follows the handler
}

TEST(on_a_3d_monitor_the_handler_hook_turns_sbsdebug_off_before_the_handler_runs)
{
    ft_begin();
    framegen_set_output(OUTPUT_MONITOR);
    output.var = (uint8_t *)f_sbsVar;
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(((uint8_t *)f_sbsVar)[VAR_VALUE], 0);
    CHECK_EQ_INT(f_setFgCalls, 1); // so the game's rule: Frame Generation Off and greyed
    CHECK_EQ_INT(*(uint32_t *)(f_var + SETTING_FLAGS) & FLAG_GREYED, FLAG_GREYED);
    CHECK(strstr(ft_log, "output: [Odyssey3D] SBSDebug turned off") != NULL);
    CHECK_EQ_INT(framegen_side_by_side(), 0);
    ft_log[0] = 0;
    hook_o3d_changed(NULL); // already off: nothing written or logged
    CHECK(strstr(ft_log, "output:") == NULL);
}

TEST(side_by_side_the_handler_hook_leaves_sbsdebug_alone)
{
    ft_begin();
    output.var = (uint8_t *)f_sbsVar; // framegen_set_output(OUTPUT_SBS) is the default
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(((uint8_t *)f_sbsVar)[VAR_VALUE], 1);
    CHECK_EQ_INT(framegen_side_by_side(), 1);
    ft_begin();
    framegen_set_output(OUTPUT_MONITOR); // the var didn't check out: nothing to write
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(((uint8_t *)f_sbsVar)[VAR_VALUE], 1);
}

TEST(side_by_side_is_assumed_until_the_sbsdebug_var_is_found)
{
    ft_begin();
    fg.sbsVar = NULL;
    CHECK_EQ_INT(framegen_side_by_side(), 1);
    fg.sbsVar = (const uint8_t *)f_sbsVar;
    set_sbs_debug(0);
    CHECK_EQ_INT(framegen_side_by_side(), 0);
}

TEST(find_output_var_checks_the_sbsdebug_var_on_its_own)
{
    ft_begin();
    fg.sbsVar = NULL;
    find_output_var(fake_resolve);
    CHECK_EQ_PTR(output.var, f_sbsVar);
    CHECK_EQ_PTR(fg.sbsVar, f_sbsVar);
    CHECK(strstr(ft_log, "output: side by side") != NULL);
    ft_begin();
    fg.sbsVar = NULL;
    framegen_set_output(OUTPUT_MONITOR);
    find_output_var(fake_resolve);
    CHECK(strstr(ft_log, "a 3D monitor's own SDK is registered") != NULL);
    ft_begin();
    fg.sbsVar = NULL;
    framegen_set_output(OUTPUT_MONITOR);
    f_sbsVar[VAR_NAME / 8] = "StereoEnabled";
    find_output_var(fake_resolve);
    CHECK(output.var == NULL);
    CHECK(fg.sbsVar == NULL);
    CHECK(strstr(ft_log, "doesn't check out") != NULL);
    CHECK(strstr(ft_log, "also on this 3D monitor") != NULL);
}

TEST(handler_keeps_fsr_frame_generation)
{
    ft_begin();
    set_fg_value("FSR3", 1);
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 0);
    CHECK_EQ_INT(*(uint32_t *)(f_var + SETTING_FLAGS) & FLAG_GREYED, 0);
    CHECK(strstr(ft_log, "Frame Generation kept and choosable") != NULL);
    ft_begin();
    set_fg_value("Off", 1);
    put_cstring(f_values[1], "FSR4"); // an RX 9000's list: Off, FSR4, FSR3, XESS
    *(int32_t *)(f_var + SETTING_PENDING) = 1;
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 0);
    CHECK(strstr(ft_log, "value 'FSR4'") != NULL);
    CHECK(strstr(ft_log, "Frame Generation kept and choosable") != NULL);
}

TEST(handler_keeps_xess_frame_generation)
{
    ft_begin();
    set_fg_value("XESS", 1);
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 0);
    CHECK_EQ_INT(*(uint32_t *)(f_var + SETTING_FLAGS) & FLAG_GREYED, 0);
    CHECK(strstr(ft_log, "Frame Generation kept and choosable") != NULL);
}

TEST(handler_still_turns_off_xess_and_fsr_frame_generation_without_their_checks)
{
    ft_begin();
    fg.xess = 0;
    set_fg_value("XESS", 1);
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 1);
    CHECK_EQ_INT(*(uint32_t *)(f_var + SETTING_FLAGS) & FLAG_GREYED, FLAG_GREYED);
    CHECK(strstr(ft_log, "Frame Generation is XESS, which can't run in 3D, so the game turns it off (the XeSS checks "
                         "at start-up failed") != NULL);
    ft_begin();
    fg.fsrEnabled = NULL;
    set_fg_value("FSR3", 1);
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 1);
    CHECK(strstr(ft_log, "Frame Generation is FSR3, which can't run in 3D, so the game turns it off (the FSR checks") != NULL);
    ft_begin();
    fg.fsrEnabled = NULL;
    set_fg_value("Off", 1);
    put_cstring(f_values[1], "FSR4"); // an RX 9000's list: Off, FSR4, FSR3, XESS
    *(int32_t *)(f_var + SETTING_PENDING) = 1;
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 1);
    CHECK(strstr(ft_log, "Frame Generation is FSR4, which can't run in 3D, so the game turns it off (the FSR checks") != NULL);
}

TEST(handler_keeps_frame_generation_off_choosable)
{
    // Off stays choosable (not greyed), so DLSS can be chosen in 3D Mode; so does a value that can't be read.
    ft_begin();
    set_fg_value("Off", 1);
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 0);
    CHECK_EQ_INT(*(uint32_t *)(f_var + SETTING_FLAGS) & FLAG_GREYED, 0);
    ft_begin();
    set_fg_value("nothing", 1); // index -1
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 0);
    CHECK(strstr(ft_log, "value '?'") != NULL);
    ft_begin();
    fg.xess = 0;
    set_fg_value("XESS", 1);
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 1);
}

TEST(frame_generation_value_is_read_from_the_list_or_from_the_file)
{
    char value[32];
    ft_begin();
    set_fg_value("FSR3", 1);
    REQUIRE(fg_value(f_var, value, sizeof(value)));
    CHECK_EQ_STR(value, "FSR3");
    set_fg_value("DLSS", -1); // start-up, before the list is built
    REQUIRE(fg_value(f_var, value, sizeof(value)));
    CHECK_EQ_STR(value, "DLSS");
    put_cstring(f_var + SETTING_FILE_VALUE, "A value long enough for the heap");
    char longValue[64];
    REQUIRE(fg_value(f_var, longValue, sizeof(longValue)));
    CHECK_EQ_STR(longValue, "A value long enough for the heap");
    CHECK(!fg_value(f_var, value, 8)); // doesn't fit
    *(uint32_t *)(f_var + SETTING_FLAGS) &= ~FLAG_FROM_FILE; // neither: nothing to read
    CHECK(!fg_value(f_var, value, sizeof(value)));
    set_fg_value("DLSS", 1);
    *(uint32_t *)(f_var + SETTING_VALUES + 0xC) = 1; // index past the end
    CHECK(!fg_value(f_var, value, sizeof(value)));
}

TEST(handler_with_3d_off_leaves_the_setting_alone)
{
    ft_begin();
    f_o3dSetsFgOff = 0; // the 3D-off branch clears the flag itself
    f_o3dGreys = 0;
    *(uint32_t *)(f_var + SETTING_FLAGS) = 0x1;
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_setFgCalls, 0);
    CHECK_EQ_INT(*(uint32_t *)(f_var + SETTING_FLAGS), 0x1);
    CHECK_EQ_INT(f_noted3d, 0); // the menu squeeze hears 3D Mode is off (the in-game test's inverted squeeze)
    set_sbs_debug(0);
    f_noted3d = -1;
    hook_o3d_changed(NULL);
    CHECK_EQ_INT(f_noted3d, 0);
}

TEST(set_frame_generation_outside_the_handler_passes_through)
{
    ft_begin();
    CHECK_EQ_INT(hook_set_fg(0, 3), 1); // graphics preset or reset to defaults
    CHECK_EQ_INT(f_setFgCalls, 1);
    fg.handlerThread = GetCurrentThreadId();
    hook_set_fg(1, 1); // not "Off"
    CHECK_EQ_INT(f_setFgCalls, 2);
    CHECK(fg.keptFlags == NULL);
    fg.handlerThread = GetCurrentThreadId() + 1; // the handler is running on another thread
    hook_set_fg(0, 1);
    CHECK_EQ_INT(f_setFgCalls, 3);
}

// ===================================================================================== FlagCompute

static uint64_t run_flags(void)
{
    uint64_t flags[2] = { 0, 0 };
    uint64_t *ret = hook_flag_compute(NULL, flags, NULL, NULL);
    CHECK(ret == flags); // a lost return value crashed the game in the first in-game test
    return flags[1];
}

static uint64_t f_otherFlags[2];
static uint64_t *orig_flag_compute_other_buffer(uint8_t *renderer, uint64_t *flags, void *frame, void *settings)
{
    orig_flag_compute(renderer, f_otherFlags, frame, settings);
    return f_otherFlags;
}

TEST(flag_compute_sets_the_bit_where_the_caller_reads_it)
{
    ft_begin();
    fg.flagOrig = orig_flag_compute_other_buffer;
    uint64_t flags[2] = { 0, 0 };
    CHECK(hook_flag_compute(NULL, flags, NULL, NULL) == f_otherFlags);
    CHECK(f_otherFlags[1] == (FEATURE_BIT(FEATURE_STEREO) | FEATURE_BIT(FEATURE_DLSSG)));
    CHECK(flags[1] == 0);
}

static uint64_t *orig_flag_compute_nested(uint8_t *renderer, uint64_t *flags, void *frame, void *settings)
{
    fg.flagOrig = orig_flag_compute;
    uint64_t inner[2];
    f_dlssgOn = 0;
    hook_flag_compute(renderer, inner, frame, settings); // asks and gets "off"
    f_dlssgOn = 1;
    return orig_flag_compute(renderer, flags, frame, settings);
}

TEST(flag_compute_inside_flag_compute_keeps_each_ones_answer)
{
    ft_begin();
    fg.flagOrig = orig_flag_compute_nested;
    CHECK(run_flags() == (FEATURE_BIT(FEATURE_STEREO) | FEATURE_BIT(FEATURE_DLSSG)));
    CHECK_EQ_INT((int)thread_state(), TS_OUTSIDE);
}

TEST(thread_state_keeps_the_last_error)
{
    ft_begin();
    SetLastError(1234);
    set_thread_state(TS_NOT_ASKED);
    CHECK_EQ_INT((int)thread_state(), TS_NOT_ASKED);
    CHECK_EQ_INT((int)GetLastError(), 1234);
    set_thread_state(TS_OUTSIDE);
}

TEST(thunks_have_unwind_info)
{
    // Without it an exception thrown through a hook (or a crash dump's stack) can't get past the thunk.
    void *thunks[] = { (void *)bd3d_thunk_o3d_changed, (void *)bd3d_thunk_set_fg, (void *)bd3d_thunk_dlssg_enabled,
                       (void *)bd3d_thunk_flag_compute, (void *)bd3d_thunk_plane_override,
                       (void *)bd3d_thunk_weapon_sep };
    for (int i = 0; i < 6; i++) {
        DWORD64 base = 0;
        CHECK_MSG(RtlLookupFunctionEntry((DWORD64)(uintptr_t)thunks[i], &base, NULL) != NULL, "thunk %d", i);
    }
}

TEST(stereo_frames_get_dlssg_back_when_the_game_would_run_it)
{
    ft_begin();
    CHECK(run_flags() == (FEATURE_BIT(FEATURE_STEREO) | FEATURE_BIT(FEATURE_DLSSG)));
    CHECK_EQ_INT((int)fg.dlssgCount.restored, 1);
    CHECK(strstr(ft_log, "first one") != NULL);
    run_flags();
    CHECK_EQ_INT((int)fg.dlssgCount.restored, 2);
    CHECK_EQ_INT((int)fg.fsrCount.restored, 0); // no renderer passed: no FSR object to ask
}

static uint64_t run_flags_with_renderer(void)
{
    uint64_t flags[2] = { 0, 0 };
    CHECK(hook_flag_compute(f_renderer, flags, NULL, NULL) == flags);
    return flags[1];
}

TEST(stereo_frames_get_fsr_back_when_the_game_would_run_it)
{
    ft_begin();
    f_dlssgOn = 0; // FSR frame generation instead of DLSS-G
    CHECK(run_flags_with_renderer() == (FEATURE_BIT(FEATURE_STEREO) | FEATURE_BIT(FEATURE_FSR_FG)));
    CHECK_EQ_INT((int)fg.fsrCount.restored, 1);
    CHECK_EQ_INT((int)fg.dlssgCount.restored, 0);
    CHECK(strstr(ft_log, "FSR frame generation running on a 3D frame (first one)") != NULL);
}

TEST(flag_compute_leaves_feature_89_alone_otherwise)
{
    uint64_t stereo = FEATURE_BIT(FEATURE_STEREO), fsr = FEATURE_BIT(FEATURE_FSR_FG);
    ft_begin();
    f_dlssgOn = 0;
    f_fsr[0x5A] = 1; // FSR's own "off" flag
    CHECK(run_flags_with_renderer() == stereo);
    ft_begin();
    f_dlssgOn = 0;
    f_eligible = 0; // the view didn't pass the frame generation checks
    CHECK(run_flags_with_renderer() == stereo);
    ft_begin();
    f_dlssgOn = 0;
    fg.fsrEnabled = NULL; // the FSR checks failed at start-up
    CHECK(run_flags_with_renderer() == stereo);
    ft_begin();
    f_dlssgOn = 0;
    set_sbs_debug(0); // a real 3D monitor
    CHECK(run_flags_with_renderer() == stereo);
    ft_begin();
    f_dlssgOn = 0;
    f_flagsAfterOrig[1] = 0; // 2D: the game sets 89 itself
    CHECK(run_flags_with_renderer() == 0);
    ft_begin();
    f_dlssgOn = 0;
    f_flagsAfterOrig[1] = stereo | fsr; // already on
    run_flags_with_renderer();
    CHECK_EQ_INT((int)fg.fsrCount.restored, 0);
    ft_begin();
    f_dlssgOn = 0;
    *(uint8_t **)(f_renderer + RENDERER_FSR) = NULL; // no FSR object
    CHECK(run_flags_with_renderer() == stereo);
}

TEST(stereo_frames_get_xess_back_when_the_game_would_run_it)
{
    ft_begin();
    f_dlssgOn = 0;      // XeSS frame generation instead of DLSS-G
    f_fsr[0x59] = 0;    // and FSR off
    f_xess[XESS_FG_ON] = 1;
    CHECK(run_flags_with_renderer() == (FEATURE_BIT(FEATURE_STEREO) | FEATURE_BIT(FEATURE_XESS_FG)));
    CHECK_EQ_INT((int)fg.xessCount.restored, 1);
    CHECK_EQ_INT((int)fg.fsrCount.restored, 0);
    CHECK(strstr(ft_log, "XeSS frame generation running on a 3D frame (first one)") != NULL);
}

TEST(flag_compute_leaves_feature_75_alone_otherwise)
{
    uint64_t stereo = FEATURE_BIT(FEATURE_STEREO), xess = FEATURE_BIT(FEATURE_XESS_FG);
    for (int k = 0; k < 6; k++) {
        ft_begin();
        f_dlssgOn = 0;
        f_fsr[0x59] = 0;
        f_xess[XESS_FG_ON] = 1;
        uint64_t want = stereo;
        if (k == 0) f_xess[XESS_FG_ON] = 0;                           // XeSS frame generation isn't on
        if (k == 1) f_eligible = 0;                                   // the view didn't pass the checks
        if (k == 2) fg.xess = 0;                                      // the XeSS checks failed at start-up
        if (k == 3) set_sbs_debug(0);                                 // a real 3D monitor
        if (k == 4) *(uint8_t **)(f_renderer + RENDERER_XESS) = NULL; // no XeSS object
        if (k == 5) f_flagsAfterOrig[1] = want = 0;                   // 2D: the game sets 75 itself
        CHECK_MSG(run_flags_with_renderer() == want, "case %d", k);
        CHECK_MSG(fg.xessCount.restored == 0, "case %d counted", k);
    }
    ft_begin();
    f_dlssgOn = 0;
    f_xess[XESS_FG_ON] = 1;
    f_flagsAfterOrig[1] = stereo | xess; // already on
    run_flags_with_renderer();
    CHECK_EQ_INT((int)fg.xessCount.restored, 0);
}

TEST(flag_compute_changes_nothing_otherwise)
{
    ft_begin();
    f_flagsAfterOrig[1] = 0; // 2D frame
    CHECK(run_flags() == 0);
    ft_begin();
    set_sbs_debug(0); // a real 3D monitor
    CHECK(run_flags() == FEATURE_BIT(FEATURE_STEREO));
    ft_begin();
    f_eligible = 0; // the game's other checks said no for this view, so IsDlssgEnabled isn't asked
    CHECK(run_flags() == FEATURE_BIT(FEATURE_STEREO));
    ft_begin();
    f_dlssgOn = 0; // DLSS-G not loaded or not on
    CHECK(run_flags() == FEATURE_BIT(FEATURE_STEREO));
    ft_begin();
    f_flagsAfterOrig[1] |= FEATURE_BIT(FEATURE_DLSSG); // already on
    run_flags();
    CHECK_EQ_INT((int)fg.dlssgCount.restored, 0);
}

TEST(is_dlssg_enabled_only_counts_inside_flag_compute)
{
    ft_begin();
    CHECK_EQ_INT(hook_dlssg_enabled(NULL), 1); // the per-frame DLSS-G code asking
    f_eligible = 0;
    CHECK(run_flags() == FEATURE_BIT(FEATURE_STEREO));
    CHECK_EQ_INT(f_dlssgCalls, 1);
}

static DWORD WINAPI eligible_view_thread(void *arg)
{
    f_pauseThread = GetCurrentThreadId();
    *(uint64_t *)arg = run_flags();
    return 0;
}

TEST(each_thread_gets_its_own_dlssg_decision)
{
    ft_begin();
    // A worker thread's eligible view is paused inside FlagCompute, right after IsDlssgEnabled said yes. A view on
    // this thread that the game didn't find eligible must not pick up that answer.
    f_asked = CreateEventW(NULL, TRUE, FALSE, NULL);
    f_resume = CreateEventW(NULL, TRUE, FALSE, NULL);
    uint64_t other = 0;
    HANDLE t = CreateThread(NULL, 0, eligible_view_thread, &other, 0, NULL);
    REQUIRE(t != NULL);
    REQUIRE(WaitForSingleObject(f_asked, 10000) == WAIT_OBJECT_0);
    f_eligible = 0;
    CHECK(run_flags() == FEATURE_BIT(FEATURE_STEREO));
    SetEvent(f_resume);
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
    CloseHandle(f_asked);
    CloseHandle(f_resume);
    f_pauseThread = 0;
    CHECK(other == (FEATURE_BIT(FEATURE_STEREO) | FEATURE_BIT(FEATURE_DLSSG)));
}

// ===================================================================================== the register-keeping thunks

// Calls thunk(rcx, rdx, r8, r9) with known values in rcx, rdx (rdxValue), r8-r11 and xmm0-xmm5, the way the game's
// code may keep using them after the call, and writes what they and rax hold afterwards: out[0..5] rcx, rdx, r8-r11,
// out[6] rax, out[7..12] the low halves of xmm0-xmm5.
void ft_call_thunk(void *thunk, uint64_t *out, uint64_t rdxValue);
__asm__(".text\n.globl ft_call_thunk\nft_call_thunk:\n"
        "push %rdi\npush %rbx\npush %rsi\nsub $0x20, %rsp\n" // 16-aligned again, with shadow space
        "mov %rcx, %rbx\nmov %rdx, %rdi\nmov %r8, %rsi\n"
        "movabs $0x7777777777777777, %rax\nmovq %rax, %xmm0\nmovabs $0x8888888888888888, %rax\nmovq %rax, %xmm1\n"
        "movabs $0x9999999999999999, %rax\nmovq %rax, %xmm2\nmovabs $0xAAAAAAAAAAAAAAAA, %rax\nmovq %rax, %xmm3\n"
        "movabs $0xBBBBBBBBBBBBBBBB, %rax\nmovq %rax, %xmm4\nmovabs $0xCCCCCCCCCCCCCCCC, %rax\nmovq %rax, %xmm5\n"
        "movabs $0x1111111111111111, %rcx\nmov %rsi, %rdx\nmovabs $0x3333333333333333, %r8\n"
        "movabs $0x4444444444444444, %r9\nmovabs $0x5555555555555555, %r10\nmovabs $0x6666666666666666, %r11\n"
        "call *%rbx\n"
        "mov %rcx, 0(%rdi)\nmov %rdx, 8(%rdi)\nmov %r8, 16(%rdi)\nmov %r9, 24(%rdi)\nmov %r10, 32(%rdi)\n"
        "mov %r11, 40(%rdi)\nmov %rax, 48(%rdi)\n"
        "movq %xmm0, 56(%rdi)\nmovq %xmm1, 64(%rdi)\nmovq %xmm2, 72(%rdi)\nmovq %xmm3, 80(%rdi)\n"
        "movq %xmm4, 88(%rdi)\nmovq %xmm5, 96(%rdi)\n"
        "add $0x20, %rsp\npop %rsi\npop %rbx\npop %rdi\nret\n");

static float fake_weapon_sep(void *settings) { (void)settings; return 0.017f; } // Weapon Depth 1.0

// Returns rax.
static uint64_t check_thunk_registers(void *thunk, uint64_t rdxValue, uint64_t *xmm0)
{
    uint64_t out[13] = { 0 };
    ft_call_thunk(thunk, out, rdxValue);
    uint64_t want[13] = { 0x1111111111111111ull, rdxValue, 0x3333333333333333ull, 0x4444444444444444ull,
                          0x5555555555555555ull, 0x6666666666666666ull, 0, 0x7777777777777777ull,
                          0x8888888888888888ull, 0x9999999999999999ull, 0xAAAAAAAAAAAAAAAAull,
                          0xBBBBBBBBBBBBBBBBull, 0xCCCCCCCCCCCCCCCCull };
    for (int i = 0; i < 13; i++)
        if (i != 6 && !(i == 7 && xmm0))
            CHECK_MSG(out[i] == want[i], "register %d changed to %llx", i, (unsigned long long)out[i]);
    if (xmm0) *xmm0 = out[7];
    return out[6];
}

static uint64_t check_thunk_keeps_registers(void *thunk, uint64_t rdxValue)
{
    return check_thunk_registers(thunk, rdxValue, NULL);
}

// The same for a thunk whose hook returns a float: xmm0 (register 7) is its answer.
static float check_float_thunk_keeps_registers(void *thunk, uint64_t rdxValue)
{
    uint64_t xmm0 = 0;
    check_thunk_registers(thunk, rdxValue, &xmm0);
    float f;
    memcpy(&f, &xmm0, sizeof(f));
    return f;
}

TEST(thunks_keep_the_callers_registers_and_return_the_result)
{
    ft_begin();
    // IsDlssgEnabled: FlagCompute writes [rcx+0x1F2] right after calling it (the second in-game test's crash).
    f_dlssgOn = 1;
    CHECK_EQ_INT((int)(check_thunk_keeps_registers((void *)bd3d_thunk_dlssg_enabled, 0x2222222222222222ull) & 0xFF), 1);
    CHECK_EQ_INT(f_dlssgCalls, 1);
    // FlagCompute: its caller reads the flags through the returned pointer (the first in-game test's crash). The
    // renderer (rcx) is a test value here, so the FSR and XeSS parts, which read the renderer's objects, stay out.
    fg.fsrEnabled = NULL;
    fg.xess = 0;
    uint64_t flags[2] = { 0, 0 };
    CHECK(check_thunk_keeps_registers((void *)bd3d_thunk_flag_compute, (uint64_t)(uintptr_t)flags) ==
          (uint64_t)(uintptr_t)flags);
    CHECK(flags[1] == (FEATURE_BIT(FEATURE_STEREO) | FEATURE_BIT(FEATURE_DLSSG)));
    // SetFrameGeneration outside the handler, passed through.
    CHECK_EQ_INT((int)(check_thunk_keeps_registers((void *)bd3d_thunk_set_fg, 0x2222222222222222ull) & 0xFF), 1);
    CHECK_EQ_INT(f_setFgCalls, 1);
    // The handler with SBSDebug on: it calls SetFrameGeneration's thunk, which answers 1 itself (kept).
    check_thunk_keeps_registers((void *)bd3d_thunk_o3d_changed, 0x2222222222222222ull);
    CHECK_EQ_INT(f_setFgCalls, 1);
    CHECK(strstr(ft_log, "kept and choosable") != NULL);
    // The plane override (rcx is a test value: the fake original doesn't read the override): the eyes are put back.
    CHECK(check_thunk_keeps_registers((void *)bd3d_thunk_plane_override, (uint64_t)(uintptr_t)f_centre) == 0x5678);
    CHECK_EQ_INT(f_builds, 2);
    // The weapon separation getter (rcx is a test value: the fake original doesn't read it).
    fg.sepOrig = fake_weapon_sep;
    CHECK(check_float_thunk_keeps_registers((void *)bd3d_thunk_weapon_sep, 0x2222222222222222ull) == 0.017f);
}

// ===================================================================================== one function at a time

TEST(aob_at_compares_only_the_unmasked_bytes)
{
    const uint8_t code[] = { 0x48, 0x8B, 0x05, 0x11 };
    uint8_t bytes[8], mask[8];
    int n = aob_parse("48 ?? 05", bytes, mask, 8);
    REQUIRE_EQ_INT(n, 3);
    CHECK_EQ_INT(mask[1], 0);
    CHECK(aob_at(code, bytes, mask, n));
    CHECK(!aob_at(code + 1, bytes, mask, n));
    CHECK_EQ_INT(aob_parse("48 8B 05 11", bytes, mask, 3), 0); // longer than max
}

TEST(count_calls_counts_only_calls_to_the_target)
{
    static uint8_t code[32]; // in the image, within rel32 reach of the targets
    memset(code, 0x90, sizeof(code));
    code[0] = code[10] = code[20] = 0xE8;
    put_rel32(code + 5, f_dlssg);
    put_rel32(code + 15, f_dlssg);
    put_rel32(code + 25, f_setFg);
    CHECK_EQ_INT(count_calls(code, sizeof(code), (uintptr_t)f_dlssg), 2);
    CHECK_EQ_INT(count_calls(code, sizeof(code), (uintptr_t)f_setFg), 1);
    CHECK_EQ_INT(count_calls(code, 24, (uintptr_t)f_setFg), 0); // the call doesn't fit
}

TEST(in_exe_wants_the_whole_range_inside_the_exe_image)
{
    const uint8_t *base = (const uint8_t *)GetModuleHandleW(NULL);
    uintptr_t end = (uintptr_t)base + tu_nt((HMODULE)base)->OptionalHeader.SizeOfImage;
    CHECK(in_exe((uintptr_t)f_o3d, sizeof(f_o3d)));
    CHECK(in_exe(end - 1, 1));
    CHECK(!in_exe(end - 1, 2));
    CHECK(!in_exe(end, 1));
    CHECK(!in_exe((uintptr_t)base - 1, 1));
    void *heap = malloc(16);
    CHECK(!in_exe((uintptr_t)heap, 16));
    free(heap);
}

TEST(readable_and_text_is_need_committed_memory)
{
    CHECK(readable(f_o3d, sizeof(f_o3d)));
    CHECK(!readable(NULL, 1));
    CHECK(!readable((void *)(uintptr_t)8, 1));
    CHECK(text_is("SBSDebug", "SBSDebug"));
    CHECK(!text_is("SBSDebug2", "SBSDebug"));
    CHECK(!text_is("SBS", "SBSDebug"));
    CHECK(!text_is(NULL, "SBSDebug"));
}

TEST(sbs_debug_reads_the_config_vars_value)
{
    ft_begin();
    CHECK_EQ_INT(sbs_debug(), 1);
    set_sbs_debug(0);
    CHECK_EQ_INT(sbs_debug(), 0);
    set_sbs_debug(1);
}

TEST(fg_var_is_found_the_way_set_frame_generation_finds_it)
{
    ft_begin();
    CHECK_EQ_PTR(fg_var(), f_var);
    fg.var = fake_find_nothing;
    CHECK(fg_var() == NULL);
}

TEST(read_cstring_reads_inline_and_heap_text)
{
    uint8_t s[CSTRING_SIZE];
    char out[32];
    put_cstring(s, "DLSS");
    CHECK_EQ_INT(read_cstring(s, out, sizeof(out)), 1);
    CHECK_EQ_STR(out, "DLSS");
    put_cstring(s, "a value longer than sixteen");
    CHECK_EQ_INT(read_cstring(s, out, sizeof(out)), 1);
    CHECK_EQ_STR(out, "a value longer than sixteen");
    CHECK_EQ_INT(read_cstring(s, out, 8), 0); // doesn't fit
    put_cstring(s, "");
    CHECK_EQ_INT(read_cstring(s, out, sizeof(out)), 1);
    CHECK_EQ_STR(out, "");
    *(const char **)s = (const char *)(uintptr_t)8; // a heap pointer that can't be read
    *(uint32_t *)(s + CSTRING_LEN_FLAGS) = 4 | CSTRING_HEAP;
    CHECK_EQ_INT(read_cstring(s, out, sizeof(out)), 0);
    CHECK_EQ_INT(read_cstring(NULL, out, sizeof(out)), 0);
}

TEST(offers_looks_through_the_built_list)
{
    ft_begin();
    set_fg_value("Off", 1);
    CHECK_EQ_INT(offers(f_var, "DLSS"), 1);
    CHECK_EQ_INT(offers(f_var, "FSR3"), 1);
    CHECK_EQ_INT(offers(f_var, "FSR4"), 0);
    put_cstring(f_values[1], "FSR4"); // a PC without DLSS frame generation
    CHECK_EQ_INT(offers(f_var, "DLSS"), 0);
    CHECK_EQ_INT(offers(f_var, "FSR4"), 1);
    *(uint32_t *)(f_var + SETTING_VALUES + 0xC) = 17; // a size this can't trust
    CHECK_EQ_INT(offers(f_var, "FSR4"), 0);
    set_fg_value("Off", -1); // before the list is built it can't tell
    CHECK_EQ_INT(offers(f_var, "DLSS"), 1);
}

TEST(ungrey_clears_only_the_greyed_flag)
{
    ft_begin();
    uint32_t flags = FLAG_GREYED | FLAG_LIST_BUILT | 1;
    ungrey(&flags);
    CHECK_EQ_INT(flags, FLAG_LIST_BUILT | 1);
    CHECK(strstr(ft_log, "Frame Generation flags 0x841 -> 0x41 (not greyed)") != NULL);
    ungrey(&flags);
    CHECK_EQ_INT(flags, FLAG_LIST_BUILT | 1);
}

static DWORD f_threadInHandler;
static void orig_o3d_marks(uint8_t *event)
{
    f_threadInHandler = fg.handlerThread;
    fg.offAsked = 1;
    fg.keptFlags = (uint32_t *)(f_var + SETTING_FLAGS);
}

TEST(run_handler_marks_the_thread_while_the_handler_runs)
{
    ft_begin();
    fg.o3dOrig = orig_o3d_marks;
    fg.offAsked = 7; // an outer run's marks
    fg.handlerThread = 1234;
    int offAsked = 0;
    uint32_t *kept = NULL;
    run_handler(NULL, &offAsked, &kept);
    CHECK_EQ_INT(f_threadInHandler, GetCurrentThreadId());
    CHECK_EQ_INT(offAsked, 1);
    CHECK_EQ_PTR(kept, f_var + SETTING_FLAGS);
    CHECK_EQ_INT(fg.offAsked, 7);
    CHECK(fg.keptFlags == NULL);
    CHECK_EQ_INT(fg.handlerThread, 1234);
}

TEST(only_the_handlers_own_off_call_counts)
{
    ft_begin();
    CHECK(!is_handlers_off(0, 1)); // no handler running
    fg.handlerThread = GetCurrentThreadId();
    CHECK(is_handlers_off(0, 1));
    CHECK(!is_handlers_off(1, 1));
    CHECK(!is_handlers_off(0, 0));
    fg.handlerThread = GetCurrentThreadId() + 1; // another thread's
    CHECK(!is_handlers_off(0, 1));
}

TEST(keep_frame_generation_keeps_off_dlss_or_fsr_while_sbsdebug_is_on)
{
    ft_begin();
    CHECK_EQ_INT(keep_frame_generation(), 1);
    CHECK_EQ_PTR(fg.keptFlags, f_var + SETTING_FLAGS);
    struct { int framegen, sbs, found; const char *value; const char *log; } cases[] = {
        { 0, 1, 1, "DLSS", NULL },
        { 1, 0, 1, "DLSS", NULL },
        { 1, 1, 0, "DLSS", "couldn't find the Frame Generation setting" },
        { 1, 1, 1, "XESS", "Frame Generation is XESS, which can't run in 3D" },
    };
    for (int k = 0; k < 4; k++) {
        ft_begin();
        fg.xess = 0; // so XESS is a value that can't run in 3D
        fg.framegen = cases[k].framegen;
        set_sbs_debug(cases[k].sbs);
        if (!cases[k].found) fg.var = fake_find_nothing;
        set_fg_value(cases[k].value, 1);
        CHECK_MSG(keep_frame_generation() == 0, "case %d kept it", k);
        CHECK_MSG(fg.keptFlags == NULL, "case %d set the flags to ungrey", k);
        if (cases[k].log) CHECK_MSG(strstr(ft_log, cases[k].log) != NULL, "case %d: no \"%s\" in:\n%s", k, cases[k].log, ft_log);
        set_sbs_debug(1);
    }
}

TEST(dlssg_is_restored_only_when_only_stereo_took_it_away)
{
    ft_begin();
    uint64_t stereo = FEATURE_BIT(FEATURE_STEREO), dlssg = FEATURE_BIT(FEATURE_DLSSG);
    CHECK(should_restore_dlssg(TS_DLSSG_ON, stereo));
    CHECK(!should_restore_dlssg(TS_DLSSG_OFF, stereo));
    CHECK(!should_restore_dlssg(TS_NOT_ASKED, stereo));
    CHECK(!should_restore_dlssg(TS_DLSSG_ON, 0));              // a flat view
    CHECK(!should_restore_dlssg(TS_DLSSG_ON, stereo | dlssg)); // already on
    set_sbs_debug(0);
    CHECK(!should_restore_dlssg(TS_DLSSG_ON, stereo));
    set_sbs_debug(1);
}

TEST(fsr_is_restored_for_any_view_that_passed_the_checks)
{
    ft_begin();
    uint64_t stereo = FEATURE_BIT(FEATURE_STEREO), fsr = FEATURE_BIT(FEATURE_FSR_FG);
    CHECK(should_restore_fsr(TS_DLSSG_OFF, stereo, f_renderer));
    CHECK(should_restore_fsr(TS_DLSSG_ON, stereo, f_renderer)); // the game asks both; it doesn't run both
    CHECK(!should_restore_fsr(TS_NOT_ASKED, stereo, f_renderer));
    CHECK(!should_restore_fsr(TS_OUTSIDE, stereo, f_renderer));
    CHECK(!should_restore_fsr(TS_DLSSG_OFF, 0, f_renderer));
    CHECK(!should_restore_fsr(TS_DLSSG_OFF, stereo | fsr, f_renderer));
    CHECK(!should_restore_fsr(TS_DLSSG_OFF, stereo, NULL));
    f_fsr[0x59] = 0;
    CHECK(!should_restore_fsr(TS_DLSSG_OFF, stereo, f_renderer));
}

TEST(restored_frames_are_logged_first_and_then_once_a_minute)
{
    ft_begin();
    count_restored(&fg.dlssgCount, "DLSS");
    CHECK(strstr(ft_log, "DLSS frame generation running on a 3D frame (first one)") != NULL);
    count_restored(&fg.dlssgCount, "DLSS");
    CHECK(strstr(ft_log, "frames with DLSS frame generation in 3D") == NULL);
    fg.dlssgCount.lastSummary = GetTickCount() - 61000;
    count_restored(&fg.dlssgCount, "DLSS");
    CHECK(strstr(ft_log, "3 frames with DLSS frame generation in 3D (3 in the last minute)") != NULL);
    CHECK_EQ_INT((int)fg.dlssgCount.lastRestored, 3);
    count_restored(&fg.fsrCount, "FSR"); // counted on its own
    CHECK(strstr(ft_log, "FSR frame generation running on a 3D frame (first one)") != NULL);
}

TEST(fail_logs_and_returns_0)
{
    ft_begin();
    CHECK_EQ_INT(fail("something moved"), 0);
    CHECK(strstr(ft_log, "framegen: something moved (game update?)") != NULL);
}

TEST(check_handler_finds_the_handler_and_its_off_call)
{
    ft_begin();
    uint8_t *t[T_COUNT] = { 0 };
    CHECK_EQ_INT(check_handler(fake_resolve, t), 1);
    CHECK_EQ_PTR(t[T_O3D], f_o3d);
    CHECK_EQ_PTR(t[T_SET_FG], f_setFg);
    ft_begin();
    f_o3d[0x400] = 0xE8; // a second SetFrameGeneration call
    put_rel32(f_o3d + 0x405, f_setFg);
    CHECK_EQ_INT(check_handler(fake_resolve, t), 0);
    CHECK(strstr(ft_log, "it calls SetFrameGeneration somewhere else too") != NULL);
}

TEST(check_settings_lookup_reads_set_frame_generations_lookup)
{
    ft_begin();
    SettingsLookup l = { 0 };
    CHECK_EQ_INT(check_settings_lookup(f_setFg, &l), 1);
    CHECK(l.root == (uintptr_t)f_lookup[0]);
    CHECK(l.group == (uintptr_t)f_lookup[1]);
    CHECK(l.var == (uintptr_t)f_lookup[2]);
    CHECK(l.presets == (uintptr_t)&f_cnames[0]);
    CHECK(l.name == (uintptr_t)&f_cnames[1]);
    const uint8_t *base = (const uint8_t *)GetModuleHandleW(NULL);
    put_rel32(f_setFg + SET_FG_VAR + 5, base + tu_nt((HMODULE)base)->OptionalHeader.SizeOfImage + 16);
    CHECK_EQ_INT(check_settings_lookup(f_setFg, &l), 0);
    CHECK(strstr(ft_log, "its settings lookup points outside the exe") != NULL);
}

TEST(check_flag_compute_wants_one_dlssg_call_before_the_stereo_clear)
{
    ft_begin();
    CHECK_EQ_INT(check_flag_compute(f_flag, f_dlssg), 1);
    CHECK_EQ_INT(check_flag_compute(f_flag, f_other), 0);
    CHECK(strstr(ft_log, "the DLSS-G check doesn't call IsDlssgEnabled") != NULL);
    ft_begin();
    memset(f_flag + 0x6F0, 0xCC, (size_t)aob_len(AOB_FLAG_CLEAR));
    put(f_flag + 0x100, AOB_FLAG_CLEAR);
    CHECK_EQ_INT(check_flag_compute(f_flag, f_dlssg), 0);
    CHECK(strstr(ft_log, "the stereo clear comes before the DLSS-G check") != NULL);
    ft_begin();
    f_flag[0x900] = 0xE8;
    put_rel32(f_flag + 0x905, f_dlssg);
    CHECK_EQ_INT(check_flag_compute(f_flag, f_dlssg), 0);
    CHECK(strstr(ft_log, "IsDlssgEnabled is called somewhere else in it too") != NULL);
}

TEST(check_fsr_finds_is_fsr_fg_enabled_between_the_dlssg_check_and_the_clears)
{
    ft_begin();
    CHECK_EQ_PTR((void *)check_fsr(f_flag), f_fsrCode);
    struct { int at; uint8_t byte; const char *log; } cases[] = {
        { 0x660 + 9, 0x60, "the FSR frame generation check isn't there" },                 // another renderer offset
        { -1, 0, "the FSR frame generation check isn't between" },                          // moved before the DLSS-G check
        { -2, 0, "the FSR frame generation check doesn't call IsFsrFgEnabled" },           // its target changed
        { -3, 0, "IsFsrFgEnabled is called somewhere else in it too" },
        { 0x707 + 19, 0x58, "the stereo clear of feature 89 isn't there" },
        { -4, 0, "the stereo clear of feature 89 isn't after the one of 88" },
    };
    for (int k = 0; k < 6; k++) {
        ft_begin();
        if (cases[k].at >= 0) f_flag[cases[k].at] = cases[k].byte;
        if (cases[k].at == -1) {
            memset(f_flag + 0x660, 0xCC, (size_t)aob_len(AOB_FLAG_FSR));
            put(f_flag + 0x200, AOB_FLAG_FSR);
            put_rel32(f_flag + 0x200 + FLAG_FSR_CALL + 5, f_fsrCode);
        }
        if (cases[k].at == -2) f_fsrCode[0x3] = 1;
        if (cases[k].at == -3) {
            f_flag[0x900] = 0xE8;
            put_rel32(f_flag + 0x905, f_fsrCode);
        }
        if (cases[k].at == -4) {
            memset(f_flag + 0x707, 0xCC, (size_t)aob_len(AOB_FLAG_CLEAR_FSR));
            put(f_flag + 0x100, AOB_FLAG_CLEAR_FSR);
        }
        CHECK_MSG(check_fsr(f_flag) == NULL, "case %d passed", k);
        CHECK_MSG(strstr(ft_log, cases[k].log) != NULL, "case %d: no \"%s\" in:\n%s", k, cases[k].log, ft_log);
        CHECK(strstr(ft_log, "FSR frame generation stays off in 3D Mode (DLSS isn't affected)") != NULL);
    }
}

TEST(a_failed_fsr_check_leaves_dlss_attached)
{
    ft_begin();
    memset(&fg, 0, sizeof(fg));
    f_fsrCode[0] = 0x90;
    CHECK_EQ_INT(attach_hooks(NULL, &f_hooking, fake_resolve), 1);
    CHECK_EQ_INT(f_attached, 4);
    CHECK(fg.fsrEnabled == NULL);
    CHECK_EQ_INT(fg.xess, 1);
    CHECK(strstr(ft_log, "hooks attached; DLSS and XeSS frame generation stays available") != NULL);
}

TEST(check_xess_finds_the_xess_check_between_the_dlssg_check_and_the_clears)
{
    ft_begin();
    CHECK_EQ_INT(check_xess(f_flag), 1);
    struct { int at; uint8_t byte; const char *log; } cases[] = {
        { 0x6A0 + 3, 0x68, "the XeSS frame generation check isn't there" },  // another renderer offset
        { 0x6A0 + 11, 0xDE, "the XeSS frame generation check isn't there" }, // another flag
        { -1, 0, "the XeSS frame generation check isn't between" },          // moved after the clear
        { 0x730 + 19, 0x4C, "the stereo clear of feature 75 isn't there" },
        { -2, 0, "the stereo clear of feature 75 isn't after the one of 88" },
    };
    for (int k = 0; k < 5; k++) {
        ft_begin();
        if (cases[k].at >= 0) f_flag[cases[k].at] = cases[k].byte;
        if (cases[k].at == -1) {
            memset(f_flag + 0x6A0, 0xCC, (size_t)aob_len(AOB_FLAG_XESS));
            put(f_flag + 0x800, AOB_FLAG_XESS);
        }
        if (cases[k].at == -2) {
            memset(f_flag + 0x730, 0xCC, (size_t)aob_len(AOB_FLAG_CLEAR_XESS));
            put(f_flag + 0x100, AOB_FLAG_CLEAR_XESS);
        }
        CHECK_MSG(check_xess(f_flag) == 0, "case %d passed", k);
        CHECK_MSG(strstr(ft_log, cases[k].log) != NULL, "case %d: no \"%s\" in:\n%s", k, cases[k].log, ft_log);
        CHECK(strstr(ft_log, "XeSS frame generation stays off in 3D Mode (DLSS and FSR aren't affected)") != NULL);
    }
}

TEST(a_failed_xess_check_leaves_dlss_and_fsr_attached)
{
    ft_begin();
    memset(&fg, 0, sizeof(fg));
    f_flag[0x6A0] = 0x90;
    CHECK_EQ_INT(attach_hooks(NULL, &f_hooking, fake_resolve), 1);
    CHECK_EQ_INT(f_attached, 4);
    CHECK_EQ_INT(fg.xess, 0);
    CHECK(fg.fsrEnabled != NULL);
    CHECK(strstr(ft_log, "hooks attached; DLSS and FSR frame generation stays available") != NULL);
}

TEST(check_sbs_var_wants_odyssey3d_sbsdebug)
{
    ft_begin();
    CHECK_EQ_INT(check_sbs_var((const uint8_t *)f_sbsVar), 1);
    f_sbsVar[VAR_GROUP / 8] = "Rendering";
    CHECK_EQ_INT(check_sbs_var((const uint8_t *)f_sbsVar), 0);
    f_sbsVar[VAR_GROUP / 8] = "Odyssey3D";
    f_sbsVar[VAR_NAME / 8] = NULL;
    CHECK_EQ_INT(check_sbs_var((const uint8_t *)f_sbsVar), 0);
    CHECK(strstr(ft_log, "isn't named [Odyssey3D] SBSDebug") != NULL);
}

TEST(check_framegen_fills_in_the_lookup_and_the_sbsdebug_var)
{
    ft_begin();
    memset(&fg, 0, sizeof(fg));
    uint8_t *t[T_COUNT] = { 0 };
    REQUIRE_EQ_INT(check_handler(fake_resolve, t), 1);
    CHECK_EQ_INT(check_framegen(fake_resolve, t), 1);
    CHECK_EQ_PTR(t[T_FLAG_COMPUTE], f_flag);
    CHECK_EQ_PTR(t[T_DLSSG], f_dlssg);
    CHECK_EQ_PTR((void *)fg.root, f_lookup[0]);
    CHECK_EQ_PTR((void *)fg.group, f_lookup[1]);
    CHECK_EQ_PTR((void *)fg.var, f_lookup[2]);
    CHECK_EQ_PTR(fg.presetsName, &f_cnames[0]);
    CHECK_EQ_PTR(fg.fgName, &f_cnames[1]);
    CHECK_EQ_PTR(fg.sbsVar, f_sbsVar);
    CHECK(fg.tls != 0 && fg.tls != TLS_OUT_OF_INDEXES);
    TlsFree(fg.tls);
}

TEST(attach_range_detaches_what_it_attached_when_one_fails)
{
    ft_begin();
    uint8_t *t[T_COUNT] = { f_setFg, f_o3d, f_dlssg, f_flag };
    f_attachFails = 2;
    CHECK_EQ_INT(attach_range(NULL, &f_hooking, t, T_SET_FG, T_O3D), 0);
    CHECK_EQ_INT(f_detached, 1);
    CHECK(strstr(ft_log, "couldn't hook the 3D Mode handler") != NULL);
    ft_begin();
    t[T_DLSSG] = f_dlssg;
    CHECK_EQ_INT(attach_range(NULL, &f_hooking, t, T_DLSSG, T_FLAG_COMPUTE), 1);
    CHECK_EQ_INT(f_attached, 2);
    CHECK_EQ_PTR((void *)fg.dlssgOrig, f_dlssg);
    CHECK_EQ_PTR((void *)fg.flagOrig, f_flag);
}

TEST(red4ext_resolver_needs_red4ext)
{
    CHECK(red4ext_resolver() == NULL); // no RED4ext.dll in this process
}

// ===================================================================================== the gun

TEST(check_gun_finds_the_plane_override_and_the_camera_build)
{
    ft_begin();
    memset(&fg, 0, sizeof(fg));
    CHECK_EQ_PTR(check_gun(fake_resolve), f_override);
    CHECK_EQ_PTR((void *)fg.cameraBuild, f_buildCode);
    CHECK_EQ_PTR(fg.sbsVar, f_sbsVar);
    CHECK(strstr(ft_log, "gun: plane override checked (rebuild call at +0xD2") != NULL);
}

TEST(the_gun_hook_attaches_on_its_own)
{
    ft_begin();
    memset(&fg, 0, sizeof(fg));
    fg.boolVar = fake_bool_var; // the settings lookups (found by the other checks)
    fg.var = fake_find;
    CHECK_EQ_INT(attach_gun(NULL, &f_hooking, fake_resolve), 1);
    CHECK(fg.planeOrig == (PlaneOverrideFn)(void *)f_override);
    CHECK_EQ_INT(f_override[0], 0xE9);
    CHECK(strstr(ft_log, "gun: hook attached") != NULL);
    CHECK_EQ_INT(f_attached, 2);
    CHECK(fg.sepOrig == (WeaponSepFn)(void *)f_sep);
    CHECK(strstr(ft_log, "gun: weapon separation hooked") != NULL);
}

TEST(the_gun_hook_attaches_without_the_weapon_separation)
{
    ft_begin();
    memset(&fg, 0, sizeof(fg));
    fg.boolVar = fake_bool_var;
    fg.var = fake_find;
    f_sep[0] = 0x90; // a game update changed the getter
    CHECK_EQ_INT(attach_gun(NULL, &f_hooking, fake_resolve), 1);
    CHECK_EQ_INT(f_attached, 1);
    CHECK(fg.sepOrig == NULL);
    CHECK(strstr(ft_log, "gun: the weapon separation getter doesn't match (game update?)") != NULL);
    ft_begin();
    memset(&fg, 0, sizeof(fg));
    fg.boolVar = fake_bool_var;
    fg.var = fake_find;
    f_attachFails = 2;
    CHECK_EQ_INT(attach_gun(NULL, &f_hooking, fake_resolve), 1);
    CHECK(fg.sepOrig == NULL);
    CHECK(strstr(ft_log, "gun: couldn't hook the weapon separation getter") != NULL);
}

TEST(the_gun_hook_attaches_when_the_frame_generation_hooks_cant)
{
    ft_begin();
    memset(&fg, 0, sizeof(fg));
    f_o3d[0] = 0x90;
    CHECK_EQ_INT(attach_hooks(NULL, &f_hooking, fake_resolve), 0);
    CHECK_EQ_INT(attach_gun(NULL, &f_hooking, fake_resolve), 1);
    CHECK_EQ_INT(f_attached, 1);
}

static uintptr_t resolve_without_the_rebuild(uint32_t hash) { return hash == HASH_PLANE_REBUILD ? 0 : fake_resolve(hash); }

TEST(the_gun_hook_isnt_attached_when_the_game_code_changed)
{
    static const char *const logs[] = {
        "didn't resolve into the game exe",
        "the plane override: start doesn't match",
        "the plane override: the rebuild call isn't there",
        "the rebuild call doesn't go to the plane rebuild",
        "the plane override calls the plane rebuild somewhere else too",
        "the plane rebuild: start doesn't match",
        "the eye cameras aren't given the position where expected",
        "the left eye camera isn't rebuilt by the rebuild",
        "the camera build after the position isn't there",
        "the camera build call points outside the exe",
        "the plane rebuild calls the camera build somewhere else too",
        "the loop to the eye cameras isn't there",
        "isn't named [Odyssey3D] SBSDebug",
    };
    for (int k = 0; k < 13; k++) {
        ft_begin();
        memset(&fg, 0, sizeof(fg));
        ResolveFn resolve = fake_resolve;
        switch (k) {
        case 0: resolve = resolve_without_the_rebuild; break;
        case 1: f_override[0] = 0x90; break;
        case 2: f_override[0xCB] = 0x90; break;
        case 3: put_rel32(f_override + 0xCB + aob_len(AOB_OVERRIDE_REBUILD) + 4, f_other); break;
        case 4: f_override[0x60] = 0xE8, put_rel32(f_override + 0x65, f_rebuild); break;
        case 5: f_rebuild[0] = 0x90; break;
        case 6: f_rebuild[0xE2 + 50] = 0x13; break; // [rbx] -> [rbx+...]: not the position
        case 7: put_rel32(f_rebuild + 0xE2 + REBUILD_EYES_CALL + 5, f_other); break;
        case 8: f_rebuild[0x19E + 4] = 0x8B; break; // the position in metres goes elsewhere
        case 9: *(int32_t *)(f_rebuild + 0x19E + aob_len(AOB_REBUILD_BUILD)) = 0x7FFFFFF0; break;
        case 10: f_rebuild[0x60] = 0xE8, put_rel32(f_rebuild + 0x65, f_buildCode); break;
        case 11: f_rebuild[0x201 + 6] = 0x02; break; // tests another flag
        case 12: f_sbsVar[VAR_NAME / 8] = "StereoEnabled"; break;
        }
        CHECK_MSG(attach_gun(NULL, &f_hooking, resolve) == 0, "case %d attached", k);
        CHECK_EQ_INT(f_attached, 0);
        CHECK_MSG(strstr(ft_log, logs[k]) != NULL, "case %d: no \"%s\" in:\n%s", k, logs[k], ft_log);
        CHECK(strstr(ft_log, "gun: not hooked: in 3D the weapon stays flat, as in the game") != NULL);
    }
}

TEST(a_failed_gun_attach_is_logged)
{
    ft_begin();
    memset(&fg, 0, sizeof(fg));
    f_attachFails = 1;
    CHECK_EQ_INT(attach_gun(NULL, &f_hooking, fake_resolve), 0);
    CHECK(strstr(ft_log, "gun: couldn't hook the plane override") != NULL);
}

TEST(the_weapons_eye_cameras_are_put_back_and_built_again)
{
    ft_begin();
    uint8_t want[2][0x400];
    memcpy(want, f_eyes, sizeof(want));
    float override[8] = { 0 };
    CHECK(hook_plane_override(override, f_centre) == 0x5678);
    CHECK_EQ_INT(f_overrideCalls, 1);
    CHECK_EQ_PTR(f_overrideSeen, override);
    CHECK_EQ_PTR(f_cameraSeen, f_centre);
    for (int e = 0; e < 2; e++) {
        CHECK_MSG(memcmp(f_eyes[e] + CAMERA_POSITION, want[e] + CAMERA_POSITION, CAMERA_POSITION_SIZE) == 0, "eye %d", e);
        CHECK_MSG(memcmp(f_eyes[e] + CAMERA_WORLD, want[e] + CAMERA_WORLD, CAMERA_WORLD_SIZE) == 0, "eye %d", e);
    }
    REQUIRE_EQ_INT(f_builds, 2);
    CHECK_EQ_PTR(f_built[0], f_eyes[0]);
    CHECK_EQ_PTR(f_built[1], f_eyes[1]);
    CHECK_EQ_INT(f_builtAt[0][0], 131072 - 4194); // built at its own place, not at the centre
    CHECK_EQ_INT(f_builtAt[1][0], 131072 + 4194);
    CHECK(strstr(ft_log, "gun: first weapon view built with its own eye cameras (right eye 64.0, 0.0, 0.0 mm from the "
                         "left)") != NULL);
}

TEST(eye_cameras_the_rebuild_didnt_move_arent_built_again)
{
    ft_begin();
    f_rebuildMoves = 0; // the plane matched its override: nothing rebuilt
    hook_plane_override(NULL, f_centre);
    CHECK_EQ_INT(f_overrideCalls, 1);
    CHECK_EQ_INT(f_builds, 0);
    ft_begin();
    place(f_eyes[0], 131072, 262144, 65536); // aiming: the eyes sit at the centre
    place(f_eyes[1], 131072, 262144, 65536);
    hook_plane_override(NULL, f_centre);
    CHECK_EQ_INT(f_builds, 0);
    CHECK(strstr(ft_log, "weapon view") == NULL);
}

TEST(without_sbs_debug_the_weapon_stays_as_the_game_builds_it)
{
    ft_begin();
    set_sbs_debug(0);
    CHECK(hook_plane_override(NULL, f_centre) == 0x5678);
    CHECK_EQ_INT(f_overrideCalls, 1);
    CHECK_EQ_INT(f_builds, 0);
    CHECK(memcmp(f_eyes[0] + CAMERA_POSITION, f_centre + CAMERA_POSITION, CAMERA_POSITION_SIZE) == 0);
    set_sbs_debug(1);
}

TEST(a_camera_without_eye_cameras_is_left_alone)
{
    ft_begin();
    f_centre[CAMERA_FLAGS] = 0;
    hook_plane_override(NULL, f_centre);
    CHECK_EQ_INT(f_builds, 0);
    ft_begin();
    *(uint8_t **)(f_centre + CAMERA_RIGHT_EYE) = NULL;
    f_rebuildMoves = 0; // the fake would follow the NULL
    hook_plane_override(NULL, f_centre);
    CHECK_EQ_INT(f_builds, 0);
    ft_begin();
    CHECK(hook_plane_override(NULL, NULL) == 0x5678);
    CHECK_EQ_INT(f_overrideCalls, 1);
    CHECK_EQ_INT(f_builds, 0);
}

TEST(weapon_views_are_logged_first_and_then_once_a_minute)
{
    ft_begin();
    hook_plane_override(NULL, f_centre);
    fake_cameras();
    hook_plane_override(NULL, f_centre);
    CHECK_EQ_INT(f_builds, 4);
    CHECK(strstr(ft_log, "weapon views built") == NULL);
    fg.gunCount.lastSummary = GetTickCount() - 61000;
    fake_cameras();
    hook_plane_override(NULL, f_centre);
    CHECK(strstr(ft_log, "gun: 3 weapon views built with their own eye cameras (3 in the last minute)") != NULL);
}

// Turns one ray tracing setting on: RT_BOOLS[i], or RT Lighting for RT_LIGHTING.
static void rt_on(int i)
{
    if (i < RT_BOOL_COUNT) f_rtBools[i][BOOL_SETTING_VALUE] = 1;
    else *(int32_t *)(f_rtLighting + SETTING_APPLIED) = 2; // Ultra
}

TEST(each_listed_ray_tracing_setting_keeps_the_weapon_flat)
{
    for (int i = RT_PATH; i <= RT_LIGHTING; i++) {
        const char *name = i < RT_BOOL_COUNT ? RT_BOOLS[i] : "RayTracedLighting";
        ft_begin();
        f_rtBools[RT_MASTER][BOOL_SETTING_VALUE] = 1;
        rt_on(i);
        CHECK(hook_plane_override(NULL, f_centre) == 0x5678);
        CHECK_EQ_INT(f_overrideCalls, 1);
        CHECK_MSG(f_builds == 0, "%s", name);
        CHECK(memcmp(f_eyes[0] + CAMERA_POSITION, f_centre + CAMERA_POSITION, CAMERA_POSITION_SIZE) == 0);
        char want[96];
        snprintf(want, sizeof(want), "gun: ray tracing is on (%s): the weapon stays flat", name);
        CHECK_MSG(strstr(ft_log, want) != NULL, "%s", want);
    }
}

// The gun's log lines when the weapon gets its depth back, and when its eye gap goes to 0.
#define LOG_GUN_DEPTH \
    "gun: no path tracing, RT Lighting or RT shadows: the weapon has depth"
#define LOG_GAP_ZERO \
    "gun: path tracing or RT Lighting or Shadows on (or unknown): the weapon's eye gap is 0 (as Weapon Depth 0)"

TEST(rt_reflections_keep_the_weapons_depth)
{
    // Only the settings seen to break the weapon are checked: Reflections isn't even looked up (the fake lookup fails
    // a test on any name it doesn't know). Local Shadows is (seen to break it).
    int localShadows = 0;
    for (int i = 0; i < RT_BOOL_COUNT; i++) {
        CHECK_MSG(strcmp(RT_BOOLS[i], "RayTracedReflections") != 0, "%s", RT_BOOLS[i]);
        localShadows |= strcmp(RT_BOOLS[i], "RayTracedLocalShadows") == 0;
    }
    CHECK(localShadows);
    ft_begin();
    f_rtBools[RT_MASTER][BOOL_SETTING_VALUE] = 1; // ray tracing on, with only Reflections (not looked at)
    hook_plane_override(NULL, f_centre);
    CHECK_EQ_INT(f_builds, 2);
    CHECK(strstr(ft_log, LOG_GUN_DEPTH) != NULL);
}

TEST(with_the_ray_tracing_switch_off_only_path_tracing_counts)
{
    // The game keeps the other settings' values while its Ray Tracing switch is off (greyed out), and doesn't use them.
    for (int i = RT_PATH + 1; i <= RT_LIGHTING; i++) {
        ft_begin();
        rt_on(i);
        hook_plane_override(NULL, f_centre);
        CHECK_MSG(f_builds == 2, "%s", i < RT_BOOL_COUNT ? RT_BOOLS[i] : "RayTracedLighting");
    }
    ft_begin();
    rt_on(RT_PATH); // path tracing has a switch of its own
    hook_plane_override(NULL, f_centre);
    CHECK_EQ_INT(f_builds, 0);
    CHECK(strstr(ft_log, "gun: ray tracing is on (RayTracedPathTracing)") != NULL);
}

TEST(the_weapon_follows_the_ray_tracing_settings_as_they_change)
{
    ft_begin();
    hook_plane_override(NULL, f_centre);
    CHECK_EQ_INT(f_builds, 2);
    rt_on(RT_PATH); // path tracing turned on in game
    fake_cameras();
    hook_plane_override(NULL, f_centre);
    fake_cameras();
    hook_plane_override(NULL, f_centre);
    CHECK_EQ_INT(f_builds, 2);
    f_rtBools[RT_PATH][BOOL_SETTING_VALUE] = 0; // and off again
    fake_cameras();
    hook_plane_override(NULL, f_centre);
    CHECK_EQ_INT(f_builds, 4);
    CHECK_EQ_INT(f_rtLookups, 0); // the render threads only read what the handler hook found
    const char *on = strstr(ft_log, "gun: ray tracing is on (RayTracedPathTracing)");
    REQUIRE(strstr(ft_log, LOG_GUN_DEPTH) != NULL && on != NULL);
    CHECK(strstr(on, LOG_GUN_DEPTH) != NULL); // off, on, off again
    CHECK(strstr(on + 10, "gun: ray tracing is on") == NULL); // each change logged once
}

TEST(the_ray_tracing_settings_are_found_when_3d_mode_goes_on)
{
    ft_begin();
    memset((void *)fg.rtVars, 0, sizeof(fg.rtVars));
    fg.rtSearched = 0; // not found yet
    hook_plane_override(NULL, f_centre);
    fake_cameras();
    hook_plane_override(NULL, f_centre);
    CHECK_EQ_INT(f_builds, 0);
    CHECK_EQ_INT(f_rtLookups, 0);
    const char *log = strstr(ft_log, "gun: the ray tracing settings weren't found: the weapon stays flat");
    REQUIRE(log != NULL);
    CHECK(strstr(log + 45, "weren't found") == NULL);
    f_o3dSetsFgOff = 0; // the handler took the 3D-off branch: nothing looked up
    menu_switch(0, 0);
    f_o3dSetsFgOff = 1;
    CHECK_EQ_INT(f_rtLookups, 0);
    menu_switch(0, 0); // 3D Mode on at start-up
    CHECK_EQ_INT(f_rtLookups, RT_BOOL_COUNT);
    menu_switch(0, 1); // and in the menu: found once
    CHECK_EQ_INT(f_rtLookups, RT_BOOL_COUNT);
    fake_cameras();
    hook_plane_override(NULL, f_centre);
    CHECK_EQ_INT(f_builds, 2);
    CHECK(strstr(ft_log, LOG_GUN_DEPTH) != NULL);
}

TEST(without_the_games_lookups_the_weapon_stays_flat)
{
    ft_begin();
    memset((void *)fg.rtVars, 0, sizeof(fg.rtVars));
    fg.rtSearched = 0;
    fg.boolVar = NULL; // the screen effects checks failed
    menu_switch(0, 0);
    hook_plane_override(NULL, f_centre);
    CHECK_EQ_INT(f_rtLookups, 0);
    CHECK_EQ_INT(f_builds, 0);
    ft_begin();
    memset((void *)fg.rtVars, 0, sizeof(fg.rtVars));
    fg.rtSearched = 0;
    fg.var = fake_find_nothing; // RT Lighting not found
    menu_switch(0, 0);
    hook_plane_override(NULL, f_centre);
    CHECK_EQ_INT(f_builds, 0);
    CHECK(strstr(ft_log, "gun: couldn't find the RayTracedLighting setting: the weapon stays flat") != NULL);
    CHECK(fg.rtVars[0] == NULL); // nothing half set
}

TEST(rt_lightings_off_is_found_by_name)
{
    static uint8_t values[4][CSTRING_SIZE];
    static const char *const names[] = { "Psycho", "Off", "Medium", "Ultra" }; // a made-up order
    ft_begin();
    for (int i = 0; i < 4; i++) put_cstring(values[i], names[i]);
    memset((void *)fg.rtVars, 0, sizeof(fg.rtVars));
    fg.rtSearched = 0;
    *(uint8_t **)(f_rtLighting + SETTING_VALUES) = &values[0][0];
    *(uint32_t *)(f_rtLighting + SETTING_VALUES + 0xC) = 4;
    *(int32_t *)(f_rtLighting + SETTING_APPLIED) = 1; // Off
    f_rtBools[RT_MASTER][BOOL_SETTING_VALUE] = 1;
    menu_switch(0, 0);
    CHECK_EQ_INT(fg.rtLightingOff, 1);
    hook_plane_override(NULL, f_centre);
    CHECK_EQ_INT(f_builds, 2);
    *(int32_t *)(f_rtLighting + SETTING_APPLIED) = 0; // Psycho
    fake_cameras();
    hook_plane_override(NULL, f_centre);
    CHECK_EQ_INT(f_builds, 2);
    CHECK(strstr(ft_log, "gun: ray tracing is on (RayTracedLighting)") != NULL);
}

TEST(rt_lighting_without_off_keeps_the_weapon_flat)
{
    ft_begin();
    memset((void *)fg.rtVars, 0, sizeof(fg.rtVars));
    fg.rtSearched = 0;
    *(uint32_t *)(f_rtLighting + SETTING_VALUES + 0xC) = 0; // an empty list
    menu_switch(0, 0);
    hook_plane_override(NULL, f_centre);
    CHECK_EQ_INT(f_builds, 0);
    CHECK(strstr(ft_log, "gun: RayTracedLighting has no Off: the weapon stays flat") != NULL);
    size_t logged = strlen(ft_log);
    menu_switch(0, 0); // the next switch doesn't look (or log) again
    CHECK(strstr(ft_log + logged, "RayTracedLighting") == NULL);
}

TEST(rt_lighting_with_other_values_but_no_off_keeps_the_weapon_flat)
{
    ft_begin();
    memset((void *)fg.rtVars, 0, sizeof(fg.rtVars));
    fg.rtSearched = 0;
    uint8_t *values = *(uint8_t **)(f_rtLighting + SETTING_VALUES);
    put_cstring(values, "None"); // a game update renamed it
    menu_switch(0, 0);
    hook_plane_override(NULL, f_centre);
    CHECK_EQ_INT(f_builds, 0);
    CHECK(strstr(ft_log, "settings: no 'Off' in the list (flags 0x8F, 4 values, 4 read as text)") != NULL);
    CHECK(strstr(ft_log, "gun: RayTracedLighting has no Off: the weapon stays flat") != NULL);
}

TEST(without_eye_cameras_or_sbs_debug_the_settings_arent_read)
{
    ft_begin();
    memset((void *)fg.rtVars, 0, sizeof(fg.rtVars));
    fg.rtSearched = 0;
    set_sbs_debug(0);
    hook_plane_override(NULL, f_centre);
    set_sbs_debug(1);
    f_centre[CAMERA_FLAGS] = 0;
    hook_plane_override(NULL, f_centre);
    CHECK(strstr(ft_log, "gun: the ray tracing settings") == NULL);
}


TEST(with_ray_tracing_on_the_weapon_separation_is_0)
{
    ft_begin();
    fg.sepOrig = fake_weapon_sep;
    CHECK(hook_weapon_sep(NULL) == 0.017f); // ray tracing off: the game's value
    f_rtBools[RT_MASTER][BOOL_SETTING_VALUE] = 1;
    rt_on(2); // Sun Shadows
    CHECK(hook_weapon_sep(NULL) == 0.0f);
    CHECK(hook_weapon_sep(NULL) == 0.0f);
    set_sbs_debug(0); // a real 3D monitor: the game's rule
    CHECK(hook_weapon_sep(NULL) == 0.017f);
    set_sbs_debug(1);
    f_rtBools[2][BOOL_SETTING_VALUE] = 0;
    CHECK(hook_weapon_sep(NULL) == 0.017f);
    const char *on = strstr(ft_log, LOG_GAP_ZERO);
    REQUIRE(on != NULL);
    CHECK(strstr(on + 10, "gun: path tracing or RT Lighting or Shadows on") == NULL); // each change logged once
    CHECK(strstr(ft_log, "gun: the weapon's eye gap follows Weapon Depth again") != NULL);
    memset((void *)fg.rtVars, 0, sizeof(fg.rtVars));
    fg.rtSearched = 0; // settings not found: the weapon is flat, so at screen depth
    CHECK(hook_weapon_sep(NULL) == 0.0f);
}

TEST(the_eye_gap_is_logged_as_a_distance_when_it_changes)
{
    ft_begin();
    fg.gapTenths = 0; // nothing logged yet
    EyePlaces kept;
    memset(&kept, 0, sizeof(kept));
    float *l = (float *)kept.world[0], *r = (float *)kept.world[1];
    r[0] = 0.017f; // 17 mm along x
    log_gun_gap(&kept);
    const char *after = strstr(ft_log, "gun: the weapon's eye cameras are now 17.0 mm apart");
    REQUIRE(after != NULL);
    after += strlen("gun: the weapon's eye cameras are now 17.0 mm apart");
    r[0] = 0.0f, r[1] = 0.017f; // turned 90 degrees: the same gap, nothing logged
    log_gun_gap(&kept);
    l[0] = 0.0001f; // 0.1 mm: under the threshold
    log_gun_gap(&kept);
    CHECK(strstr(after, "eye cameras are now") == NULL);
    r[1] = 0.005f; // Weapon Depth changed, but within a second of the last line
    log_gun_gap(&kept);
    CHECK(strstr(after, "eye cameras are now") == NULL);
    fg.gapTick = GetTickCount() - 1500; // a second and a half later
    log_gun_gap(&kept);
    CHECK(strstr(after, "gun: the weapon's eye cameras are now 5.0 mm apart") != NULL);
}

TEST(the_weapon_separation_thunk_returns_the_hooks_answer)
{
    ft_begin();
    fg.sepOrig = fake_weapon_sep;
    CHECK(bd3d_thunk_weapon_sep(NULL) == 0.017f);
    rt_on(RT_PATH);
    CHECK(bd3d_thunk_weapon_sep(NULL) == 0.0f);
}

// ===================================================================================== screen effects

TEST(cname_is_the_engines_fnv1a_hash)
{
    // The CNames SetFrameGeneration looks up, and one seen as an immediate in the 2.5 exe.
    CHECK(cname("/graphics/presets") == 0x1AF15AB3D7A612E0ull);
    CHECK(cname("FrameGeneration") == 0x1ACE52F474ADA088ull);
    CHECK(cname("MotionBlur") == 0x8F10615A2F8D4192ull);
}

TEST(check_effects_finds_the_games_lookup_and_setters)
{
    ft_begin();
    memset(&fg, 0, sizeof(fg));
    CHECK_EQ_INT(attach_hooks(NULL, &f_hooking, fake_resolve), 1);
    CHECK(fg.boolVar == (BoolVarFn)(void *)f_boolVarCode);
    CHECK(fg.boolSet == (BoolSetFn)(void *)f_boolSetCode);
    CHECK(fg.listSet == (ListSetFn)(void *)f_listSetCode);
    CHECK_EQ_PTR(fg.gameOff[0], &f_effectSlots[0]);
    CHECK_EQ_PTR(fg.gameOff[1], &f_effectSlots[2]);
    CHECK(strstr(ft_log, "effects: checked (the handler's lookup at +0xDF, its effects off at +0x2D2)") != NULL);
}

TEST(the_effects_off_isnt_set_up_when_the_game_code_changed)
{
    static const char *const logs[] = {
        "the settings it turns off aren't looked up where expected",
        "its own effects off isn't there",
        "its effects off comes before the lookup",
        "the list setter call isn't there",
        "its two settings aren't looked up the same way",
        "its two settings aren't turned off the same way",
    };
    for (int k = 0; k < 6; k++) {
        ft_begin();
        memset(&fg, 0, sizeof(fg));
        switch (k) {
        case 0: f_o3d[0xDF + 7] = 0x90; break;
        case 1: f_o3d[0x2D2 + 14] = 0x90; break;
        case 2:
            memset(f_o3d + 0xDF, 0xCC, (size_t)aob_len(AOB_O3D_EFFECT_VARS) + 4);
            put(f_o3d + 0x400, AOB_O3D_EFFECT_VARS);
            break;
        case 3: f_setFg[0x90 + 7] = 0x90; break;
        case 4: put_rel32(f_o3d + 0xDF + aob_len(AOB_O3D_EFFECT_VARS) + 4, f_other); break;
        case 5: put_rel32(f_o3d + 0x2D2 + aob_len(AOB_O3D_EFFECTS_OFF) + 4, f_other); break;
        }
        CHECK_MSG(attach_hooks(NULL, &f_hooking, fake_resolve) == 1, "case %d: frame generation should still attach", k);
        CHECK_MSG(fg.boolVar == NULL && fg.boolSet == NULL && fg.listSet == NULL, "case %d set up", k);
        CHECK_MSG(strstr(ft_log, logs[k]) != NULL, "case %d: no \"%s\" in:\n%s", k, logs[k], ft_log);
        CHECK(strstr(ft_log, "effects: switching 3D Mode on turns off only what the game turns off") != NULL);
    }
}


TEST(a_menu_switch_to_3d_turns_the_effects_off)
{
    ft_begin();
    menu_switch(0, 1);
    REQUIRE_EQ_INT(f_boolSets, EFFECT_COUNT + HUD_REMOVAL_COUNT);
    for (int i = 0; i < HUD_REMOVAL_COUNT; i++) {
        CHECK_MSG(f_boolSetVar[EFFECT_COUNT + i] == f_hud[i], "%s", HUD_REMOVALS[i]);
        CHECK_EQ_INT(f_boolSetValue[EFFECT_COUNT + i], 1); // removed
        CHECK_EQ_INT(f_boolSetMode[EFFECT_COUNT + i], SET_FROM_MENU);
    }
    CHECK(strstr(ft_log, "effects: PostProcessingReduction on (the HUD's visual effects removed") != NULL);
    CHECK(strstr(ft_log, "effects: LensDistortionOverride on (the HUD's lens distortion removed") != NULL);
    for (int i = 0; i < EFFECT_COUNT; i++) {
        CHECK_MSG(f_boolSetVar[i] == f_bools[i], "%s", EFFECTS[i]);
        CHECK_EQ_INT(f_boolSetValue[i], 0);
        CHECK_EQ_INT(f_boolSetMode[i], SET_FROM_MENU);
    }
    CHECK_EQ_INT(f_listSets, 1);
    CHECK_EQ_PTR(f_listSetVar, f_blur);
    CHECK_EQ_INT(f_listSetIndex, 0); // Off
    CHECK_EQ_INT(f_listSetMode, SET_FROM_MENU);
    CHECK(strstr(ft_log, "the game turned off ChromaticAberration and FilmGrain, turning off the rest") != NULL);
    CHECK(strstr(ft_log, "effects: 6 of 6 off (ChromaticAberration, FilmGrain, DepthOfField, LensFlares, Vignette, "
                         "MotionBlur; each can be turned back on)") != NULL);
    CHECK(strstr(ft_log, "isn't /graphics/basic") == NULL);
}

TEST(the_effects_use_the_group_the_game_uses)
{
    ft_begin();
    f_effectSlots[1] = cname("/graphics/other"); // a game update moved them
    menu_switch(0, 1);
    CHECK(strstr(ft_log, "effects: the game's group for its two isn't /graphics/basic") != NULL);
    CHECK_EQ_INT(f_boolSets, HUD_REMOVAL_COUNT); // the fake has the effects in /graphics/basic only
    CHECK_EQ_INT(f_listSets, 0);
    CHECK(strstr(ft_log, "effects: 0 of 6 off (none; each can be turned back on)") != NULL);
}

TEST(the_effects_stay_as_they_are_otherwise)
{
    ft_begin();
    menu_switch(0, 0); // start-up or a display change
    menu_switch(1, 1); // the game's own condition wants [0] clear too
    hook_o3d_changed(NULL);
    f_o3dSetsFgOff = 0; // the handler took the 3D-off branch
    menu_switch(0, 1);
    f_o3dSetsFgOff = 1;
    set_sbs_debug(0); // a real 3D monitor: the game's rule
    menu_switch(0, 1);
    set_sbs_debug(1);
    fg.framegen = 0; // the frame generation checks failed (no SBSDebug var)
    menu_switch(0, 1);
    fg.framegen = 1;
    fg.boolVar = NULL; // the effects checks failed
    menu_switch(0, 1);
    CHECK_EQ_INT(f_boolSets, 0);
    CHECK_EQ_INT(f_listSets, 0);
    CHECK(strstr(ft_log, "effects:") == NULL);
}

TEST(a_setting_that_isnt_found_is_left_as_it_is)
{
    ft_begin();
    f_missingBool = 4; // Vignette
    *(uint32_t *)(f_blur + SETTING_VALUES + 0xC) = 0; // Motion Blur's list empty
    menu_switch(0, 1);
    CHECK_EQ_INT(f_boolSets, EFFECT_COUNT - 1 + HUD_REMOVAL_COUNT);
    CHECK_EQ_INT(f_listSets, 0);
    CHECK(strstr(ft_log, "effects: couldn't find the Vignette setting, left as it is") != NULL);
    CHECK(strstr(ft_log, "effects: couldn't find the Motion Blur setting or its Off, left as it is") != NULL);
    CHECK(strstr(ft_log, "settings: no 'Off' in the list (flags 0x8F, 0 values, 0 read as text)") != NULL);
    CHECK(strstr(ft_log, "effects: 4 of 6 off (ChromaticAberration, FilmGrain, DepthOfField, LensFlares; each can be "
                         "turned back on)") != NULL);
}

TEST(motion_blurs_off_is_found_by_name)
{
    ft_begin();
    static const char *const names[] = { "High", "Low", "Off" }; // another order: the index comes from the name
    for (int i = 0; i < 3; i++) put_cstring(f_blurValues[i], names[i]);
    menu_switch(0, 1);
    CHECK_EQ_INT(f_listSets, 1);
    CHECK_EQ_INT(f_listSetIndex, 2);
}

TEST(a_list_whose_values_arent_text_is_left_as_it_is)
{
    ft_begin();
    static uint8_t notText[3][CSTRING_SIZE];
    memset(notText, 0, sizeof(notText));
    for (int i = 0; i < 3; i++) {
        *(uint64_t *)notText[i] = 0x8F10615A2F8D4192ull + (uint64_t)i; // CName-like values
        *(uint32_t *)(notText[i] + CSTRING_LEN_FLAGS) = 0xFFFFFFFFu;   // no sensible length
    }
    *(uint8_t **)(f_blur + SETTING_VALUES) = &notText[0][0];
    menu_switch(0, 1);
    CHECK_EQ_INT(f_listSets, 0);
    CHECK(strstr(ft_log, "settings: no 'Off' in the list (flags 0x8F, 3 values, 0 read as text; the first one's "
                         "bytes: 92 41 8D 2F 5A 61 10 8F)") != NULL);
    *(uint8_t **)(f_blur + SETTING_VALUES) = NULL; // or no values at all
    menu_switch(0, 1);
    CHECK_EQ_INT(f_listSets, 0);
    CHECK(strstr(ft_log, "3 values, 0 read as text; the first one's bytes: unreadable)") != NULL);
}

TEST(unknown_settings_the_game_turns_off_are_named_so)
{
    ft_begin();
    f_effectSlots[2] = 0x1234;
    menu_switch(0, 1);
    CHECK(strstr(ft_log, "the game turned off ChromaticAberration and a setting this doesn't know") != NULL);
    CHECK_EQ_INT(f_boolSets, EFFECT_COUNT + HUD_REMOVAL_COUNT);
}

// ===================================================================================== the fixed stereo experiment

static uint8_t f_od[OD_SIZE], f_stereoRenderer[RENDERER_ODYSSEY + 8], *f_rendererVar;
static uint8_t f_sepThunk[CAMERA_THUNK_SIZE], f_convThunk[CAMERA_THUNK_SIZE];
static uint8_t f_sepGetter[STEREO_GETTER_SIZE], f_convGetter[STEREO_GETTER_SIZE];
static uint8_t f_update[STEREO_UPDATE_SIZE], f_body[STEREO_BODY_SIZE];
static const char *f_weaponConv[8];

static float fake_camera_sep(void *renderer) { (void)renderer; return 0.05f; }
static float fake_camera_conv(void *renderer) { (void)renderer; return 3.0f; }

#define OD_SET(field, value) (*(float *)(f_od + (field)) = (value))
#define WEAPON_CONV_VALUE (*(float *)((uint8_t *)f_weaponConv + VAR_VALUE))

// Hooks attached by hand, Fixed off, Weapon Depth 1, no fade.
static void stereo_begin(void)
{
    ft_begin();
    memset(&stereo, 0, sizeof(stereo));
    memset(f_od, 0, sizeof(f_od));
    fg.sbsVar = (const uint8_t *)f_sbsVar;
    stereo.sepOrig = fake_camera_sep;
    stereo.convOrig = fake_camera_conv;
    stereo.renderer = &f_rendererVar;
    f_rendererVar = f_stereoRenderer;
    *(uint8_t **)(f_stereoRenderer + RENDERER_ODYSSEY) = f_od;
    stereo.fadeChecked = 1;
    OD_SET(OD_DEPTH, 1.0f); // Immersive
    stereo.sep = 0.065f;
    stereo.conv = 20.0f;
    stereo.weaponDistance = 1.0f;
    OD_SET(OD_WEAPON_BASE, WEAPON_DEPTH_METRES);
    OD_SET(OD_WEAPON_SEP, WEAPON_DEPTH_METRES);
    OD_SET(OD_SEP, 0.05f);
    OD_SET(OD_CONV, 3.0f);
    f_weaponConv[VAR_NAME / 8] = "WeaponConvergenceDistance";
    f_weaponConv[VAR_GROUP / 8] = "Odyssey3D";
    WEAPON_CONV_VALUE = 0.5f;
    bd3d_stereo_tan = 0.7673f;
}

static void put_camera_thunk(uint8_t *thunk, uint8_t *getter, const char *getterAob)
{
    memset(thunk, 0xCC, CAMERA_THUNK_SIZE);
    put(thunk, AOB_CAMERA_THUNK);
    put_rel32(thunk + 7, &f_rendererVar);
    put_rel32(thunk + CAMERA_THUNK_JMP + 5, getter);
    put(getter, getterAob);
}

static void fake_stereo_game(void)
{
    put_camera_thunk(f_sepThunk, f_sepGetter, AOB_SEP_GETTER);
    put_camera_thunk(f_convThunk, f_convGetter, AOB_CONV_GETTER);
    memset(f_update, 0xCC, sizeof(f_update));
    put(f_update, AOB_STEREO_UPDATE);
    memset(f_body, 0xCC, sizeof(f_body));
    put(f_body + 0xC3A, AOB_STEREO_FADE);
}

static uintptr_t stereo_resolve(uint32_t hash)
{
    switch (hash) {
    case HASH_CAMERA_SEP: return (uintptr_t)f_sepThunk;
    case HASH_CAMERA_CONV: return (uintptr_t)f_convThunk;
    case HASH_SEP_GETTER: return (uintptr_t)f_sepGetter;
    case HASH_CONV_GETTER: return (uintptr_t)f_convGetter;
    case HASH_RENDERER: return (uintptr_t)&f_rendererVar;
    case HASH_STEREO_UPDATE: return (uintptr_t)f_update;
    case HASH_STEREO_BODY: return (uintptr_t)f_body;
    case HASH_VAR_WEAPON_CONV: return (uintptr_t)f_weaponConv;
    }
    return 0;
}

static void force_tick(void) { stereo.logTick = (LONG)GetTickCount() - 2000; }

static int near_float(float a, float b) { return a - b < 0.0001f && b - a < 0.0001f; }

TEST(with_fixed_off_the_hooks_return_the_games_values_and_log_them)
{
    stereo_begin();
    force_tick();
    CHECK(hook_camera_sep(NULL) == 0.05f);
    CHECK(hook_camera_conv(NULL) == 3.0f);
    CHECK(strstr(ft_log, "fixed: game sep 50.0 mm") != NULL);
    CHECK(strstr(ft_log, "hfov 75.0") != NULL);
    CHECK(strstr(ft_log, "fixed: returning") == NULL);
    CHECK_EQ_INT(stereo_active(), 0);
}

TEST(the_game_values_are_logged_once_a_second)
{
    stereo_begin();
    force_tick();
    hook_camera_sep(NULL);
    REQUIRE(strstr(ft_log, "fixed: game sep") != NULL);
    ft_log[0] = 0;
    hook_camera_sep(NULL);
    hook_camera_sep(NULL);
    CHECK(ft_log[0] == 0);
    force_tick();
    hook_camera_sep(NULL);
    CHECK(strstr(ft_log, "| 3 reads") != NULL);
}

TEST(with_fixed_on_the_hooks_return_the_fixed_values_side_by_side_and_on_a_3d_monitor)
{
    stereo_begin();
    stereo.fixed = 1;
    CHECK(near_float(hook_camera_sep(NULL), 0.065f));
    CHECK(hook_camera_conv(NULL) == 20.0f);
    CHECK(near_float(bd3d_thunk_camera_sep(NULL), 0.065f));
    CHECK(bd3d_thunk_camera_conv(NULL) == 20.0f);
    ((uint8_t *)f_sbsVar)[VAR_VALUE] = 0; // a 3D monitor's own output: before the weave, the same values
    CHECK(near_float(hook_camera_sep(NULL), 0.065f));
    CHECK(hook_camera_conv(NULL) == 20.0f);
    stereo.fixed = 0;
    CHECK(hook_camera_sep(NULL) == 0.05f);
    CHECK(hook_camera_conv(NULL) == 3.0f);
}

TEST(on_a_3d_monitor_the_weapon_is_the_games_flat_one_so_it_gets_the_slide)
{
    stereo_begin();
    fg.sepOrig = fake_weapon_sep;
    ((uint8_t *)f_sbsVar)[VAR_VALUE] = 0;
    CHECK(hook_weapon_sep(NULL) == 0.017f); // Fixed off: the game's, ray tracing or not
    rt_on(RT_PATH);
    CHECK(hook_weapon_sep(NULL) == 0.017f);
    stereo.fixed = 1;
    CHECK(near_float(hook_weapon_sep(NULL), 0.065f * (1.0f - 20.0f / 1.0f))); // in front of the screen, at 1 m
}

TEST(the_games_fade_while_aiming_is_kept)
{
    stereo_begin();
    stereo.fixed = 1;
    OD_SET(OD_WEAPON_SEP, WEAPON_DEPTH_METRES / 2.0f); // halfway
    CHECK(near_float(hook_camera_sep(NULL), 0.0325f));
    OD_SET(OD_WEAPON_SEP, 0.0f);     // faded out
    CHECK(hook_camera_sep(NULL) == 0.0f);
    CHECK(hook_camera_conv(NULL) == 20.0f);
    OD_SET(OD_WEAPON_BASE, 0.0f);    // Weapon Depth 0: only the game's separation shows it
    OD_SET(OD_SEP, 0.04f);
    CHECK(near_float(hook_camera_sep(NULL), 0.065f));
    OD_SET(OD_SEP, 0.0f);
    CHECK(hook_camera_sep(NULL) == 0.0f);
}

TEST(the_weapon_gets_the_fixed_separation_raster_and_a_slide_when_flat)
{
    stereo_begin();
    fg.sepOrig = fake_weapon_sep;
    CHECK(hook_weapon_sep(NULL) == 0.017f); // Fixed off: the game's
    stereo.fixed = 1;
    CHECK(near_float(hook_weapon_sep(NULL), 0.065f * FIXED_REAL_WEAPON));
    rt_on(RT_PATH);
    CHECK(near_float(hook_weapon_sep(NULL), 0.065f * (1.0f - 20.0f / 1.0f))); // in front of the screen, at 1 m
    OD_SET(OD_WEAPON_SEP, 0.0f); // aiming: flat at the screen, like the world
    CHECK(hook_weapon_sep(NULL) == 0.0f);
    stereo.fixed = 0;
    CHECK(hook_weapon_sep(NULL) == 0.0f); // the game's rule under ray tracing again
}

TEST(the_weapon_depth_slider_scales_the_weapons_parallax)
{
    stereo_begin();
    fg.sepOrig = fake_weapon_sep;
    stereo.fixed = 1;
    OD_SET(OD_WEAPON_BASE, 0.5f * WEAPON_DEPTH_METRES);
    OD_SET(OD_WEAPON_SEP, 0.5f * WEAPON_DEPTH_METRES);
    CHECK(near_float(hook_weapon_sep(NULL), 0.0325f * FIXED_REAL_WEAPON));
    rt_on(RT_PATH);
    CHECK(near_float(hook_weapon_sep(NULL), 0.0325f * (1.0f - 20.0f / 1.0f)));
    OD_SET(OD_WEAPON_BASE, 0.0f); // Weapon Depth 0: at the screen, and the world keeps its separation
    OD_SET(OD_WEAPON_SEP, 0.0f);
    CHECK(hook_weapon_sep(NULL) == 0.0f);
    CHECK(near_float(hook_camera_sep(NULL), 0.065f));
    stereo.fadeChecked = 0; // the slider's field can't be trusted: all of it
    CHECK(near_float(hook_weapon_sep(NULL), 0.065f * (1.0f - 20.0f / 1.0f)));
}

TEST(the_weapon_convergence_follows_while_fixed_and_goes_back)
{
    stereo_begin();
    stereo.weaponConvVar = (uint8_t *)f_weaponConv;
    stereo.fixed = 1;
    force_tick();
    hook_camera_sep(NULL);
    CHECK(WEAPON_CONV_VALUE == 20.0f);
    stereo.conv = 15.0f;
    force_tick();
    hook_camera_sep(NULL);
    CHECK(WEAPON_CONV_VALUE == 15.0f);
    stereo.fixed = 0;
    force_tick();
    hook_camera_sep(NULL);
    CHECK(WEAPON_CONV_VALUE == 0.5f);
    CHECK(strstr(ft_log, "fixed: on:") != NULL);
    CHECK(strstr(ft_log, "fixed: off:") != NULL);
}

static void write_stereo_ini(const wchar_t *path, const char *text)
{
    FILE *f = _wfopen(path, L"wb");
    REQUIRE(f != NULL);
    fputs(text, f);
    fclose(f);
}

// Makes the file look changed: the clock may not have moved since the last write.
static void touch_later(const wchar_t *path, const FILETIME *seen)
{
    HANDLE h = CreateFileW(path, FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    FILETIME later = *seen;
    later.dwLowDateTime += 10000000;
    later.dwHighDateTime += later.dwLowDateTime < 10000000;
    SetFileTime(h, NULL, NULL, &later);
    CloseHandle(h);
}

TEST(the_page_sets_fixed_mode_the_eye_gap_and_the_distance)
{
    stereo_begin();
    wchar_t dir[MAX_PATH], ini[MAX_PATH], mod[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    wcscat(dir, L"bd3d-stereo-mod-test");
    CreateDirectoryW(dir, NULL);
    _snwprintf(ini, MAX_PATH, L"%ls\\Braindance3D-Settings.ini", dir);
    _snwprintf(mod, MAX_PATH, L"%ls\\user.ini", dir);
    DeleteFileW(mod);
    write_stereo_ini(ini, "[Stereo]\r\nWeaponDistance = 2\r\n");
    stereo_settings_load(dir);
    wcscpy(stereo.modIni, mod);
    stereo.iniTime.dwLowDateTime = 0; // read again, with the test's file
    force_tick();
    hook_camera_sep(NULL);
    CHECK_EQ_INT(stereo.fixed, 0);    // nothing applied yet: the same defaults as the page
    CHECK(near_float(stereo.sep, FIXED_SEP_DEFAULT));
    CHECK(near_float(stereo.conv, 12.24745f));
    CHECK(stereo.weaponDistance == 2.0f);
    CHECK(strstr(ft_log, "nothing applied on the page yet") != NULL);
    write_stereo_ini(mod, "[SomeOtherMod]\r\nFixed = true\r\n[BraindanceFixedStereo]\r\nFixed = true\r\n"
                          "EyeGapMm = 80.000000\r\nDisplaySize = 100.000000\r\n");
    force_tick();
    hook_camera_sep(NULL);
    CHECK_EQ_INT(stereo.fixed, 1);
    CHECK(near_float(stereo.sep, 0.08f));
    CHECK(near_float(stereo.conv, SCREEN_LARGEST));
    CHECK(stereo.weaponDistance == 2.0f); // not on the page
    force_tick();
    ft_log[0] = 0;
    hook_camera_sep(NULL);                // nothing changed: not read again
    CHECK(strstr(ft_log, "settings read") == NULL);
    write_stereo_ini(mod, "[BraindanceFixedStereo]\r\nFixed = false\r\nEyeGapMm = 9999\r\nDisplaySize = x\r\n");
    touch_later(mod, &stereo.modIniTime);
    force_tick();
    hook_camera_sep(NULL);
    CHECK_EQ_INT(stereo.fixed, 0);
    CHECK(near_float(stereo.sep, FIXED_SEP_DEFAULT)); // a bad value: the default
    CHECK(near_float(stereo.conv, 12.24745f));
    CHECK(strstr(ft_log, "[BraindanceFixedStereo] EyeGapMm = '9999'") != NULL);
    write_stereo_ini(ini, "[Stereo]\r\nWeaponDistance = x\r\n");
    touch_later(ini, &stereo.iniTime);
    force_tick();
    hook_camera_sep(NULL);
    CHECK(stereo.weaponDistance == FIXED_WEAPON_DEFAULT);
    DeleteFileW(ini);
    DeleteFileW(mod);
    RemoveDirectoryW(dir);
}

TEST(the_page_switches_the_output_between_half_full_and_auto_live)
{
    stereo_begin();
    wchar_t dir[MAX_PATH], mod[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    wcscat(dir, L"bd3d-output-mod-test");
    CreateDirectoryW(dir, NULL);
    _snwprintf(mod, MAX_PATH, L"%ls\\user.ini", dir);
    write_stereo_ini(mod, "[BraindanceFixedStereo]\r\nOutput = HalfSBS\r\n");
    memset(&output, 0, sizeof(output));
    framegen_set_output(OUTPUT_HALF_SBS);   // what the auto-setup chose at start
    framegen_set_output_auto(OUTPUT_SBS);   // and what Auto stands for
    wcscpy(stereo.modIni, mod);
    stereo_read_settings();                 // the first read only notes the value
    CHECK(output.fullSbsAspect == 0.0f);
    CHECK(strstr(ft_log, "output: Mod Settings' Output is now") == NULL);
    write_stereo_ini(mod, "[BraindanceFixedStereo]\r\nOutput = FullSBS\r\n");
    stereo_read_settings();
    CHECK(output.fullSbsAspect == FULL_SBS_FORCED);
    CHECK(strstr(ft_log, "output: Mod Settings' Output is now 'FullSBS': full side by side") != NULL);
    write_stereo_ini(mod, "[BraindanceFixedStereo]\r\nOutput = Auto\r\n");
    stereo_read_settings();
    CHECK(output.fullSbsAspect == FULL_SBS_AUTO);
    ft_log[0] = 0;
    stereo_read_settings();                 // unchanged: nothing logged
    CHECK(strstr(ft_log, "output:") == NULL);
    framegen_set_output_auto(OUTPUT_MONITOR); // Auto stands for a 3D monitor's output: needs a restart
    write_stereo_ini(mod, "[BraindanceFixedStereo]\r\nOutput = HalfSBS\r\n");
    stereo_read_settings();
    CHECK(output.fullSbsAspect == 0.0f);
    write_stereo_ini(mod, "[BraindanceFixedStereo]\r\nOutput = Auto\r\n");
    stereo_read_settings();
    CHECK(output.fullSbsAspect == 0.0f && !output.monitor);
    CHECK(strstr(ft_log, "this waits for a restart") != NULL);
    memset(&output, 0, sizeof(output));
    framegen_set_output(OUTPUT_SBS);
    DeleteFileW(mod);
    RemoveDirectoryW(dir);
}

TEST(the_display_size_covers_v_s_distances)
{
    CHECK(near_float(stereo_distance(0.0f), 30.0f));
    CHECK(near_float(stereo_distance(100.0f), 5.0f));
    CHECK(near_float(stereo_distance(50.0f), 12.24745f)); // the middle of a ratio
}

// ------------------------------------------------- the geometry. The numbers are the values these claims rest on.
// A viewer with eye gap e looks at a screen W wide, D away. A point with parallax p (physical, on the screen) is seen
// where the two sight lines cross: D * e / (e - p). Parallax here is the fraction stereo_parallax gives.

#define TAN_FOV_80 0.8481f // tan(hfov / 2) logged in play at the game's FOV 80
#define NO_DEPTH 1e9f      // as good as infinity

static float seen_at(float eye, float screenDistance, float screenWidth, float parallax)
{
    return screenDistance * eye / (eye - parallax * screenWidth);
}

static int close_to(float a, float b, float tolerance) { return a - b < tolerance && b - a < tolerance; }

// What the hooks really return, with fixed mode on at this eye gap and distance.
static void fixed_at(float sep, float conv)
{
    stereo_begin();
    stereo.fixed = 1;
    stereo.sep = sep;
    stereo.conv = conv;
}

TEST(what_is_at_the_convergence_distance_sits_on_the_screen)
{
    fixed_at(0.065f, 12.0f);
    float sep = hook_camera_sep(NULL), conv = hook_camera_conv(NULL);
    CHECK(stereo_parallax(sep, conv, TAN_FOV_80, 12.0f) == 0.0f);
    CHECK(stereo_parallax(sep, conv, TAN_FOV_80, 3.0f) < 0.0f);  // nearer: in front of the screen
    CHECK(stereo_parallax(sep, conv, TAN_FOV_80, 50.0f) > 0.0f); // farther: behind it
}

TEST(on_a_matched_screen_everything_is_seen_at_its_true_distance)
{
    // The view is as wide at the convergence as the screen, and the convergence is its real distance.
    float eye = 0.065f, distance = 10.0f, width = 2.0f * distance * TAN_FOV_80;
    fixed_at(eye, distance);
    float sep = hook_camera_sep(NULL), conv = hook_camera_conv(NULL);
    float depths[] = { 0.5f, 1.0f, 2.0f, 5.0f, 10.0f, 20.0f, 100.0f, 1000.0f };
    for (int i = 0; i < 8; i++) {
        float seen = seen_at(eye, distance, width, stereo_parallax(sep, conv, TAN_FOV_80, depths[i]));
        CHECK_MSG(close_to(seen / depths[i], 1.0f, 0.001f), "%.2f m is seen at %.3f m", depths[i], seen);
    }
}

TEST(infinity_is_the_eye_gap_when_the_view_is_as_wide_as_the_screen)
{
    float widths[] = { 10.0f, 17.0f, 25.0f, 60.0f };
    for (int i = 0; i < 4; i++) {
        float conv = widths[i] / (2.0f * TAN_FOV_80); // screen width / 1.7 at FOV 80
        fixed_at(0.065f, conv);
        float metres = widths[i] * stereo_parallax(hook_camera_sep(NULL), hook_camera_conv(NULL), TAN_FOV_80, NO_DEPTH);
        CHECK_MSG(close_to(metres, 0.065f, 0.0001f), "%.0f m screen: infinity %.4f m apart", widths[i], metres);
    }
}

TEST(a_screen_wider_than_the_view_needs_the_eyes_to_diverge)
{
    // The table given to V: a 25 m screen at FOV 80.
    struct { float conv, millimetres; } rows[] = { { 30.0f, 32.0f }, { 15.0f, 64.0f }, { 7.5f, 128.0f } };
    for (int i = 0; i < 3; i++) {
        float apart = 25.0f * stereo_parallax(0.065f, rows[i].conv, TAN_FOV_80, NO_DEPTH);
        CHECK_MSG(close_to(1000.0f * apart, rows[i].millimetres, 0.5f), "%.1f m: %.1f mm", rows[i].conv, 1000.0f * apart);
    }
    CHECK(25.0f * stereo_parallax(0.065f, 5.0f, TAN_FOV_80, NO_DEPTH) > 0.065f); // the front row, on that screen
    CHECK(25.0f * stereo_parallax(0.065f, 30.0f, TAN_FOV_80, NO_DEPTH) < 0.065f); // the back row
}

TEST(screen_size_slides_the_pictures_and_keeps_the_depth)
{
    // The depth between two things is the difference of their parallaxes: the same at every Screen size.
    float gap = -1.0f;
    for (float size = 0.0f; size <= 100.0f; size += 25.0f) {
        float conv = stereo_distance(size);
        float here = stereo_parallax(0.065f, conv, TAN_FOV_80, 3.0f) - stereo_parallax(0.065f, conv, TAN_FOV_80, 40.0f);
        if (gap < 0.0f) gap = -here;
        CHECK_MSG(close_to(-here, gap, 0.00001f), "size %.0f: %.5f, not %.5f", size, -here, gap);
    }
    // The slide itself: the same thing moves on the screen.
    CHECK(stereo_parallax(0.065f, stereo_distance(0.0f), TAN_FOV_80, 40.0f) <
          stereo_parallax(0.065f, stereo_distance(100.0f), TAN_FOV_80, 40.0f));
}

TEST(eye_gap_stretches_the_depth_both_ways_around_the_screen)
{
    float conv = 15.0f;
    float nearOne = stereo_parallax(0.065f, conv, TAN_FOV_80, 3.0f), farOne = stereo_parallax(0.065f, conv, TAN_FOV_80, 60.0f);
    float nearMore = stereo_parallax(0.08f, conv, TAN_FOV_80, 3.0f), farMore = stereo_parallax(0.08f, conv, TAN_FOV_80, 60.0f);
    CHECK(close_to(nearMore / nearOne, 0.08f / 0.065f, 0.0001f)); // parallax is in proportion to the eye gap
    CHECK(close_to(farMore / farOne, 0.08f / 0.065f, 0.0001f));
    // Seen on a matched screen: what's in front comes closer, what's behind goes farther (the page's words).
    float width = 2.0f * conv * TAN_FOV_80, eye = 0.065f;
    CHECK(seen_at(eye, conv, width, nearMore) < seen_at(eye, conv, width, nearOne));
    CHECK(seen_at(eye, conv, width, farMore) > seen_at(eye, conv, width, farOne));
}

TEST(too_much_eye_gap_makes_far_things_need_diverging_eyes)
{
    // On a matched screen, sight lines stop crossing once the parallax on the screen passes the viewer's eyes: "behind
    // the screen goes farther" holds only up to there. A negative distance here means they don't cross.
    float conv = 15.0f, width = 2.0f * conv * TAN_FOV_80, eye = 0.065f;
    CHECK(seen_at(eye, conv, width, stereo_parallax(0.13f, conv, TAN_FOV_80, 60.0f)) < 0.0f); // twice the gap, at 60 m
    CHECK(seen_at(eye, conv, width, stereo_parallax(0.13f, conv, TAN_FOV_80, 25.0f)) > 0.0f); // still fine at 25 m
    // On a screen narrower than the view there's that much room: at half the width, twice the gap just reaches infinity.
    CHECK(close_to(0.5f * width * stereo_parallax(0.13f, conv, TAN_FOV_80, NO_DEPTH), eye, 0.0001f));
}

TEST(the_flat_weapon_gets_the_parallax_of_something_at_its_distance)
{
    float distances[] = { 0.7f, 1.0f, 2.0f, 5.0f, 30.0f };
    for (int i = 0; i < 5; i++) {
        fixed_at(0.065f, 15.0f);
        stereo.weaponDistance = distances[i];
        fg.sepOrig = fake_weapon_sep;
        rt_on(RT_PATH);
        float flat = hook_weapon_sep(NULL); // flat: the slide is the whole of its parallax, sep / (2 * conv * tan)
        float slide = flat / (2.0f * 15.0f * TAN_FOV_80);
        float wanted = stereo_parallax(0.065f, 15.0f, TAN_FOV_80, distances[i]);
        CHECK_MSG(close_to(slide, wanted, 0.00001f), "%.1f m: %.5f, not %.5f", distances[i], slide, wanted);
    }
}

TEST(the_flat_weapon_at_the_screen_distance_doesnt_move)
{
    fixed_at(0.065f, 15.0f);
    stereo.weaponDistance = 15.0f;
    fg.sepOrig = fake_weapon_sep;
    rt_on(RT_PATH);
    CHECK(close_to(hook_weapon_sep(NULL), 0.0f, 0.00001f));
}

TEST(weapon_depth_moves_the_flat_weapon_from_the_screen_to_its_distance)
{
    float sep[5];
    for (int i = 0; i <= 4; i++) {
        fixed_at(0.065f, 15.0f);
        fg.sepOrig = fake_weapon_sep;
        rt_on(RT_PATH);
        float depth = (float)i / 4.0f;
        OD_SET(OD_WEAPON_BASE, depth * WEAPON_DEPTH_METRES);
        OD_SET(OD_WEAPON_SEP, depth * WEAPON_DEPTH_METRES);
        sep[i] = hook_weapon_sep(NULL);
    }
    CHECK(sep[0] == 0.0f);
    CHECK(close_to(sep[4], 0.065f * (1.0f - 15.0f / 1.0f), 0.0001f)); // all of it at 1
    for (int i = 1; i < 4; i++) CHECK(close_to(sep[i], sep[4] * (float)i / 4.0f, 0.0001f)); // in proportion between
}

TEST(the_depth_setting_scales_the_ipd_with_immersive_at_true_scale)
{
    // The strengths in the game's preset table, and Depth 1.0.
    struct { float s, millimetres; } presets[] = { { 0.4286f, 27.9f }, { 0.7143f, 46.4f }, { 1.0f, 65.0f },
                                                   { 1.6667f, 108.3f }, { 2.0f, 130.0f } };
    for (int i = 0; i < 5; i++) {
        fixed_at(0.065f, 15.0f);
        OD_SET(OD_DEPTH, presets[i].s);
        float sep = 1000.0f * hook_camera_sep(NULL);
        CHECK_MSG(close_to(sep, presets[i].millimetres, 0.05f), "strength %.4f: %.1f mm", presets[i].s, sep);
    }
}

TEST(depth_changes_the_weapon_with_the_world_and_keeps_the_ipd)
{
    fixed_at(0.065f, 15.0f);
    fg.sepOrig = fake_weapon_sep;
    OD_SET(OD_DEPTH, 0.5f);
    CHECK(near_float(hook_weapon_sep(NULL), 0.0325f * FIXED_REAL_WEAPON));
    CHECK(stereo.sep == 0.065f);
    OD_SET(OD_DEPTH, 0.0f);
    CHECK(hook_camera_sep(NULL) == 0.0f);
    OD_SET(OD_DEPTH, 9.0f); // nonsense stays in the slider's range
    CHECK(near_float(hook_camera_sep(NULL), 0.13f));
    stereo.fadeChecked = 0; // the fields can't be trusted: the IPD as it is
    CHECK(near_float(hook_camera_sep(NULL), 0.065f));
}

TEST(immersive_at_fov_100_and_50_percent_is_true_on_a_screen_filling_the_quest_3)
{
    // The setup V tests: the game's FOV 100 logs as tan(100.6 / 2), and a flat 110 degree screen 10 m away.
    float tan2 = 1.2045f, width = 2.0f * 10.0f * 1.4281f, conv = stereo_distance(50.0f);
    float apart = width * stereo_parallax(0.065f, conv, tan2, NO_DEPTH);
    CHECK_MSG(close_to(1000.0f * apart, 63.0f, 1.0f), "infinity %.1f mm apart", 1000.0f * apart);
}

TEST(the_real_weapon_gets_about_10_mm_at_immersive)
{
    fixed_at(0.065f, 15.0f);
    fg.sepOrig = fake_weapon_sep;
    OD_SET(OD_WEAPON_BASE, 0.3f * WEAPON_DEPTH_METRES);
    OD_SET(OD_WEAPON_SEP, 0.3f * WEAPON_DEPTH_METRES);
    CHECK(close_to(1000.0f * hook_weapon_sep(NULL), 9.75f, 0.05f));
}

TEST(the_parallax_is_0_when_nothing_is_known)
{
    CHECK(stereo_parallax(0.065f, 15.0f, 0.0f, 3.0f) == 0.0f); // no field of view yet
    CHECK(stereo_parallax(0.065f, 15.0f, TAN_FOV_80, 0.0f) == 0.0f); // no depth yet
}

TEST(what_the_log_shows_for_fixed_mode_is_right)
{
    fixed_at(0.065f, 15.0f);
    bd3d_stereo_tan = 0.8481f;
    OD_SET(OD_NEAR, 3.0f);
    OD_SET(OD_FAR, 60.0f);
    force_tick();
    hook_camera_sep(NULL);
    // 0.065 * (1 - 15 / 3) / (2 * 15 * 0.8481) = -1.02%, at 60 m 0.19%, at infinity 0.26%, 25.44 m wide
    CHECK(strstr(ft_log, "parallax near -1.02% far 0.19% infinity 0.26% | image 25.44 m wide") != NULL);
}

TEST(the_mod_settings_file_is_three_levels_up)
{
    stereo_begin();
    stereo_settings_load(L"Z:\\game\\bin\\x64\\Braindance3D");
    CHECK(wcscmp(stereo.modIni, L"Z:\\game\\bin\\x64\\Braindance3D\\..\\..\\..\\red4ext\\plugins\\mod_settings\\user.ini") == 0);
}

TEST(ctrl_f8_turns_fixed_over_once_a_press)
{
    stereo_begin();
    stereo_key(1);
    CHECK_EQ_INT(stereo.fixed, 1);
    CHECK(strstr(ft_log, "fixed: Ctrl+F8: Fixed = on") != NULL);
    stereo_key(1); // held
    CHECK_EQ_INT(stereo.fixed, 1);
    stereo_key(0);
    CHECK_EQ_INT(stereo.fixed, 1);
    stereo_key(1);
    CHECK_EQ_INT(stereo.fixed, 0);
    CHECK(strstr(ft_log, "fixed: Ctrl+F8: Fixed = off") != NULL);
}

TEST(ctrl_f8_shows_at_once)
{
    stereo_begin();
    stereo.weaponConvVar = (uint8_t *)f_weaponConv;
    hook_camera_sep(NULL); // the once-a-second work is done for now
    stereo_key(1);
    CHECK(near_float(hook_camera_sep(NULL), 0.065f));
    CHECK(WEAPON_CONV_VALUE == 20.0f);
    CHECK(strstr(ft_log, "fixed: on:") != NULL);
}

TEST(the_keys_are_looked_at_about_30_times_a_second)
{
    stereo_begin();
    stereo.keyTick = (LONG)GetTickCount();
    LONG tick = stereo.keyTick;
    stereo_hotkey();
    CHECK_EQ_INT(stereo.keyTick, tick);
    stereo.keyTick = tick - 100;
    stereo_hotkey();
    CHECK(stereo.keyTick != tick - 100);
}

TEST(without_the_settings_file_fixed_stays_off)
{
    stereo_begin();
    stereo_settings_load(L"Z:\\no\\such\\folder");
    CHECK_EQ_INT(stereo.fixed, 0);
    CHECK(near_float(stereo.sep, FIXED_SEP_DEFAULT)); // Ctrl+F8 still has sane values to work with
    CHECK(near_float(stereo.conv, 12.24745f));
    CHECK(stereo.weaponDistance == FIXED_WEAPON_DEFAULT);
    stereo_key(1);
    CHECK(near_float(hook_camera_conv(NULL), 12.24745f));
}

TEST(a_thread_in_the_tick_keeps_others_out)
{
    stereo_begin();
    stereo.busy = 1;
    force_tick();
    hook_camera_sep(NULL);
    CHECK(strstr(ft_log, "fixed: game sep") == NULL);
    CHECK_EQ_INT(stereo.busy, 1);
    stereo.busy = 0;
    force_tick();
    hook_camera_sep(NULL);
    CHECK(strstr(ft_log, "fixed: game sep") != NULL);
    CHECK_EQ_INT(stereo.busy, 0);
}

TEST(a_depth_field_that_isnt_a_number_counts_as_1)
{
    fixed_at(0.065f, 15.0f);
    *(uint32_t *)(f_od + OD_DEPTH) = 0x7FC00000u;
    CHECK(near_float(hook_camera_sep(NULL), 0.065f));
}

TEST(a_detach_that_fails_keeps_the_separation_hook_working)
{
    stereo_begin();
    memset(&stereo, 0, sizeof(stereo));
    fake_stereo_game();
    f_attachFails = 2;
    R4eHooking stuck = { fake_attach, fake_detach_fails };
    CHECK_EQ_INT(attach_stereo(NULL, &stuck, stereo_resolve), 0);
    CHECK(stereo.sepOrig != NULL && stereo.convOrig == NULL && stereo.renderer != NULL);
    stereo.fixed = 1;
    CHECK_EQ_INT(stereo_active(), 0); // and it never answers fixed values
}

TEST(the_camera_hooks_attach_after_their_checks)
{
    stereo_begin();
    memset(&stereo, 0, sizeof(stereo));
    fake_stereo_game();
    CHECK_EQ_INT(attach_stereo(NULL, &f_hooking, stereo_resolve), 1);
    CHECK_EQ_INT(f_attached, 3);
    CHECK_EQ_INT(stereo.fadeChecked, 1);
    CHECK_EQ_PTR(stereo.weaponConvVar, (uint8_t *)f_weaponConv);
    CHECK_EQ_PTR(stereo.renderer, &f_rendererVar);
    CHECK(strstr(ft_log, "fixed: stereo update hooked") != NULL);
}

TEST(a_changed_thunk_or_getter_attaches_nothing)
{
    for (int k = 0; k < 4; k++) {
        stereo_begin();
        memset(&stereo, 0, sizeof(stereo));
        fake_stereo_game();
        switch (k) {
        case 0: f_sepThunk[0] = 0x90; break;
        case 1: f_convGetter[22] = 0x90; break;
        case 2: put_rel32(f_convThunk + 7, f_od); break;                       // another global
        case 3: put_rel32(f_sepThunk + CAMERA_THUNK_JMP + 5, f_convGetter); break; // another getter
        }
        CHECK_MSG(attach_stereo(NULL, &f_hooking, stereo_resolve) == 0, "case %d attached", k);
        CHECK_EQ_INT(f_attached, 0);
        CHECK(stereo.sepOrig == NULL);
        CHECK(strstr(ft_log, "not hooked, stereo stays as the game sets it") != NULL);
    }
}

TEST(a_failed_second_attach_detaches_the_first)
{
    stereo_begin();
    memset(&stereo, 0, sizeof(stereo));
    fake_stereo_game();
    f_attachFails = 2;
    CHECK_EQ_INT(attach_stereo(NULL, &f_hooking, stereo_resolve), 0);
    CHECK_EQ_INT(f_detached, 1);
    CHECK(stereo.sepOrig == NULL && stereo.convOrig == NULL);
}

TEST(the_extras_are_lost_one_at_a_time)
{
    stereo_begin();
    memset(&stereo, 0, sizeof(stereo));
    fake_stereo_game();
    f_update[0] = 0x90;
    f_body[0xC3A] = 0x90;
    f_weaponConv[VAR_NAME / 8] = "SomethingElse";
    CHECK_EQ_INT(attach_stereo(NULL, &f_hooking, stereo_resolve), 1);
    CHECK_EQ_INT(f_attached, 2);
    CHECK_EQ_INT(stereo.fadeChecked, 0);
    CHECK(stereo.weaponConvVar == NULL);
    CHECK(strstr(ft_log, "no field of view in the log") != NULL);
}

// Called the way the game does: the stub notes the tangent from the stack and jumps on, every register as it was.
extern void bd3d_stub_test_call(float tan2);
__asm__(".text\n.globl bd3d_stub_test_call\nbd3d_stub_test_call:\n"
        "sub $0x48, %rsp\nmovss %xmm0, 0x30(%rsp)\nmov $0x1234, %rax\ncall bd3d_stub_stereo_update\nadd $0x48, %rsp\nret\n");
static volatile uint64_t f_rax;
__asm__(".text\nbd3d_fake_update:\nmov %rax, f_rax(%rip)\nret\n");
extern char bd3d_fake_update[];

TEST(the_stub_notes_the_tangent_and_goes_on)
{
    stereo_begin();
    bd3d_stereo_tan = 0.0f;
    bd3d_stereo_update_orig = bd3d_fake_update;
    bd3d_stub_test_call(0.75f);
    CHECK(bd3d_stereo_tan == 0.75f);
    CHECK(f_rax == 0x1234);
}

// ===================================================================================== full side by side

// The camera build as the 2.5 exe has it (f_buildCode).
static void fake_full_game(void)
{
    memset(f_buildCode, 0xCC, sizeof(f_buildCode));
    put(f_buildCode, AOB_CAMERA_BUILD);
    put(f_buildCode + 587, AOB_CAMERA_EYE);
    put(f_buildCode + 708, AOB_CAMERA_EYE_ASPECT);
}

static uintptr_t full_resolve(uint32_t hash)
{
    return hash == HASH_CAMERA_BUILD ? (uintptr_t)f_buildCode : fake_resolve(hash);
}

// The fake original: what the game's camera build was handed.
static float f_builtAspect, f_builtFov;
static int f_builds;

static int64_t fake_build(uint8_t *camera)
{
    f_builds++;
    if (!camera) return 7;
    f_builtAspect = *(float *)(camera + CAMERA_ASPECT);
    f_builtFov = *(float *)(camera + CAMERA_FOV);
    return 7;
}

// A full SBS session: Auto output, the group checked (not attached: the original is the fake above), SBSDebug on.
static void fs_begin(void)
{
    ft_begin();
    memset(&full, 0, sizeof(full));
    fake_full_game();
    framegen_set_output(OUTPUT_SBS);
    fg.sbsVar = (const uint8_t *)f_sbsVar;
    fg.cameraBuild = (CameraBuildFn)(void *)f_buildCode; // the plane rebuild calls the same camera build
    uint8_t *build;
    CHECK_EQ_INT(check_full_sbs(full_resolve, &build), 1);
    CHECK_EQ_PTR(build, f_buildCode);
    full.buildOrig = fake_build;
    f_builds = 0;
    f_builtAspect = f_builtFov = 0.0f;
}

// An eye camera (kind 1 left, 2 right) or a centre camera with eyes (kind 0) of a window with this aspect.
static uint8_t f_camera[0x400];
static uint8_t *camera_of(int kind, float aspect, float fov)
{
    memset(f_camera, 0, sizeof(f_camera));
    f_camera[CAMERA_FLAGS] = kind ? CAMERA_IS_EYE : CAMERA_HAS_EYES;
    f_camera[CAMERA_EYE_KIND] = (uint8_t)kind;
    *(float *)(f_camera + CAMERA_ASPECT) = aspect;
    *(float *)(f_camera + CAMERA_FOV) = fov;
    return f_camera;
}

TEST(the_output_sets_the_full_sbs_aspect)
{
    framegen_set_output(OUTPUT_SBS);
    CHECK(output.fullSbsAspect == FULL_SBS_AUTO && !output.monitor);
    framegen_set_output(OUTPUT_FULL_SBS);
    CHECK(output.fullSbsAspect == FULL_SBS_FORCED && !output.monitor);
    framegen_set_output(OUTPUT_HALF_SBS);
    CHECK(output.fullSbsAspect == 0.0f && !output.monitor);
    framegen_set_output(OUTPUT_MONITOR);
    CHECK(output.fullSbsAspect == 0.0f && output.monitor);
}

TEST(check_full_sbs_finds_the_camera_build)
{
    fs_begin();
    CHECK(strstr(ft_log, "fullsbs: resolved camera build") != NULL);
    CHECK(strstr(ft_log, "not hooked") == NULL);
}

TEST(full_sbs_isnt_hooked_when_the_game_code_changed)
{
    static const char *const logs[] = {
        "the SBSDebug var wasn't found",
        "the camera build: start doesn't match",
        "the camera build: the eye branch isn't there",
        "the eye's aspect isn't read where expected",
        "the camera build isn't the one the plane rebuild calls",
        "the camera build didn't resolve into the game exe",
    };
    for (int c = 0; c < (int)(sizeof(logs) / sizeof(logs[0])); c++) {
        fs_begin();
        ft_log[0] = 0;
        ResolveFn resolve = full_resolve;
        switch (c) {
        case 0: fg.sbsVar = NULL; break;
        case 1: f_buildCode[0] = 0x90; break;
        case 2: f_buildCode[587] = 0x90; break;
        case 3: f_buildCode[708] = 0x90; break;
        case 4: fg.cameraBuild = (CameraBuildFn)(void *)f_rebuild; break;
        case 5: resolve = fake_resolve; break; // the hash doesn't resolve
        }
        uint8_t *build;
        CHECK_MSG(check_full_sbs(resolve, &build) == 0, "case %d", c);
        CHECK_MSG(strstr(ft_log, logs[c]) != NULL, "case %d: %s", c, ft_log);
        CHECK_MSG(strstr(ft_log, "not hooked, side by side stays half SBS in any window") != NULL, "case %d", c);
    }
}

TEST(full_sbs_attaches_the_camera_build_or_nothing)
{
    fs_begin();
    memset(&full, 0, sizeof(full));
    CHECK_EQ_INT(attach_full_sbs(NULL, &f_hooking, full_resolve), 1);
    CHECK_EQ_INT(f_attached, 1);
    CHECK(full.buildOrig == (CameraBuildFn)(void *)f_buildCode);
    CHECK(strstr(ft_log, "fullsbs: camera build hooked; side by side is full SBS in a window at least 3 times") != NULL);
    fs_begin();
    memset(&full, 0, sizeof(full));
    f_attachFails = 1;
    CHECK_EQ_INT(attach_full_sbs(NULL, &f_hooking, full_resolve), 0);
    CHECK(!full.buildOrig);
    CHECK(!framegen_full_sbs(3840, 1080));
    CHECK(strstr(ft_log, "fullsbs: couldn't hook the camera build") != NULL);
}

TEST(full_sbs_is_hooked_for_half_sbs_but_not_a_3d_monitor)
{
    fs_begin();
    memset(&full, 0, sizeof(full));
    framegen_set_output(OUTPUT_HALF_SBS);
    CHECK_EQ_INT(attach_full_sbs(NULL, &f_hooking, full_resolve), 1);
    CHECK(strstr(ft_log, "fullsbs: camera build hooked; side by side is half SBS until Mod Settings' Output changes") != NULL);
    CHECK(!framegen_full_sbs(3840, 1080));
    fs_begin();
    memset(&full, 0, sizeof(full));
    framegen_set_output(OUTPUT_MONITOR);
    CHECK_EQ_INT(attach_full_sbs(NULL, &f_hooking, full_resolve), 0);
    CHECK_EQ_INT(f_attached, 0);
    CHECK(strstr(ft_log, "fullsbs: not hooked: the output is a 3D monitor's own") != NULL);
    framegen_set_output(OUTPUT_SBS);
}

TEST(full_sbs_window_needs_the_output_sbsdebug_and_the_width)
{
    fs_begin();
    CHECK(full_sbs_window(3840, 1080));                   // 3.56: Auto from 3
    CHECK(full_sbs_window(5120, 1440));
    CHECK(!full_sbs_window(3840, 2160));                  // 16:9: half SBS
    CHECK(!full_sbs_window(2560, 1080));                  // 21:9 ultrawide: half SBS under Auto
    CHECK(!full_sbs_window(3840, 0));
    CHECK(!full_sbs_window(10000, 1000));                 // wider than two eyes can be
    framegen_set_output(OUTPUT_FULL_SBS);
    CHECK(full_sbs_window(2560, 1080));                   // forced: from 2
    CHECK(!full_sbs_window(1920, 1080));                  // glasses in 2D mode: half SBS
    ((uint8_t *)f_sbsVar)[VAR_VALUE] = 0;
    CHECK(!full_sbs_window(3840, 1080));                  // SBSDebug off (a 3D monitor's output)
    ((uint8_t *)f_sbsVar)[VAR_VALUE] = 1;
    framegen_set_output(OUTPUT_HALF_SBS);
    CHECK(!full_sbs_window(3840, 1080));
    CHECK(!framegen_full_sbs(3840, 1080));
    framegen_set_output(OUTPUT_SBS);
    CHECK(framegen_full_sbs(3840, 1080));
    CHECK(!framegen_full_sbs(3840, 2160));
}

// A camera of the main view carries the view's size.
static void view_size(uint8_t *camera, int32_t width, int32_t height)
{
    ((int32_t *)(camera + CAMERA_VIEW_SIZE))[0] = width;
    ((int32_t *)(camera + CAMERA_VIEW_SIZE))[1] = height;
}

TEST(the_cameras_of_a_full_sbs_window_are_built_for_one_eye_and_stay_so)
{
    fs_begin();
    for (int kind = 0; kind <= 2; kind++) {
        uint8_t *camera = camera_of(kind, 3840.0f / 1080.0f, 60.0f);
        CHECK(hook_camera_build(camera) == 7);
        CHECK_NEAR(f_builtAspect, 1920.0f / 1080.0f, 1e-5);
        CHECK(f_builtFov == 60.0f); // the vertical field of view is the window's
        CHECK_NEAR(*(float *)(camera + CAMERA_ASPECT), 1920.0f / 1080.0f, 1e-5); // left halved for the frame
        CHECK(*(float *)(camera + CAMERA_FOV) == 60.0f);
    }
    CHECK_EQ_INT(f_builds, 3);
    CHECK(strstr(ft_log, "fullsbs: first centre camera built for one eye of the window (aspect 3.5556 -> 1.7778, "
                         "field of view 60.00 kept)") != NULL);
    CHECK(strstr(ft_log, "fullsbs: first left eye camera built for one eye of the window (aspect 3.5556 -> 1.7778, "
                         "field of view 60.00 kept)") != NULL);
    CHECK(strstr(ft_log, "fullsbs: centre camera: field of view 60.00") != NULL);
    hook_camera_build(camera_of(2, 3840.0f / 1080.0f, 60.0f)); // each logged once
    CHECK(strstr(ft_log, "right eye camera built") == NULL);
}

TEST(a_copy_of_a_halved_camera_isnt_halved_again)
{
    fs_begin();
    framegen_set_output(OUTPUT_FULL_SBS); // from 2:1, so a 6:1 window halved (3:1) would still count as full SBS
    uint8_t *camera = camera_of(0, 6.0f, 60.0f);
    view_size(camera, 6480, 1080);
    hook_camera_build(camera);
    CHECK_NEAR(f_builtAspect, 3.0f, 1e-5);
    CHECK(strstr(ft_log, "fullsbs: the 3D view renders at 6480x1080 (aspect 6.0000): the window's shape") != NULL);
    hook_camera_build(camera); // the game builds the copy again
    CHECK_NEAR(f_builtAspect, 3.0f, 1e-5);
    CHECK_NEAR(*(float *)(camera + CAMERA_ASPECT), 3.0f, 1e-5);
    uint8_t *eye = camera_of(1, 3.0f, 60.0f); // an eye cloned from the halved centre, no view size of its own
    hook_camera_build(eye);
    CHECK_NEAR(f_builtAspect, 3.0f, 1e-5);
    CHECK(strstr(ft_log, "kept the window's aspect") == NULL);
}

TEST(other_cameras_and_half_sbs_cameras_are_built_as_the_game_has_them)
{
    fs_begin();
    hook_camera_build(camera_of(2, 16.0f / 9.0f, 60.0f)); // a 16:9 window: half SBS
    CHECK(f_builtAspect == 16.0f / 9.0f && f_builtFov == 60.0f);
    CHECK(strstr(ft_log, "fullsbs: an eye camera kept the window's aspect 1.7778: half SBS") != NULL);
    hook_camera_build(camera_of(0, 16.0f / 9.0f, 60.0f));
    CHECK(f_builtAspect == 16.0f / 9.0f);
    uint8_t *odd = camera_of(3, 3840.0f / 1080.0f, 60.0f); // not an eye kind the game uses
    hook_camera_build(odd);
    CHECK(f_builtAspect == 3840.0f / 1080.0f);
    uint8_t *plain = camera_of(0, 3840.0f / 1080.0f, 60.0f); // a camera without eyes (2D, or not the 3D frame's)
    plain[CAMERA_FLAGS] = 0;
    hook_camera_build(plain);
    CHECK(f_builtAspect == 3840.0f / 1080.0f);
    ((uint8_t *)f_sbsVar)[VAR_VALUE] = 0; // SBSDebug off
    hook_camera_build(camera_of(1, 3840.0f / 1080.0f, 60.0f));
    CHECK(f_builtAspect == 3840.0f / 1080.0f);
    hook_camera_build(camera_of(0, 3840.0f / 1080.0f, 60.0f));
    CHECK(f_builtAspect == 3840.0f / 1080.0f);
    ((uint8_t *)f_sbsVar)[VAR_VALUE] = 1;
    CHECK(hook_camera_build(NULL) == 7);
}

TEST(full_sbs_thunk_has_unwind_info)
{
    DWORD64 base = 0;
    CHECK(RtlLookupFunctionEntry((DWORD64)(uintptr_t)(void *)bd3d_thunk_camera_build, &base, NULL) != NULL);
}


// ===================================================================================== loading screens

// ink's layer tick (start only) and its classes: a fake GetNativeType in slot 0 of each fake vtable, returning a fake
// class (name and parent at the game's offsets).
static uint8_t f_tickCode[LAYER_TICK_SIZE];
static _Alignas(16) uint8_t f_clsLayer[0x40], f_clsLoading[0x40], f_clsHud[0x40], f_clsOdd[0x40], f_clsMenu[0x40];
static const uint8_t *fake_native_menu(const void *o) { (void)o; return f_clsMenu; }
static void *f_vtMenu[4] = { (void *)fake_native_menu };
static _Alignas(16) uint8_t f_layerMenu[0x200];
static const uint8_t *fake_native_loading(const void *o) { (void)o; return f_clsLoading; }
static const uint8_t *fake_native_hud(const void *o) { (void)o; return f_clsHud; }
static const uint8_t *fake_native_odd(const void *o) { (void)o; return f_clsOdd; }
static void *f_vtLoading[4] = { (void *)fake_native_loading }, *f_vtHud[40] = { (void *)fake_native_hud },
            *f_vtOdd[4] = { (void *)fake_native_odd };
static _Alignas(16) uint8_t f_layerLoading[0x200], f_layerHud[0x200], f_layerOdd[0x200];
static int f_ticks;
static int64_t fake_tick(uint8_t *layer, const LayerTick *tick, void *jobs) { (void)layer; (void)tick; (void)jobs; f_ticks++; return 7; }

static void set_class(uint8_t *cls, const char *name, const uint8_t *parent)
{
    memset(cls, 0, 0x40);
    *(uint64_t *)(cls + CLASS_NAME) = cname(name);
    *(const uint8_t **)(cls + CLASS_PARENT) = parent;
}

static uintptr_t loading_resolve(uint32_t hash) { return hash == HASH_LAYER_TICK ? (uintptr_t)f_tickCode : fake_resolve(hash); }

// A side-by-side session with the loading group checked (the original is the fake above), a 32:9 window at frame 100.
static void ld_begin(void)
{
    ft_begin();
    memset(&loading, 0, sizeof(loading));
    InitializeSRWLock(&loading.lock);
    memset(f_tickCode, 0xCC, sizeof(f_tickCode));
    put(f_tickCode, AOB_LAYER_TICK);
    fg.sbsVar = (const uint8_t *)f_sbsVar;
    set_sbs_debug(1);
    set_class(f_clsLayer, "inkLayer", NULL);
    set_class(f_clsLoading, "inkLoadingLayer", f_clsLayer);
    set_class(f_clsHud, "inkHUDLayer", f_clsLayer);
    set_class(f_clsOdd, "somethingElse", NULL);
    set_class(f_clsMenu, "inkMenuLayer", f_clsLayer);
    *(void ***)f_layerMenu = f_vtMenu;
    *(void ***)f_layerLoading = f_vtLoading;
    *(void ***)f_layerHud = f_vtHud;
    *(void ***)f_layerOdd = f_vtOdd;
    uint8_t *tick;
    CHECK_EQ_INT(check_loading(loading_resolve, &tick), 1);
    CHECK_EQ_PTR(tick, f_tickCode);
    loading.tickOrig = fake_tick;
    f_ticks = 0;
    f_gameFrame = 100;
    f_winW = 5120;
    f_winH = 1440;
}

static void tick_layer(uint8_t *layer, int active)
{
    layer[LAYER_ACTIVE] = (uint8_t)active;
    CHECK_EQ_INT((int)hook_layer_tick(layer, NULL, NULL), 7);
}

static uint64_t stereo_bits(void) { return FEATURE_BIT(FEATURE_STEREO) | FEATURE_BIT(FEATURE_STEREO_TOO); }

TEST(check_loading_finds_the_layer_tick_or_says_why_not)
{
    ld_begin();
    f_tickCode[1] = 0x54; // a game update changed the start
    uint8_t *tick;
    CHECK_EQ_INT(check_loading(loading_resolve, &tick), 0);
    CHECK(strstr(ft_log, "loading: the layer tick: start doesn't match (game update?): not hooked") != NULL);
    ld_begin();
    fg.flagOrig = NULL;
    CHECK_EQ_INT(check_loading(loading_resolve, &tick), 0);
    CHECK(strstr(ft_log, "loading: FlagCompute isn't hooked") != NULL);
}

TEST(loading_isnt_hooked_for_a_3d_monitor)
{
    ld_begin();
    framegen_set_output(OUTPUT_MONITOR);
    CHECK_EQ_INT(attach_loading(NULL, &f_hooking, loading_resolve), 0);
    CHECK_EQ_INT(f_attached, 0);
}

TEST(the_layer_tick_finds_the_loading_layer_by_its_class)
{
    ld_begin();
    CHECK_EQ_INT(layer_kind(f_layerLoading), LAYER_LOADING);
    CHECK_EQ_INT(layer_kind(f_layerMenu), LAYER_OTHER);
    CHECK_EQ_INT(layer_kind(f_layerHud), LAYER_PER_EYE);
    CHECK_EQ_INT(layer_kind(f_layerOdd), LAYER_UNKNOWN);
    CHECK(strstr(ft_log, "loading: found the loading layer") != NULL);
    CHECK(strstr(ft_log, "hud: found a layer drawn once per eye") != NULL);
    CHECK(strstr(ft_log, "doesn't read as one of ink's") != NULL);
    CHECK_EQ_INT(loading.count, 4);
    CHECK_EQ_INT(layer_kind(f_layerLoading), LAYER_LOADING); // remembered, not asked again
    CHECK_EQ_INT(loading.count, 4);
    // A layer class two steps under inkLayer counts as ink's too, but isn't the loading layer.
    set_class(f_clsMenu, "inkMenuLayer", f_clsLoading);
    memset(&loading, 0, sizeof(loading));
    InitializeSRWLock(&loading.lock);
    CHECK_EQ_INT(layer_kind(f_layerMenu), LAYER_OTHER);
    // Only the class itself makes a layer per eye or the loading layer, not a parent.
    set_class(f_clsMenu, "inkMenuLayer", f_clsHud);
    memset(&loading, 0, sizeof(loading));
    InitializeSRWLock(&loading.lock);
    CHECK_EQ_INT(layer_kind(f_layerMenu), LAYER_OTHER);
}

TEST(a_loading_screen_up_in_a_wide_window_is_drawn_flat)
{
    ld_begin();
    f_flagsAfterOrig[1] = stereo_bits() | FEATURE_BIT(FEATURE_DLSSG);
    CHECK_EQ_INT(framegen_loading_flat(), 0); // not ticked yet
    CHECK(run_flags() & FEATURE_BIT(FEATURE_STEREO));
    tick_layer(f_layerLoading, 1);
    CHECK_EQ_INT(f_ticks, 1);
    CHECK(strstr(ft_log, "loading: the loading screen is up") != NULL);
    CHECK_EQ_INT(framegen_loading_flat(), 1);
    uint64_t bits = run_flags();
    CHECK_EQ_INT((int)((bits & stereo_bits()) != 0), 0);
    CHECK(bits & FEATURE_BIT(FEATURE_DLSSG)); // everything else as the game has it
    CHECK(strstr(ft_log, "loading: loading screen in a 5120x1440 window: drawn flat") != NULL);
    // The layer goes down: 3D again at once.
    tick_layer(f_layerLoading, 0);
    CHECK(strstr(ft_log, "loading: the loading screen is gone") != NULL);
    CHECK(run_flags() & FEATURE_BIT(FEATURE_STEREO));
    CHECK(strstr(ft_log, "loading: drawn as the game has it again (1 view frames made flat)") != NULL);
}

TEST(a_loading_screen_counts_as_up_for_a_while_after_its_last_tick)
{
    ld_begin();
    tick_layer(f_layerLoading, 1);
    f_gameFrame += LOADING_TICK_FRAMES - 1;
    CHECK_EQ_INT(framegen_loading_flat(), 1); // a load skips some ticks
    f_gameFrame += 2;
    CHECK_EQ_INT(framegen_loading_flat(), 0); // not ticked any more: gone
}

TEST(other_layers_and_other_windows_keep_the_games_3d)
{
    ld_begin();
    tick_layer(f_layerHud, 1);
    tick_layer(f_layerMenu, 1);
    tick_layer(f_layerOdd, 1);
    CHECK_EQ_INT(framegen_loading_flat(), 0);
    tick_layer(f_layerLoading, 1);
    f_winW = 3840; f_winH = 2160; // 16:9: the game's 3D draws it right
    CHECK_EQ_INT(framegen_loading_flat(), 0);
    f_winW = 3440; f_winH = 1440; // 21:9
    CHECK_EQ_INT(framegen_loading_flat(), 1);
    f_winW = 0; // the squeeze isn't running (off, or it failed): it couldn't show the flat frame in each eye
    CHECK_EQ_INT(framegen_loading_flat(), 0);
    f_winW = 5120;
    set_sbs_debug(0); // 3D Mode isn't side by side
    CHECK_EQ_INT(framegen_loading_flat(), 0);
    set_sbs_debug(1);
    loading.tickOrig = NULL; // not hooked
    CHECK_EQ_INT(framegen_loading_flat(), 0);
}

TEST(loading_thunk_has_unwind_info)
{
    DWORD64 base = 0;
    CHECK(RtlLookupFunctionEntry((DWORD64)(uintptr_t)(void *)bd3d_thunk_layer_tick, &base, NULL) != NULL);
}


// ===================================================================================== the HUD in a full SBS window

static uint8_t f_resizeCode[LAYER_RESIZE_SIZE], f_targetCode[LAYER_TARGET_SIZE], f_uploadCode[CB_UPLOAD_SIZE];
static uint8_t f_constsCode[CAMERA_CONSTS_SIZE];
static void *f_gameView[2] = { (void *)1, (void *)2 }; // the UI view a tick comes with
static _Alignas(16) uint8_t f_stereoSetting[0x80];  // the 3D Mode setting
static int f_resizes, f_targets, f_uploads;
static int32_t f_lastWidth;
static void *f_lastTarget;
static float f_uploaded[INK_CAMERA_BYTES / 4];
static const LayerTick *f_lastTick;
static LayerTick f_tickSeen;

static uint8_t *fake_stereo_var(uint64_t group, uint64_t name)
{
    return group == cname("/video/display") && name == cname("Odyssey3D_StereoEnabled") ? f_stereoSetting : NULL;
}
static int64_t fake_resize_orig(uint8_t *layer, int32_t w, int32_t h)
{
    f_resizes++;
    f_lastWidth = w;
    ((float *)(layer + LAYER_SIZE))[0] = (float)w;
    ((float *)(layer + LAYER_SIZE))[1] = (float)h;
    return 3;
}
static int64_t fake_target_orig(uint8_t *layer, int32_t w, int32_t h, void *target)
{
    f_targets++;
    f_lastWidth = w;
    f_lastTarget = target;
    *(void **)(layer + LAYER_TARGET) = target;
    ((float *)(layer + LAYER_SIZE))[0] = (float)w;
    ((float *)(layer + LAYER_SIZE))[1] = (float)h;
    return 4;
}
// The layer's own slots, as the game's are: the hooked functions.
static int64_t slot_resize(uint8_t *layer, int32_t w, int32_t h) { return hook_layer_resize(layer, w, h); }
static int64_t slot_target(uint8_t *layer, int32_t w, int32_t h, void *t) { return hook_layer_target(layer, w, h, t); }
static void fake_upload(uint32_t slot, uint32_t size, const void *data)
{
    (void)slot;
    f_uploads++;
    memcpy(f_uploaded, data, size < sizeof(f_uploaded) ? size : sizeof(f_uploaded));
}
static int64_t fake_tick_seen(uint8_t *layer, const LayerTick *tick, void *jobs)
{
    (void)layer; (void)jobs;
    f_ticks++;
    f_lastTick = tick;
    if (tick) f_tickSeen = *tick;
    return 7;
}

static uintptr_t hud_resolve(uint32_t hash)
{
    switch (hash) {
    case HASH_LAYER_RESIZE: return (uintptr_t)f_resizeCode;
    case HASH_LAYER_TARGET: return (uintptr_t)f_targetCode;
    case HASH_CB_UPLOAD: return (uintptr_t)f_uploadCode;
    case HASH_CAMERA_CONSTS: return (uintptr_t)f_constsCode;
    }
    return loading_resolve(hash);
}

static void fake_hud_game(void)
{
    memset(f_resizeCode, 0xCC, sizeof(f_resizeCode));
    memset(f_targetCode, 0xCC, sizeof(f_targetCode));
    memset(f_uploadCode, 0xCC, sizeof(f_uploadCode));
    memset(f_constsCode, 0xCC, sizeof(f_constsCode));
    put(f_resizeCode, AOB_LAYER_RESIZE);
    put(f_resizeCode + 0x5D, AOB_LAYER_RESIZE_SAME);
    put(f_targetCode, AOB_LAYER_TARGET);
    put(f_targetCode + 0x33, AOB_LAYER_TARGET_SIZE);
    put(f_uploadCode, AOB_CB_UPLOAD);
    put(f_constsCode + 0xB7C, AOB_CONSTS_CANVAS);
    put_rel32(put(f_constsCode + 0xBA9, AOB_CONSTS_UPLOAD) + 4, f_uploadCode);
}

// A full SBS session (Output Auto) in a 5120x1440 window with 3D Mode on and the HUD group checked; the originals are
// the fakes above. The HUD layer is laid out over the whole window, with a target.
static void hd_begin(void)
{
    ld_begin();
    memset(&hud, 0, sizeof(hud));
    fake_hud_game();
    framegen_set_output(OUTPUT_SBS);
    fg.boolVar = fake_stereo_var;
    memset(f_stereoSetting, 0, sizeof(f_stereoSetting));
    f_stereoSetting[BOOL_SETTING_VALUE] = 1;
    uint8_t *t[3];
    CHECK_EQ_INT(check_hud(hud_resolve, t), 1);
    CHECK_EQ_PTR(t[0], f_resizeCode);
    CHECK_EQ_PTR(t[1], f_targetCode);
    CHECK_EQ_PTR(t[2], f_uploadCode);
    CHECK_EQ_PTR(hud.resizeFn, f_resizeCode);
    CHECK_EQ_PTR(hud.targetFn, f_targetCode);
    hud.resizeFn = (const void *)slot_resize; // the layer's slots hold the hooked functions (here: these stand-ins)
    hud.targetFn = (const void *)slot_target;
    hud.on = 1;
    hud.resizeOrig = fake_resize_orig;
    hud.targetOrig = fake_target_orig;
    hud.uploadOrig = fake_upload;
    loading.tickOrig = fake_tick_seen;
    f_vtHud[LAYER_SLOT_RESIZE] = (void *)slot_resize;
    f_vtHud[LAYER_SLOT_TARGET] = (void *)slot_target;
    memset(f_layerHud + 8, 0, sizeof(f_layerHud) - 8);
    ((float *)(f_layerHud + LAYER_SIZE))[0] = 5120.0f;
    ((float *)(f_layerHud + LAYER_SIZE))[1] = 1440.0f;
    *(void **)(f_layerHud + LAYER_TARGET) = f_stereoSetting; // any pointer: the layer's target
    f_resizes = f_targets = f_uploads = 0;
    f_lastTick = NULL;
    f_flatFrame = 0;
}

static LayerTick tick_of(float w, float h) { LayerTick t = { (void *)1, f_gameView, { w, h }, 0, { 0 } }; return t; }

TEST(check_hud_finds_its_functions_or_says_why_not)
{
    hd_begin();
    uint8_t *t[3];
    f_constsCode[0xBA9 + aob_len(AOB_CONSTS_UPLOAD)] ^= 1; // the block goes somewhere else
    CHECK_EQ_INT(check_hud(hud_resolve, t), 0);
    CHECK(strstr(ft_log, "hud: the camera constants: the camera block isn't uploaded where expected (game update?): "
                         "not hooked") != NULL);
    hd_begin();
    f_uploadCode[3] = 0x90;
    CHECK_EQ_INT(check_hud(hud_resolve, t), 0);
    CHECK(strstr(ft_log, "hud: the constant upload: start doesn't match") != NULL);
    hd_begin();
    loading.tickOrig = NULL;
    CHECK_EQ_INT(check_hud(hud_resolve, t), 0);
    CHECK(strstr(ft_log, "hud: the layer tick isn't hooked") != NULL);
}

TEST(the_hud_is_hooked_whole_or_not_at_all)
{
    hd_begin();
    full.buildOrig = NULL; // full SBS isn't hooked
    CHECK_EQ_INT(attach_hud(NULL, &f_hooking, hud_resolve), 0);
    CHECK_EQ_INT(f_attached, 0);
    hd_begin();
    full.buildOrig = (CameraBuildFn)(void *)fake_tick; // any
    f_attached = f_detached = 0;
    f_attachFails = 3;
    hud.on = 0;
    CHECK_EQ_INT(attach_hud(NULL, &f_hooking, hud_resolve), 0);
    CHECK_EQ_INT(f_detached, 2);
    CHECK(hud.resizeOrig == NULL && hud.targetOrig == NULL);
    CHECK_EQ_INT((int)hud.on, 0);
    // A hook that can't be taken off keeps its original and passes everything on as it is.
    hd_begin();
    full.buildOrig = (CameraBuildFn)(void *)fake_tick;
    hud.resizeOrig = NULL;
    hud.on = 0;
    f_attached = 0;
    f_attachFails = 3;
    R4eHooking stuck = { fake_attach, fake_detach_fails };
    CHECK_EQ_INT(attach_hud(NULL, &stuck, hud_resolve), 0);
    CHECK(hud.resizeOrig != NULL && hud.targetOrig != NULL);
    CHECK_EQ_INT((int)hud.on, 0);
    hud.resizeOrig = fake_resize_orig;
    hook_layer_resize(f_layerHud, 5120, 1440);
    CHECK_EQ_INT(f_lastWidth, 5120);
    LayerTick t = tick_of(5120.0f, 1440.0f);
    hook_layer_tick(f_layerHud, &t, NULL);
    CHECK(f_lastTick == &t);
    f_attachFails = 0;
    hd_begin();
    full.buildOrig = (CameraBuildFn)(void *)fake_tick;
    f_attached = 0;
    hud.on = 0;
    CHECK_EQ_INT(attach_hud(NULL, &f_hooking, hud_resolve), 1);
    CHECK_EQ_INT(f_attached, 3);
    CHECK_EQ_INT((int)hud.on, 1);
    CHECK(strstr(ft_log, "hud: layer resize, layer target and constant upload hooked") != NULL);
}

TEST(the_hud_is_laid_out_one_eye_wide_in_full_sbs_with_3d_mode_on)
{
    hd_begin();
    CHECK_EQ_INT((int)hook_layer_target(f_layerHud, 5120, 1440, f_stereoSetting), 4);
    CHECK_EQ_INT(f_lastWidth, 2560);
    CHECK_EQ_INT((int)hud.oneEye, 1);
    CHECK(strstr(ft_log, "drawn into its target at 2560x1440, one eye of the 5120x1440 window") != NULL);
    CHECK_EQ_INT((int)hook_layer_resize(f_layerHud, 3840, 1080), 3);
    CHECK_EQ_INT(f_lastWidth, 1920);
    hook_layer_resize(f_layerMenu, 5120, 1440); // not drawn per eye
    CHECK_EQ_INT(f_lastWidth, 5120);
}

TEST(the_hud_keeps_the_windows_layout_in_half_sbs_or_2d)
{
    hd_begin();
    hook_layer_resize(f_layerHud, 3840, 2160); // 16:9: half SBS
    CHECK_EQ_INT(f_lastWidth, 3840);
    CHECK(strstr(ft_log, "laid out at 3840x2160 (the window's: not full SBS)") != NULL);
    f_stereoSetting[BOOL_SETTING_VALUE] = 0; // 3D Mode off: 2D in a wide window
    hook_layer_resize(f_layerHud, 5120, 1440);
    CHECK_EQ_INT(f_lastWidth, 5120);
    CHECK_EQ_INT((int)hud.oneEye, 0);
    CHECK(strstr(ft_log, "(the window's: 3D Mode is off)") != NULL);
    f_stereoSetting[BOOL_SETTING_VALUE] = 1;
    framegen_set_output(OUTPUT_HALF_SBS);
    hook_layer_resize(f_layerHud, 5120, 1440);
    CHECK_EQ_INT(f_lastWidth, 5120);
    framegen_set_output(OUTPUT_SBS);
    fg.boolVar = NULL; // the setting can't be found: never one eye wide
    hud.stereoVar = NULL;
    hud.stereoSearched = 0;
    hook_layer_resize(f_layerHud, 5120, 1440);
    CHECK_EQ_INT(f_lastWidth, 5120);
    CHECK(strstr(ft_log, "hud: couldn't find the 3D Mode setting") != NULL);
}

TEST(the_hud_keeps_the_windows_layout_in_a_flat_frame)
{
    // A menu is drawn flat, once over the whole window, and each eye shows its middle: a popup in a layer laid out one
    // eye wide sat in the window's left half, half outside it.
    hd_begin();
    f_flatFrame = 1;
    hook_layer_resize(f_layerHud, 5120, 1440);
    CHECK_EQ_INT(f_lastWidth, 5120);
    CHECK_EQ_INT((int)hud.oneEye, 0);
    CHECK(strstr(ft_log, "laid out at 5120x1440 (the window's: a flat frame, such as a menu)") != NULL);
    hook_layer_target(f_layerHud, 5120, 1440, f_stereoSetting);
    CHECK_EQ_INT(f_lastWidth, 5120);
    hook_layer_resize(f_layerMenu, 5120, 1440); // not drawn per eye: as before
    CHECK_EQ_INT(f_lastWidth, 5120);
    f_flatFrame = 0;                             // back in the 3D world
    hook_layer_resize(f_layerHud, 5120, 1440);
    CHECK_EQ_INT(f_lastWidth, 2560);
    CHECK_EQ_INT((int)hud.oneEye, 1);
}

TEST(a_hud_tick_lays_the_layer_out_for_the_window_while_a_menu_is_open_and_one_eye_wide_after)
{
    hd_begin();
    LayerTick t = tick_of(5120.0f, 1440.0f);
    hook_layer_tick(f_layerHud, &t, NULL); // 3D gameplay: one eye wide
    CHECK_NEAR(((float *)(f_layerHud + LAYER_SIZE))[0], 2560.0f, 0);
    CHECK_EQ_INT(f_resizes, 1);
    f_flatFrame = 1;                       // a menu opens
    hook_layer_tick(f_layerHud, &t, NULL);
    CHECK_EQ_INT(f_resizes, 2);
    CHECK_EQ_INT(f_targets, 2);
    CHECK_NEAR(((float *)(f_layerHud + LAYER_SIZE))[0], 5120.0f, 0);
    CHECK(f_lastTick == &t);               // ticked with the window's size, as the game has it
    hook_layer_tick(f_layerHud, &t, NULL); // still in the menu: nothing to do
    CHECK_EQ_INT(f_resizes, 2);
    f_flatFrame = 0;                       // closed
    hook_layer_tick(f_layerHud, &t, NULL);
    CHECK_EQ_INT(f_resizes, 3);
    CHECK_NEAR(((float *)(f_layerHud + LAYER_SIZE))[0], 2560.0f, 0);
    CHECK(f_lastTick != &t);               // its own size again
}

// A resize that sees a menu open while it runs (the flat frame is noted on the render thread meanwhile).
static int64_t resize_as_a_menu_opens(uint8_t *layer, int32_t w, int32_t h)
{
    f_flatFrame = 1;
    return fake_resize_orig(layer, w, h);
}

TEST(a_relayout_decides_the_width_once_for_the_resize_and_the_target)
{
    hd_begin();
    hud.resizeOrig = resize_as_a_menu_opens;
    LayerTick t = tick_of(5120.0f, 1440.0f);
    hook_layer_tick(f_layerHud, &t, NULL);
    CHECK_EQ_INT(f_resizes, 1);
    CHECK_EQ_INT(f_targets, 1);
    CHECK_EQ_INT(f_lastWidth, 2560); // the target got the resize's width, not the menu's
    CHECK_NEAR(((float *)(f_layerHud + LAYER_SIZE))[0], 2560.0f, 0);
    CHECK(hud.stuck[0].layer == NULL);
}

TEST(a_hud_tick_lays_the_layer_out_again_when_that_should_change)
{
    hd_begin();
    LayerTick t = tick_of(5120.0f, 1440.0f);
    CHECK_EQ_INT((int)hook_layer_tick(f_layerHud, &t, NULL), 7); // laid out over the window: one eye now
    CHECK_EQ_INT(f_resizes, 1);
    CHECK_EQ_INT(f_targets, 1);
    CHECK_EQ_PTR(f_lastTarget, f_stereoSetting); // its own target
    CHECK_NEAR(((float *)(f_layerHud + LAYER_SIZE))[0], 2560.0f, 0);
    CHECK(strstr(ft_log, "hud: per-eye layer") != NULL && strstr(ft_log, "is 5120 wide, should be 2560") != NULL);
    hook_layer_tick(f_layerHud, &t, NULL); // nothing to do
    CHECK_EQ_INT(f_resizes, 1);
    framegen_set_output(OUTPUT_HALF_SBS); // Output switched live
    hook_layer_tick(f_layerHud, &t, NULL);
    CHECK_EQ_INT(f_resizes, 2);
    CHECK_NEAR(((float *)(f_layerHud + LAYER_SIZE))[0], 5120.0f, 0);
    *(void **)(f_layerHud + LAYER_TARGET) = NULL; // a layer without a target of its own: only the resize
    framegen_set_output(OUTPUT_SBS);
    hook_layer_tick(f_layerHud, &t, NULL);
    CHECK_EQ_INT(f_resizes, 3);
    CHECK_EQ_INT(f_targets, 2);
    ((float *)(f_layerHud + LAYER_SIZE))[0] = 1000.0f; // sized for something else: left alone
    hook_layer_tick(f_layerHud, &t, NULL);
    CHECK_EQ_INT(f_resizes, 3);
}

TEST(a_layout_that_doesnt_take_isnt_tried_every_frame)
{
    hd_begin();
    hud.resizeOrig = (LayerResizeFn)(void *)fake_tick; // returns 7 and changes nothing
    hud.targetOrig = NULL;
    *(void **)(f_layerHud + LAYER_TARGET) = NULL;
    LayerTick t = tick_of(5120.0f, 1440.0f);
    hook_layer_tick(f_layerHud, &t, NULL);
    CHECK(strstr(ft_log, "hud: it stayed 5120 wide: tried again once a second, without logging") != NULL);
    int before = f_ticks;
    ft_log[0] = 0;
    hook_layer_tick(f_layerHud, &t, NULL);
    CHECK(f_ticks == before + 1);
    CHECK(strstr(ft_log, "hud:") == NULL); // not tried again yet
    hud.stuck[0].tick -= HUD_RELAYOUT_MS;  // a second later: tried again, quietly
    hook_layer_tick(f_layerHud, &t, NULL);
    CHECK(strstr(ft_log, "hud:") == NULL);
    hud.resizeOrig = fake_resize_orig;     // and when it takes, the layer is forgotten
    hud.stuck[0].tick -= HUD_RELAYOUT_MS;
    hook_layer_tick(f_layerHud, &t, NULL);
    CHECK_NEAR(((float *)(f_layerHud + LAYER_SIZE))[0], 2560.0f, 0);
    CHECK(hud.stuck[0].layer == NULL);
}

TEST(a_layer_is_laid_out_again_only_through_the_hooked_functions)
{
    hd_begin();
    LayerTick t = tick_of(5120.0f, 1440.0f);
    f_vtHud[LAYER_SLOT_RESIZE] = (void *)fake_tick; // a class with a resize of its own (or a game update moved the slot)
    hook_layer_tick(f_layerHud, &t, NULL);
    CHECK_EQ_INT(f_resizes + f_targets, 0);
    CHECK(strstr(ft_log, "has another resize: it isn't laid out again here") != NULL);
    hd_begin();
    f_vtHud[LAYER_SLOT_TARGET] = (void *)fake_tick; // a target of its own: only the resize
    hook_layer_tick(f_layerHud, &t, NULL);
    CHECK_EQ_INT(f_resizes, 1);
    CHECK_EQ_INT(f_targets, 0);
    CHECK_NEAR(((float *)(f_layerHud + LAYER_SIZE))[0], 2560.0f, 0);
    f_vtHud[LAYER_SLOT_TARGET] = (void *)slot_target;
}

TEST(the_layer_tick_reads_the_settings_again_so_output_switches_anywhere)
{
    hd_begin();
    wchar_t dir[MAX_PATH], mod[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    wcscat(dir, L"bd3d-tick-output-test");
    CreateDirectoryW(dir, NULL);
    _snwprintf(mod, MAX_PATH, L"%ls\\user.ini", dir);
    write_stereo_ini(mod, "[BraindanceFixedStereo]\r\nOutput = Auto\r\n");
    wcscpy(stereo.modIni, mod);
    stereo.ini[0] = 0;
    stereo.busy = 0;
    framegen_set_output_auto(OUTPUT_SBS);
    stereo_read_settings(); // what start-up read
    write_stereo_ini(mod, "[BraindanceFixedStereo]\r\nOutput = HalfSBS\r\n");
    touch_later(mod, &stereo.modIniTime);
    stereo.reloadTick = (LONG)GetTickCount() - 2000;
    hook_layer_tick(f_layerMenu, NULL, NULL); // any layer, in a menu too
    CHECK(output.fullSbsAspect == 0.0f);
    CHECK(strstr(ft_log, "output: Mod Settings' Output is now 'HalfSBS'") != NULL);
    write_stereo_ini(mod, "[BraindanceFixedStereo]\r\nOutput = FullSBS\r\n");
    touch_later(mod, &stereo.modIniTime);
    hook_layer_tick(f_layerMenu, NULL, NULL); // within a second: not yet
    CHECK(output.fullSbsAspect == 0.0f);
    stereo.reloadTick = (LONG)GetTickCount() - 2000;
    stereo.busy = 1; // the Fixed 3D tick is reading: not now
    hook_layer_tick(f_layerMenu, NULL, NULL);
    CHECK(output.fullSbsAspect == 0.0f);
    stereo.busy = 0;
    stereo.reloadTick = (LONG)GetTickCount() - 2000;
    hook_layer_tick(f_layerMenu, NULL, NULL);
    CHECK(output.fullSbsAspect == FULL_SBS_FORCED);
    framegen_set_output(OUTPUT_SBS);
    stereo.modIni[0] = 0;
    DeleteFileW(mod);
    RemoveDirectoryW(dir);
}

TEST(a_one_eye_hud_is_ticked_with_its_own_size)
{
    hd_begin();
    LayerTick t = tick_of(5120.0f, 1440.0f);
    hook_layer_tick(f_layerHud, &t, NULL);
    CHECK(f_lastTick != &t);
    CHECK_NEAR(f_tickSeen.size[0], 2560.0f, 0);
    CHECK_NEAR(f_tickSeen.size[1], 1440.0f, 0);
    CHECK(f_tickSeen.time == t.time && f_tickSeen.view == t.view); // the rest as the game has it
    CHECK_NEAR(t.size[0], 5120.0f, 0);                              // the game's tick isn't changed
}

TEST(a_hud_laid_out_over_the_window_is_ticked_as_the_game_has_it)
{
    hd_begin();
    f_stereoSetting[BOOL_SETTING_VALUE] = 0; // 2D: stays over the window
    LayerTick t = tick_of(5120.0f, 1440.0f);
    hook_layer_tick(f_layerHud, &t, NULL);
    CHECK(f_lastTick == &t);
    CHECK_EQ_INT(f_resizes, 0);
    hud.on = 0; // not hooked: the tick doesn't look at it
    f_stereoSetting[BOOL_SETTING_VALUE] = 1;
    hook_layer_tick(f_layerHud, &t, NULL);
    CHECK(f_lastTick == &t);
}

// A camera block as the camera constants builder uploads it: ink's canvas matrix in floats 0, 32, 48, 64 and 112.
static float f_block[INK_CAMERA_BYTES / 4];
static const float *ink_block(float w, float h, int eye)
{
    memset(f_block, 0, sizeof(f_block));
    const float m[16] = { 2.0f / w, 0, 0, -1, 0, -2.0f / h, 0, 1, 0, 0, 1, 0, 0, 0, 0, 1 };
    const int at[5] = { 0, 32, 48, 64, 112 };
    for (int i = 0; i < 5; i++) memcpy(f_block + at[i], m, sizeof(m));
    f_block[16] = 0.5f; // something else
    f_block[INK_CAMERA_CANVAS] = w;
    f_block[INK_CAMERA_CANVAS + 1] = h;
    *(int32_t *)((uint8_t *)f_block + INK_CAMERA_EYE) = eye;
    return f_block;
}

TEST(an_eye_canvas_camera_maps_half_the_canvas_to_the_eye)
{
    hd_begin();
    hud.oneEye = 1;
    hook_cb_upload(5, INK_CAMERA_BYTES, ink_block(5120.0f, 1440.0f, 2));
    CHECK_EQ_INT(f_uploads, 1);
    const int at[5] = { 0, 32, 48, 64, 112 };
    for (int i = 0; i < 5; i++) {
        const float *m = f_uploaded + at[i];
        CHECK_NEAR(m[0] * 0.0f + m[3], -1.0f, 1e-6);    // x 0: the eye's left edge
        CHECK_NEAR(m[0] * 2560.0f + m[3], 1.0f, 1e-5);  // x 2560 (one eye): its right edge
        CHECK_NEAR(m[5], -2.0f / 1440.0f, 1e-9);        // y as it was
        CHECK_NEAR(m[7], 1.0f, 0);
    }
    CHECK_NEAR(f_uploaded[16], 0.5f, 0);
    CHECK_NEAR(f_uploaded[INK_CAMERA_CANVAS], 5120.0f, 0);
    CHECK_NEAR(f_block[0], 2.0f / 5120.0f, 0); // the game's block itself isn't changed
    CHECK(strstr(ft_log, "hud: first eye canvas camera widened (right eye, canvas 5120x1440, 5 copies of its matrix)") != NULL);
}

TEST(an_eye_canvas_camera_follows_the_layout_not_the_last_frame)
{
    // A menu's first flat frame can be noted while a 3D frame laid out one eye wide is still being drawn.
    hd_begin();
    hud.oneEye = 1;
    f_flatFrame = 1;
    hook_cb_upload(5, INK_CAMERA_BYTES, ink_block(5120.0f, 1440.0f, 1));
    CHECK_EQ_INT(f_uploads, 1);
    CHECK_NEAR(f_uploaded[0], 4.0f / 5120.0f, 1e-9); // widened
    hud.oneEye = 0;                                  // laid out over the window: as it is
    hook_cb_upload(5, INK_CAMERA_BYTES, ink_block(5120.0f, 1440.0f, 1));
    CHECK_NEAR(f_uploaded[0], 2.0f / 5120.0f, 1e-9);
}

TEST(other_constant_blocks_go_up_as_they_are)
{
    hd_begin();
    hud.oneEye = 1;
    const float *b = ink_block(5120.0f, 1440.0f, 0); // a flat frame (a menu): the centre draws it
    hook_cb_upload(5, INK_CAMERA_BYTES, b);
    CHECK_NEAR(f_uploaded[0], 2.0f / 5120.0f, 0);
    b = ink_block(3840.0f, 2160.0f, 1); // half SBS
    hook_cb_upload(5, INK_CAMERA_BYTES, b);
    CHECK_NEAR(f_uploaded[0], 2.0f / 3840.0f, 0);
    b = ink_block(512.0f, 512.0f, 1); // a HUD slot's own small canvas
    hook_cb_upload(5, INK_CAMERA_BYTES, b);
    CHECK_NEAR(f_uploaded[0], 2.0f / 512.0f, 0);
    b = ink_block(5120.0f, 1440.0f, 1);
    f_block[1] = 0.1f; // not the flat canvas matrix (a world camera)
    hook_cb_upload(5, INK_CAMERA_BYTES, b);
    CHECK_NEAR(f_uploaded[0], 2.0f / 5120.0f, 0);
    b = ink_block(5120.0f, 1440.0f, 1);
    hook_cb_upload(5, 0x100, b); // another size
    CHECK_NEAR(f_uploaded[0], 2.0f / 5120.0f, 0);
    hud.oneEye = 0; // the HUD is laid out over the window
    hook_cb_upload(5, INK_CAMERA_BYTES, b);
    CHECK_NEAR(f_uploaded[0], 2.0f / 5120.0f, 0);
    CHECK_EQ_INT(f_uploads, 6);
    CHECK(strstr(ft_log, "canvas camera widened") == NULL);
}

TEST(hud_thunks_have_unwind_info)
{
    DWORD64 base = 0;
    CHECK(RtlLookupFunctionEntry((DWORD64)(uintptr_t)(void *)bd3d_thunk_layer_resize, &base, NULL) != NULL);
    CHECK(RtlLookupFunctionEntry((DWORD64)(uintptr_t)(void *)bd3d_thunk_layer_target, &base, NULL) != NULL);
    CHECK(RtlLookupFunctionEntry((DWORD64)(uintptr_t)(void *)bd3d_thunk_cb_upload, &base, NULL) != NULL);
}

int main(int argc, char **argv) { return tt_main(argc, argv); }
