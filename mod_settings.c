// Mod Settings 1.0.0. See mod_settings.h.
// The game draws its Settings window with an immediate-mode UI. After the last row it calls SetCursorPos at +0x13397B8; this library hooks
// that call (once, for every mod) and draws, in the game's own style, one section per category: heading, then a row per entry (toggle or
// slider with a dotted line to the widget, a small grey description under it). Sections that mods draw themselves come after.
#include <windows.h>
#include <intrin.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include "modloader.h"
#define MS_LIBRARY 1
#include "mod_settings.h"
#include "mod_i18n.h"
#define TR(mod, s) I18_Tr((mod), (s))
#define MOD "mod_settings"
#define GAME_ID "8bc760ee0dcf"
#define MAXE 128
#define MAXS 16
#define RVA_END_SITE     0x13397B8u
#define RVA_END_RET      0x13397BDu
#define RVA_SETCUR       0x18494B0u   // void SetCursorPos(const float xy[2])
#define RVA_GETCUR       0x1849490u   // uint64 GetCursorPos(): x in the low float, y in the high one
#define RVA_DUMMY        0x18D9790u   // void Dummy(const float size[2])
#define RVA_TR           0x13BE2D0u   // const char* translate(const char*)
#define RVA_HEADING      0x133C880u   // void heading(const char*)
#define RVA_TEXT         0x133C440u   // void text(int font, uint64 pos, const char*, float, int)
#define RVA_TEXTW        0x133C350u   // uint64 text width(int font, const char*, float): width in the low float
#define RVA_LEADER       0x1376FC0u   // void dotted line(void* drawlist, float x1, float x2, float y, uint32 colour)
#define RVA_TOGGLE       0x137BB70u   // void toggle(const char* id, bool* v)
#define RVA_TOGGLE_W     0x137C210u   // float toggle width()
#define RVA_SLIDER       0x137C230u   // bool slider(const char* id, float* v, float min, float max, int, int)
#define RVA_K_SLIDER_W   0x1E54424u
#define RVA_K_TEXT_Y     0x1E543D0u
#define RVA_K_HALF       0x1E543E0u
#define RVA_K_LINE_Y     0x1E543D8u
#define RVA_K_WIDGET_Y   0x1E543DCu
typedef uint64_t (*GetCurFn)(void);
typedef void (*SetCurFn)(const float*);
typedef void (*DummyFn)(const float*);
typedef const char* (*TrFn)(const char*);
typedef void (*HeadingFn)(const char*);
typedef void (*TextFn)(int, uint64_t, const char*, float, int);
typedef uint64_t (*TextWFn)(int, const char*, float);
typedef void (*LeaderFn)(void*, float, float, float, uint32_t);
typedef void (*ToggleFn)(const char*, uint8_t*);
typedef float (*ToggleWFn)(void);
typedef uint8_t (*SliderFn)(const char*, float*, float, float, int, int);
static const MLApi* ml; static uint8_t* base;
static void (*g_origSetCur)(const float*);
#define FN(T, rva) ((T)(base + (rva)))
#define KF(rva) (*(const float*)(base + (rva)))
static float lo(uint64_t p) { float f; memcpy(&f, &p, 4); return f; }
static float hi(uint64_t p) { float f; memcpy(&f, (uint8_t*)&p + 4, 4); return f; }
static uint64_t pack(float x, float y) { uint64_t p; memcpy(&p, &x, 4); memcpy((uint8_t*)&p + 4, &y, 4); return p; }

typedef struct { MSEntry e; char full[100]; char mod[48], cat[48], id[48], label[80], desc[240], fmt[24]; char* names[16]; char nameBuf[16][40]; float val; DWORD changed; } Ent;
typedef struct { char mod[48], heading[48]; MSDrawFn fn; } Sec;
static Ent g_e[MAXE]; static int g_ne; static Sec g_s[MAXS]; static int g_ns;
static CRITICAL_SECTION g_cs; static char g_path[MAX_PATH]; static FILETIME g_mt; static DWORD g_lastCheck;
static int Ieq(const char* a, const char* b) { for (; *a && *b; a++, b++) if (tolower((uint8_t)*a) != tolower((uint8_t)*b)) return 0; return *a == *b; }
static void Trim(char* s) { int n = (int)strlen(s); while (n > 0 && (s[n-1] == ' ' || s[n-1] == '\r' || s[n-1] == '\n' || s[n-1] == '\t')) s[--n] = 0; }
static void Stamp(void) { WIN32_FILE_ATTRIBUTE_DATA d; if (GetFileAttributesExA(g_path, GetFileExInfoStandard, &d)) g_mt = d.ftLastWriteTime; }
static float Clamp(const Ent* t, float v) {
    const MSEntry* e = &t->e;
    if (e->kind == MS_TOGGLE) return v > 0.5f ? 1.0f : 0.0f;
    if (e->kind == MS_CHOICE) { int n = e->nnames > 0 ? e->nnames : 1; int i = (int)floorf(v + 0.5f); if (i < 0) i = 0; if (i >= n) i = n - 1; return (float)i; }
    if (e->step > 0) v = roundf((v - e->min) / e->step) * e->step + e->min;
    if (v < e->min) v = e->min; if (v > e->max) v = e->max; return v;
}
static void ReadIni(void) {   // lock held
    FILE* f = fopen(g_path, "r"); if (!f) return; char line[300];
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue; char* eq = strchr(line, '='); if (!eq) continue;
        *eq = 0; char* nm = line; while (*nm == ' ') nm++; Trim(nm); char* val = eq + 1; while (*val == ' ') val++; Trim(val);
        for (int i = 0; i < g_ne; i++) if (Ieq(g_e[i].full, nm)) { float v = Clamp(&g_e[i], (float)atof(val)); if (v != g_e[i].val) g_e[i].val = v; }
    }
    fclose(f);
}
static int IniHas(const char* name) {
    FILE* f = fopen(g_path, "r"); if (!f) return 0; char line[300]; int has = 0;
    while (fgets(line, sizeof line, f)) { if (line[0] == '#') continue; char* eq = strchr(line, '='); if (!eq) continue; *eq = 0; char* n = line; while (*n == ' ') n++; Trim(n); if (Ieq(n, name)) { has = 1; break; } }
    fclose(f); return has;
}
static void AppendIni(const Ent* t) {
    int fresh = GetFileAttributesA(g_path) == INVALID_FILE_ATTRIBUTES; FILE* f = fopen(g_path, "a"); if (!f) return;
    if (fresh) fprintf(f, "# Mod Settings: the values of the settings that mods add to the game's Settings window. Change one after the = and save; it counts within a second.\n");
    fprintf(f, "\n# %s (%s): %s\n%s = %g\n", TR(t->mod, t->label), TR(t->mod, t->cat), TR(t->mod, t->desc), t->full, t->val); fclose(f); Stamp();
}
static void RewriteIni(const char* name, float val) {   // lock held
    FILE* f = fopen(g_path, "r"); static char buf[200000]; size_t n = 0; if (f) { n = fread(buf, 1, sizeof buf - 1, f); fclose(f); } buf[n] = 0;
    FILE* o = fopen(g_path, "w"); if (!o) return; int found = 0; char* p = buf;
    while (*p) {
        char* e = strchr(p, '\n'); size_t len = e ? (size_t)(e - p) : strlen(p); char line[300]; size_t cl = len < 299 ? len : 299; memcpy(line, p, cl); line[cl] = 0; int done = 0;
        if (line[0] != '#') { char t2[300]; strcpy(t2, line); char* eq = strchr(t2, '='); if (eq) { *eq = 0; char* nm = t2; while (*nm == ' ') nm++; Trim(nm); if (Ieq(nm, name)) { fprintf(o, "%s = %g\n", name, val); done = 1; found = 1; } } }
        if (!done) { fwrite(p, 1, len, o); fputc('\n', o); }
        if (!e) break; p = e + 1;
    }
    if (!found) fprintf(o, "%s = %g\n", name, val); fclose(o); Stamp();
}

__declspec(dllexport) int MS_Register(const MSEntry* e) {
    if (!e || !e->mod || !e->id || !e->category || !ml) return 0;
    EnterCriticalSection(&g_cs); char full[100]; snprintf(full, sizeof full, "%s.%s", e->mod, e->id);
    for (int i = 0; i < g_ne; i++) if (Ieq(g_e[i].full, full)) { LeaveCriticalSection(&g_cs); return 1; }
    if (g_ne >= MAXE) { LeaveCriticalSection(&g_cs); ml->Log(MOD, "too many entries: %s refused", full); return 0; }
    Ent* t = &g_e[g_ne]; memset(t, 0, sizeof *t); t->e = *e; strncpy(t->full, full, 99); strncpy(t->mod, e->mod, 47); strncpy(t->cat, e->category, 47); strncpy(t->id, e->id, 47);
    strncpy(t->label, e->label ? e->label : e->id, 79); strncpy(t->desc, e->description ? e->description : "", 239); strncpy(t->fmt, e->fmt && e->fmt[0] ? e->fmt : "%.2f", 23);
    for (int i = 0; i < e->nnames && i < 16; i++) { strncpy(t->nameBuf[i], e->names && e->names[i] ? e->names[i] : "", 39); t->names[i] = t->nameBuf[i]; }
    t->e.label = t->label; t->e.description = t->desc; t->e.fmt = t->fmt; t->e.names = (const char* const*)t->names; t->e.mod = t->mod; t->e.category = t->cat; t->e.id = t->id; if (t->e.nnames > 16) t->e.nnames = 16;
    t->val = Clamp(t, e->def); int had = IniHas(full); g_ne++;
    if (!had) AppendIni(t); else ReadIni();
    ml->Log(MOD, "registered %s \"%s\" in %s, value %g%s", full, t->label, t->cat, t->val, had ? " (from the ini)" : " (default, written to the ini)");
    LeaveCriticalSection(&g_cs); return 1;
}
__declspec(dllexport) float MS_Get(const char* mod, const char* id, float fallback) {
    char full[100]; snprintf(full, sizeof full, "%s.%s", mod, id); float v = fallback;
    EnterCriticalSection(&g_cs); for (int i = 0; i < g_ne; i++) if (Ieq(g_e[i].full, full)) { v = g_e[i].val; break; } LeaveCriticalSection(&g_cs); return v;
}
__declspec(dllexport) const char* MS_Tr(const char* mod, const char* text) { return mod ? I18_Tr(mod, text) : text; }   // for a mod that draws its own section
__declspec(dllexport) int MS_Set(const char* mod, const char* id, float v) {   // a mod changes its own setting (a shortcut key that toggles it, say); saved like a change in the window
    char full[100]; snprintf(full, sizeof full, "%s.%s", mod, id); int ok = 0;
    EnterCriticalSection(&g_cs); for (int i = 0; i < g_ne; i++) if (Ieq(g_e[i].full, full)) { g_e[i].val = Clamp(&g_e[i], v); g_e[i].changed = GetTickCount() | 1; ok = 1; break; } LeaveCriticalSection(&g_cs); return ok;
}
__declspec(dllexport) int MS_RegisterSection(const char* mod, const char* heading, MSDrawFn fn) {
    if (!mod || !fn || !ml) return 0; EnterCriticalSection(&g_cs);
    for (int i = 0; i < g_ns; i++) if (Ieq(g_s[i].mod, mod) && g_s[i].fn == fn) { LeaveCriticalSection(&g_cs); return 1; }
    if (g_ns >= MAXS) { LeaveCriticalSection(&g_cs); return 0; }
    strncpy(g_s[g_ns].mod, mod, 47); strncpy(g_s[g_ns].heading, heading ? heading : "", 47); g_s[g_ns].fn = fn; g_ns++;
    ml->Log(MOD, "section %s registered by %s", heading ? heading : "(none)", mod); LeaveCriticalSection(&g_cs); return 1;
}

// One row in the game's style: label at the left, a dotted line to the widget at the right. Leaves the cursor where the widget goes.
static void RowBegin(const MSFrame* F, const char* text, float widgetW, float* x0, float* y0) {
    const char* label = FN(TrFn, RVA_TR)(text); uint64_t p = FN(GetCurFn, RVA_GETCUR)(); *x0 = lo(p); *y0 = hi(p);
    float s = *F->scale, W = *F->W, size[2] = { W, *F->rowH };
    FN(DummyFn, RVA_DUMMY)(size);
    FN(TextFn, RVA_TEXT)(2, pack(*x0, *y0 + KF(RVA_K_TEXT_Y) * s), label, 0.0f, 0);
    float tw = lo(FN(TextWFn, RVA_TEXTW)(2, label, 0.0f));
    FN(LeaderFn, RVA_LEADER)(*F->dl, s * KF(RVA_K_HALF) + (*x0 + tw), (*x0 + W - widgetW) - s * KF(RVA_K_HALF), *y0 + s * KF(RVA_K_LINE_Y), *(uint32_t*)(F->col + 8));
    float at[2] = { *x0 + W - widgetW, *y0 + KF(RVA_K_WIDGET_Y) * s }; FN(SetCurFn, RVA_SETCUR)(at);
}
static void RowEnd(const MSFrame* F, float x0, float y0, int valueLine) {   // a slider's row has its value on a second line: leave some room before the description
    float at[2] = { x0, y0 + *F->rowH + (valueLine ? 0.4f * *F->scale : 0.0f) }; FN(SetCurFn, RVA_SETCUR)(at); }
static void DescDraw(const MSFrame* F, const char* text) {
    if (!text[0]) return; const char* s = FN(TrFn, RVA_TR)(text); uint64_t p = FN(GetCurFn, RVA_GETCUR)(); float W = *F->W, sc = *F->scale;
    float h = hi(FN(TextWFn, RVA_TEXTW)(4, s, W)); float size[2] = { W, KF(RVA_K_TEXT_Y) * sc + h };
    FN(DummyFn, RVA_DUMMY)(size); FN(TextFn, RVA_TEXT)(4, p, s, W, 0);
    float at[2] = { lo(p), hi(p) + h + KF(RVA_K_TEXT_Y) * sc }; FN(SetCurFn, RVA_SETCUR)(at);
}
static void DrawEntry(const MSFrame* F, Ent* t) {
    float x0, y0; const MSEntry* e = &t->e;
    if (e->kind == MS_TOGGLE) {
        RowBegin(F, TR(t->mod, t->label), FN(ToggleWFn, RVA_TOGGLE_W)(), &x0, &y0);
        uint8_t b = t->val > 0.5f; FN(ToggleFn, RVA_TOGGLE)(t->full, &b);
        if ((b != 0) != (t->val > 0.5f)) { t->val = b ? 1.0f : 0.0f; t->changed = GetTickCount() | 1; }
    } else {
        char text[200];
        if (e->kind == MS_CHOICE) snprintf(text, sizeof text, "%s  %s", TR(t->mod, t->label), (int)t->val < e->nnames ? TR(t->mod, t->names[(int)t->val]) : "");
        else { char v[60]; snprintf(v, sizeof v, TR(t->mod, t->fmt), t->val); snprintf(text, sizeof text, "%s  %s", TR(t->mod, t->label), v); }
        RowBegin(F, text, *F->scale * KF(RVA_K_SLIDER_W), &x0, &y0);
        float lo_ = e->kind == MS_CHOICE ? 0.0f : e->min, hi_ = e->kind == MS_CHOICE ? (float)(e->nnames > 1 ? e->nnames - 1 : 1) : e->max, v = t->val;
        if (FN(SliderFn, RVA_SLIDER)(t->full, &v, lo_, hi_, 0, 0)) { v = Clamp(t, v); if (v != t->val) { t->val = v; t->changed = GetTickCount() | 1; } }
    }
    RowEnd(F, x0, y0, e->kind != MS_TOGGLE); DescDraw(F, TR(t->mod, t->desc));
    if (t->changed && GetTickCount() - t->changed > 400) { t->changed = 0; RewriteIni(t->full, t->val); }
}
static void DrawAll(const MSFrame* F) {
    EnterCriticalSection(&g_cs);
    char done[MAXE][96]; int nd = 0;   // one heading per distinct heading TEXT (mods may use the same key, e.g. "category", for different headings)
    for (int i = 0; i < g_ne; i++) {
        char hd[96]; strncpy(hd, TR(g_e[i].mod, g_e[i].cat), 95); hd[95] = 0;
        int seen = 0; for (int k = 0; k < nd; k++) if (!strcmp(done[k], hd)) seen = 1; if (seen) continue;
        strcpy(done[nd++], hd);
        FN(HeadingFn, RVA_HEADING)(FN(TrFn, RVA_TR)(hd));
        for (int j = i; j < g_ne; j++) if (!strcmp(TR(g_e[j].mod, g_e[j].cat), hd)) DrawEntry(F, &g_e[j]);
    }
    MSDrawFn fns[MAXS]; int nf = 0; for (int i = 0; i < g_ns; i++) fns[nf++] = g_s[i].fn;
    LeaveCriticalSection(&g_cs);
    for (int i = 0; i < nf; i++) __try { fns[i](F); } __except (EXCEPTION_EXECUTE_HANDLER) { static int fl; if (!fl++) ml->Log(MOD, "a mod's section faulted"); }
}
static int g_logged;
static void HookSetCur(const float* v) {
    g_origSetCur(v);
    __try {
        if ((uint8_t*)_ReturnAddress() != base + RVA_END_RET) { if (!g_logged) { ml->Log(MOD, "end-of-settings hook: return +0x%llX, not +0x%X: nothing drawn", (unsigned long long)((uint8_t*)_ReturnAddress() - base), RVA_END_RET); g_logged = 1; } return; }
        uint8_t* crsp = (uint8_t*)_AddressOfReturnAddress() + 8;   // the game's rsp at the call
        MSFrame F = { *(float**)(crsp + 0x180), *(float**)(crsp + 0x188), *(float**)(crsp + 0x190), *(void***)(crsp + 0x198), *(uint8_t**)(crsp + 0x1A0) };
        if (!(*F.W > 50 && *F.rowH > 1 && *F.rowH < 400 && *F.scale > 1 && *F.scale < 200 && *F.dl && F.col)) { if (!g_logged) { ml->Log(MOD, "frame values not plausible: nothing drawn"); g_logged = 1; } return; }
        if (!g_logged) { ml->Log(MOD, "Settings window: row width %.1f, row height %.1f, scale %.1f", *F.W, *F.rowH, *F.scale); g_logged = 1; }
        if (g_ne || g_ns) DrawAll(&F);
    } __except (EXCEPTION_EXECUTE_HANDLER) { if (g_logged != 2) { ml->Log(MOD, "fault while drawing: stopped"); g_logged = 2; } }
}
static void OnFrame(uintptr_t site) {
    (void)site; DWORD now = GetTickCount();
    EnterCriticalSection(&g_cs); for (int i = 0; i < g_ne; i++) if (g_e[i].changed && now - g_e[i].changed > 400) { g_e[i].changed = 0; RewriteIni(g_e[i].full, g_e[i].val); } LeaveCriticalSection(&g_cs);
    if (now - g_lastCheck > 1000) { g_lastCheck = now; WIN32_FILE_ATTRIBUTE_DATA d; if (GetFileAttributesExA(g_path, GetFileExInfoStandard, &d) && CompareFileTime(&d.ftLastWriteTime, &g_mt)) { g_mt = d.ftLastWriteTime; EnterCriticalSection(&g_cs); ReadIni(); LeaveCriticalSection(&g_cs); } }
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r) {
    (void)h; (void)r; if (why != DLL_PROCESS_ATTACH) return TRUE;
    if (!(ml = MLBind())) return TRUE; InitializeCriticalSection(&g_cs);
    if (ml->version < 3 || !ml->game_id || strcmp(ml->game_id, GAME_ID)) { ml->Log(MOD, "not the known game build: off"); return TRUE; }
    base = ml->game; I18_Init();
    char exe[MAX_PATH]; GetModuleFileNameA(NULL, exe, MAX_PATH); char* sl = strrchr(exe, '\\'); if (sl) *sl = 0; snprintf(g_path, sizeof g_path, "%s\\mod_configs\\mod_settings.ini", exe); Stamp();
    ml->Subscribe(MOD, ML_FRAME, (void*)&OnFrame);
    int ok = ml->HookCall(MOD, RVA_END_SITE, RVA_SETCUR, (void*)&HookSetCur, (void**)&g_origSetCur) && g_origSetCur;
    ml->Log(MOD, "1.0.0; hook at the end of the Settings window: %s; values in %s", ok ? "in" : "NOT in", g_path);
    return TRUE;
}
