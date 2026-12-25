/* scaleup.dll (SCALEUP) - quality-of-life mod for "The I of the Dragon", version see SU_VER
 * Changes: ..\CHANGELOG.md. Code taken over and adapted from the Roar Trainer (roar.c v0.78), no cheats.
 *
 * Loading: the Mod Patcher renames the EXE import "OLEAUT32.dll" (file offset 0x233F92) in place to
 * "scaleup.dll". The EXE imports only ordinal 6 (SysFreeString) from it; scaleup.dll forwards that export
 * to the real oleaut32.dll (see build.sh).
 *
 * Roar Trainer: from roar.dll v0.79 on the QoL functions live only here and both mods run together (v0.03).
 * Shared call places 0x41619C (souls: trainer town factor, ScaleUp statistics) and 0x43CA9D (damage: trainer
 * damage x / one hit, ScaleUp damage to the player) are chained by both mods (patch_call with next). Every
 * other hook checks the original bytes first and stays off if they differ (e.g. an older roar.dll).
 *
 * D3D: EXE IAT Direct3DCreate8 (0x61B334) -> own function that calls the previous one; VTable hooks
 * IDirect3D8::CreateDevice(15) and Device::Present(15) in front of the previous ones (per frame tick,
 * buff display, EmberSight registration). The menu is an EmberSight panel (embersight.dll).
 *
 * Built without CRT: clang --target=i686-pc-windows-msvc, lld-link (see build.sh). */
#define SU_VER "0.16"              /* in menu header and log; increase on every build */
#define SU_DIR "scaleup-mod"       /* subfolder in InstallDir: scaleup.ini, scaleup.log, src */
#define SU_KEY_DEF 0x7A            /* default menu key (single mode): F11 */

typedef unsigned long DWORD; typedef int BOOL; typedef void *HANDLE, *HMODULE, *HWND;
typedef long HRESULT; typedef long LONG; typedef unsigned int UINT; typedef unsigned char BYTE; typedef unsigned short WORD;
typedef struct { DWORD a; WORD b, c; BYTE d[8]; } GUID;
#define WINAPI __stdcall
#define IMP __declspec(dllimport)

IMP HMODULE WINAPI GetModuleHandleA(const char*);
IMP void*   WINAPI GetProcAddress(HMODULE, const char*);
IMP DWORD   WINAPI GetModuleFileNameA(HMODULE, char*, DWORD);
IMP BOOL    WINAPI VirtualProtect(void*, DWORD, DWORD, DWORD*);
IMP DWORD   WINAPI VirtualQuery(const void*, void*, DWORD);
IMP DWORD   WINAPI GetPrivateProfileStringA(const char*, const char*, const char*, char*, DWORD, const char*);
IMP UINT    WINAPI GetPrivateProfileIntA(const char*, const char*, int, const char*);
IMP BOOL    WINAPI WritePrivateProfileStringA(const char*, const char*, const char*, const char*);
IMP HANDLE  WINAPI CreateFileA(const char*, DWORD, DWORD, void*, DWORD, DWORD, HANDLE);
IMP BOOL    WINAPI WriteFile(HANDLE, const void*, DWORD, DWORD*, void*);
IMP BOOL    WINAPI ReadFile(HANDLE, void*, DWORD, DWORD*, void*);
IMP BOOL    WINAPI CloseHandle(HANDLE);
IMP DWORD   WINAPI GetFileAttributesA(const char*);
IMP DWORD   WINAPI GetCurrentProcessId(void);
IMP DWORD   WINAPI GetTickCount(void);
IMP BOOL    WINAPI CreateDirectoryA(const char*, void*);
IMP int     WINAPI lstrcmpiA(const char*, const char*);
IMP short   WINAPI GetAsyncKeyState(int);
IMP HWND    WINAPI GetForegroundWindow(void);
IMP DWORD   WINAPI GetWindowThreadProcessId(HWND, DWORD*);
IMP int     WINAPI GetKeyNameTextA(long, char*, int);
IMP UINT    WINAPI MapVirtualKeyA(UINT, UINT);
IMP int __cdecl wsprintfA(char*, const char*, ...);

#define VT(o) (*(void ***)(o))
void *memset(void *d, int c, unsigned n) { BYTE *p = d; while (n--) *p++ = (BYTE)c; return d; }
void *memcpy(void *d, const void *s, unsigned n) { BYTE *p = d; const BYTE *q = s; while (n--) *p++ = *q++; return d; }
int _fltused = 0;
static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void scpy(char *d, const char *s) { while ((*d++ = *s++)); }
static void scat(char *d, const char *s) { scpy(d + slen(d), s); }

static HMODULE g_self;
static char g_dir[300], g_ini[300], g_log[300];
static int g_dbglog;   /* [Debug] Log - detail lines (default off); version, hooks and errors are always logged */

static void logw(const char *msg)
{
    HANDLE f = CreateFileA(g_log, 4 /*FILE_APPEND_DATA*/, 3, 0, 4 /*OPEN_ALWAYS*/, 0x80, 0); DWORD w;
    if (f == (HANDLE)-1) return;
    WriteFile(f, msg, slen(msg), &w, 0); WriteFile(f, "\r\n", 2, &w, 0); CloseHandle(f);
}
static void dlogw(const char *msg) { if (g_dbglog) logw(msg); }

static void *hook_slot(void **vt, int idx, void *fn)
{
    void **slot = &vt[idx], *old = *slot; DWORD op;
    if (old == fn) return 0;
    VirtualProtect(slot, 4, 0x04, &op); *slot = fn; VirtualProtect(slot, 4, op, &op);
    return old;
}
static void set_slot(void **slot, void *fn)
{ DWORD op; VirtualProtect(slot, 4, 0x04, &op); *slot = fn; VirtualProtect(slot, 4, op, &op); }

/* readable memory? (no SEH without CRT) */
typedef struct { void *base, *abase; DWORD aprot, size, state, prot, type; } MBI;
/* v0.15: one stamp per 4 KB page (valid for 100 ms) instead of 16 regions: the entities are spread over far more regions, so nearly every
   check went to VirtualQuery, which cost up to 60 % of the slow frames. */
static BYTE g_pg[0x100000], g_pgen = 1; static DWORD g_rct;
static int rd(const void *p, DWORD n)
{
    MBI m; DWORD a = (DWORD)p, t = GetTickCount(), i, l, e;
    if (a < 0x10000 || a + n < a) return 0;
    if (t - g_rct > 100) { g_rct = t; if (!++g_pgen) { memset(g_pg, 0, sizeof(g_pg)); g_pgen = 1; } }
    l = (n ? a + n - 1 : a) >> 12;
    for (i = a >> 12; i <= l && g_pg[i] == g_pgen; i++) ;
    if (i > l) return 1;
    if (!VirtualQuery(p, &m, sizeof(m))) return 0;
    if (m.state != 0x1000 /*MEM_COMMIT*/ || (m.prot & 0x101) /*NOACCESS|GUARD*/ || !(m.prot & 0xEE)) return 0;
    i = (DWORD)m.base >> 12; e = i + (m.size >> 12);
    for (; i < e && i < 0x100000 && g_pg[i] != g_pgen; i++) g_pg[i] = g_pgen;
    return a + n <= (DWORD)m.base + m.size;
}
#define P32(p, o) (*(DWORD *)((BYTE *)(p) + (o)))
#define P8(p, o)  (*(BYTE *)((BYTE *)(p) + (o)))
#define PF(p, o)  (*(float *)((BYTE *)(p) + (o)))

/* ======================================================================= */
/* Configuration                                                             */
/* ======================================================================= */
static int g_en;   /* language: 0 = German, 1 = English (from EmberSight) */
#define TR(de, en) (g_en ? (en) : (de))
static struct { int key, visible, tab, nohlim, aimmode, aimrng, aimnear, aimang, aimmin, buff, bufpos, bufsz,
                dpd, dhp, das, dms, drg, dxp, lairnb, lairsp,
                asint, asslots,                                          /* v0.13: autosave */
                cmp, cmptown, cmplair, cmpitem, cmpmis, cmppos, cmpsz,   /* v0.13: compass bar */
                elch, elst, elmark, tname; } cfg;                               /* v0.13: elite enemies */
static const int buf_pct[] = { 60, 80, 100, 125, 150, 200 };
#define NBS 6
static const char *const buf_posn_l[2][6] = { { "RECHTS OBEN", "LINKS OBEN", "RECHTS MITTE", "LINKS MITTE", "RECHTS UNTEN", "LINKS UNTEN" },
    { "TOP RIGHT", "TOP LEFT", "MIDDLE RIGHT", "MIDDLE LEFT", "BOTTOM RIGHT", "BOTTOM LEFT" } };
#define buf_posn buf_posn_l[g_en]
#define NBP 6
#define HLIM_MAX 5000.0f            /* altitude limit while NO ALTITUDE LIMIT is on */
/* difficulty factors in percent, index DIF1 = 100 % */
static const short dif_f[] = { 25, 50, 75, 90, 100, 110, 125, 150, 200, 300, 500, 1000 };
#define NDIF 12
#define DIF1 4
static const int aim_rng[] = { 0, 100, 200, 400, 800, 1500 };    /* 0 = game value */
#define NAR 6
static const int aim_near[] = { 0, 0, 20, 50, 100, 200 };     /* index 0 = game value */
#define NANR 6
static const int aim_ang[] = { 0, 15, 30, 45, 90, 180 };      /* degrees, 0 = game value */
#define NAA 6
static const int aim_min[] = { 0, 10, 25, 50, 100 };
#define NAM 5
static const char *const aim_modes_l[2][5] = { { "STANDARD (BLICKRICHTUNG)", "NAECHSTES ZUERST", "FERNSTES ZUERST", "STAERKSTES (MEISTE HP)", "SCHWAECHSTES (WENIGSTE HP)" },
    { "DEFAULT (VIEW DIRECTION)", "NEAREST FIRST", "FARTHEST FIRST", "STRONGEST (MOST HP)", "WEAKEST (LEAST HP)" } };
#define aim_modes aim_modes_l[g_en]
#define NAMODE 5
static const short lt_f[] = { 100, 150, 200, 300, 500, 1000 };   /* lair speed in percent */
#define NLT 6
static const short as_min[] = { 0, 5, 10, 15, 20, 30 };          /* v0.13: autosave interval in minutes, 0 = off */
#define NASI 6
#define NASL 5                                                   /* 1..5 autosave files */
static const short el_ch[] = { 0, 2, 5, 10, 20, 35 };            /* v0.13: elite chance in percent */
#define NELC 6
static const struct { short hp, dmg, spd, xp; } el_f[] = { { 200, 125, 110, 200 }, { 300, 150, 120, 300 }, { 500, 200, 130, 500 } };   /* percent */
#define NELS 3
#define NSET 4                                                   /* v0.13: spell sets */
static int g_setkey[NSET];
static int g_cfx = -1, g_cfy = -1;                               /* v0.13: free position of the compass ([Compass] X/Y, 1/1000) */
static int g_as_last;                                            /* number of the last autosave file */

static int ini_int(const char *sec, const char *k, int def) { return (int)GetPrivateProfileIntA(sec, k, def, g_ini); }
static void ini_set(const char *sec, const char *k, int v) { char b[16]; wsprintfA(b, "%d", v); WritePrivateProfileStringA(sec, k, b, g_ini); }
static int clampi(int v, int n, int def) { return v < 0 || v >= n ? def : v; }

/* ---- statistics (the game has no counters of its own): session + total in [Statistics] ---- */
static int g_st_kills, g_st_souls, g_stt_kills, g_stt_souls; static double g_st_en, g_stt_en; static DWORD g_st_ms, g_stt_ms, g_st_saved;
static void stats_load(void)
{
    char b[24]; int i; double v = 0;
    g_stt_kills = ini_int("Statistics", "Kills", 0); g_stt_souls = ini_int("Statistics", "Souls", 0);
    g_stt_ms = (DWORD)ini_int("Statistics", "PlayTimeS", 0) * 1000;
    GetPrivateProfileStringA("Statistics", "Energy", "0", b, sizeof(b), g_ini);
    for (i = 0; b[i] >= '0' && b[i] <= '9'; i++) v = v * 10 + (b[i] - '0');
    g_stt_en = v;
}
static void stats_save(void)
{
    char b[24]; double e = g_stt_en + g_st_en; int hi = (int)(e / 1e9), lo = (int)(e - (double)hi * 1e9);
    ini_set("Statistics", "Kills", g_stt_kills + g_st_kills); ini_set("Statistics", "Souls", g_stt_souls + g_st_souls);
    ini_set("Statistics", "PlayTimeS", (int)((g_stt_ms + g_st_ms) / 1000));
    if (hi > 0) wsprintfA(b, "%d%09d", hi, lo); else wsprintfA(b, "%d", lo);
    WritePrivateProfileStringA("Statistics", "Energy", b, g_ini);
}

static int g_guard = 1, g_netlock;   /* v0.12: network game guard, 1 host / 2 client = world functions locked (net_tick) */
static int g_bfx = -1, g_bfy = -1;   /* v0.09: free position of the buff display ([Buffs] X/Y, 1/1000, -1 = preset) */
static void load_cfg(void)
{
    cfg.key = ini_int("ScaleUp", "Key", SU_KEY_DEF);
    cfg.tab = ini_int("Overlay", "Tab", 0);
    cfg.nohlim = ini_int("Dragon", "NoHeightLimit", 0);
    cfg.aimmode = clampi(ini_int("AutoTarget", "Mode", 0), NAMODE, 0);
    cfg.aimrng = clampi(ini_int("AutoTarget", "Range", 0), NAR, 0);
    cfg.aimnear = clampi(ini_int("AutoTarget", "NearRadius", 0), NANR, 0);
    cfg.aimang = clampi(ini_int("AutoTarget", "Angle", 0), NAA, 0);
    cfg.aimmin = clampi(ini_int("AutoTarget", "MinDistance", 0), NAM, 0);
    cfg.buff = ini_int("Buffs", "Display", 1);
    cfg.bufpos = clampi(ini_int("Buffs", "Position", 0), NBP, 0);
    cfg.bufsz = clampi(ini_int("Buffs", "Size", 2), NBS, 2);
    g_bfx = ini_int("Buffs", "X", -1); g_bfy = ini_int("Buffs", "Y", -1);   /* v0.09 */
    if (g_bfx < 0 || g_bfx > 1000 || g_bfy < 0 || g_bfy > 1000) g_bfx = g_bfy = -1;
    if (!ini_int("Overlay", "TabOrder", 0)) {   /* v0.02: tab SPELLS removed (old 6 -> 0, old 7 EXTRA -> 6, old 8 DBG -> 7) */
        if (cfg.tab == 6) cfg.tab = 0; else if (cfg.tab >= 7) cfg.tab--;
        ini_set("Overlay", "Tab", cfg.tab); ini_set("Overlay", "TabOrder", 1);
        WritePrivateProfileStringA("Spells", 0, 0, g_ini); }
    if (ini_int("Overlay", "TabOrder", 0) < 2) {   /* v0.04: new tab BOUNTY at 7, DBG moves to 8 */
        if (cfg.tab == 7) cfg.tab = 8;
        ini_set("Overlay", "Tab", cfg.tab); ini_set("Overlay", "TabOrder", 2); }
    if (ini_int("Overlay", "TabOrder", 0) < 3) {   /* v0.13: new tabs COMPASS, SPELLS, BESTIARY at 8..10, DBG moves to 11 */
        if (cfg.tab == 8) cfg.tab = 11;
        ini_set("Overlay", "Tab", cfg.tab); ini_set("Overlay", "TabOrder", 3); }
    cfg.dpd = clampi(ini_int("Difficulty", "DamageToPlayer", DIF1), NDIF, DIF1);
    cfg.dhp = clampi(ini_int("Difficulty", "EnemyHP", DIF1), NDIF, DIF1);
    cfg.das = clampi(ini_int("Difficulty", "EnemyAttackSpeed", DIF1), NDIF, DIF1);
    cfg.dms = clampi(ini_int("Difficulty", "EnemyMoveSpeed", DIF1), NDIF, DIF1);
    cfg.drg = clampi(ini_int("Difficulty", "EnemyRegen", DIF1), NDIF, DIF1);
    cfg.dxp = clampi(ini_int("Difficulty", "XPReward", DIF1), NDIF, DIF1);
    cfg.lairnb = ini_int("Difficulty", "LairsIgnoreTown", 0);
    cfg.lairsp = clampi(ini_int("Difficulty", "LairSpeed", 0), NLT, 0);
    /* v0.13 */
    cfg.asint = clampi(ini_int("Autosave", "AutosaveInterval", 0), NASI, 0); cfg.asslots = clampi(ini_int("Autosave", "AutosaveSlots", 2), NASL, 2);
    g_as_last = clampi(ini_int("Autosave", "Last", 0), NASL + 1, 0);
    cfg.cmp = ini_int("Compass", "Compass", 1); cfg.cmptown = ini_int("Compass", "CompassTown", 1); cfg.cmplair = ini_int("Compass", "CompassLairs", 1);
    cfg.cmpitem = ini_int("Compass", "CompassItems", 1); cfg.cmpmis = ini_int("Compass", "CompassMission", 1);
    cfg.cmppos = clampi(ini_int("Compass", "CompassPosition", 0), 2, 0); cfg.cmpsz = clampi(ini_int("Compass", "CompassSize", 2), NBS, 2);
    g_cfx = ini_int("Compass", "X", -1); g_cfy = ini_int("Compass", "Y", -1);
    if (g_cfx < 0 || g_cfx > 1000 || g_cfy < 0 || g_cfy > 1000) g_cfx = g_cfy = -1;
    cfg.elch = clampi(ini_int("Elite", "EliteChance", 0), NELC, 0); cfg.elst = clampi(ini_int("Elite", "EliteStrength", 1), NELS, 1); cfg.elmark = ini_int("Elite", "EliteMarker", 1); cfg.tname = ini_int("Bestiary", "EnemyNames", 1);
    { int k; char kn[8]; for (k = 0; k < NSET; k++) { wsprintfA(kn, "Key%d", k + 1); g_setkey[k] = ini_int("SpellSets", kn, 0); } }
    g_dbglog = ini_int("Debug", "Log", 0);
    g_guard = ini_int("Network", "Guard", 1);
}
static void bty_load(void);
static void init_paths(void)
{
    int i;
    GetModuleFileNameA(g_self, g_dir, 260);
    for (i = slen(g_dir); i > 0 && g_dir[i - 1] != 0x5C; i--) ;
    g_dir[i] = 0;
    scpy(g_ini, g_dir); scat(g_ini, SU_DIR);
    CreateDirectoryA(g_ini, 0);
    scpy(g_log, g_ini); scat(g_log, "\\scaleup.log");
    scat(g_ini, "\\scaleup.ini");
    { HANDLE f = CreateFileA(g_log, 0x40000000, 1, 0, 2 /*CREATE_ALWAYS*/, 0x80, 0); if (f != (HANDLE)-1) CloseHandle(f); }
    if (GetFileAttributesA(g_ini) == (DWORD)-1) {
        ini_set("ScaleUp", "Key", SU_KEY_DEF);
        WritePrivateProfileStringA("ScaleUp", "; Key", "virtual key code that opens the menu in EmberSight single mode, 122 = F11", g_ini);
    }
    load_cfg();
    stats_load();
    bty_load();
    logw("scaleup.dll v" SU_VER " geladen");
}

/* ======================================================================= */
/* Game access                                                               */
/* ======================================================================= */
#define APP_PTR   0x65AF70
static BYTE *g_app, *g_P, *g_U, *g_E, *g_H;

static int find_player(void)
{
    BYTE *a, *b, *list;
    g_P = g_U = g_E = g_H = 0;
    if (!rd((void *)APP_PTR, 4) || !(g_app = (BYTE *)P32(APP_PTR, 0)) || !rd(g_app, 0x80)) { g_app = 0; return 0; }
    if (!rd(g_app + 0x44, 4) || !(a = (BYTE *)P32(g_app, 0x44)) || !rd(a + 0x28, 4)) return 0;
    if (!(b = (BYTE *)P32(a, 0x28)) || !rd(b + 0x88, 4)) return 0;
    if (!(g_P = (BYTE *)P32(b, 0x88)) || !rd(g_P, 0x48)) { g_P = 0; return 0; }
    list = g_P + 0x30;
    if ((int)P32(list, 8) <= 0 || !rd((void *)P32(list, 0x14), 4)) return 0;
    g_U = ((BYTE *(__thiscall *)(void*))0x427C80)(list);
    if (!g_U || !rd(g_U, 0xFA0)) { g_U = 0; return 0; }
    g_E = (BYTE *)P32(g_U, 0xF94);
    if (!g_E || !rd(g_E, 0x124)) { g_E = 0; return 0; }
    g_H = (BYTE *)P32(g_E, 0xC8);
    if (g_H && !rd(g_H, 0x10)) g_H = 0;
    return 1;
}
/* v0.12: network game guard ([Network] Guard, default 1). Enemy values, lairs and invasions are not part of the game's
   net protocol and every player simulates his own share of the units, so changing them on one PC splits the worlds.
   Session = holder [App+0x18]: +0 server, or +4 client that is connected (+0x84). Same test as IsNetGame 0x46A3C0 without
   its "world is running" part, so the guard is already on while a network game loads. Both are freed by LeaveGame 0x46B090. */
static int net_state(void)   /* 1 host, 2 client, 0 = no network game (independent of the guard switch) */
{
    BYTE *h, *c;
    if (g_app && rd(g_app + 0x18, 4) && (h = (BYTE *)P32(g_app, 0x18)) && rd(h, 8)) {
        if (P32(h, 0)) return 1;
        if ((c = (BYTE *)P32(h, 4)) && rd(c + 0x84, 4) && P32(c, 0x84)) return 2;
    }
    return 0;
}
static void net_tick(void)
{
    static int last; int n = g_guard ? net_state() : 0;
    if (n != last) logw(n == 1 ? "Netzspiel (Host): Welt-Funktionen gesperrt" : n ? "Netzspiel (Client): Welt-Funktionen gesperrt" : "Netzspiel beendet: Welt-Funktionen wieder frei");
    g_netlock = last = n;
}
static const char *cur_area(void)   /* name of the current area: [[[App+0x1C]+0x38]+0xAC] */
{
    BYTE *a, *b; char *n;
    if (!g_app || !rd(g_app + 0x1C, 4) || !(a = (BYTE *)P32(g_app, 0x1C)) || !rd(a + 0x38, 4)) return 0;
    if (!(b = (BYTE *)P32(a, 0x38)) || !rd(b + 0xAC, 8) || !(n = (char *)P32(b, 0xAC)) || !rd(n, 1)) return 0;
    return n;
}

/* ---- hook helpers: redirect "call rel32" at 'at' (must call 'target') to fn ---- */
enum { HK_AIM, HK_DMG, HK_XP, HK_LAIR, HK_SOUL, HK_KILL, HK_KEYS, HK_N };
static int g_hk[HK_N];   /* 1 = hook active */
/* v0.03: next != 0 = place shared with the Roar Trainer (0x41619C, 0x43CA9D): a call that already points into another
   module (outside the EXE) is accepted and becomes *next, so both mods work in any load order */
static int patch_call(DWORD at, DWORD target, void *fn, DWORD *next, const char *name)
{
    BYTE *p = (BYTE *)at; DWORD op, cur; char b[96];
    cur = p[0] == 0xE8 ? at + 5 + *(int *)(p + 1) : 0;
    if (!cur || (cur != target && (!next || (cur >= 0x400000 && cur < 0x700000)))) { wsprintfA(b, "%s 0x%X: Bytes passen nicht (belegt?) - Funktion aus", name, at); logw(b); return 0; }
    if (next) *next = cur;
    VirtualProtect(p, 5, 0x40, &op); *(int *)(p + 1) = (int)((BYTE *)fn - (p + 5)); VirtualProtect(p, 5, op, &op);
    wsprintfA(b, cur == target ? "%s 0x%X aktiv" : "%s 0x%X aktiv (verkettet)", name, at); logw(b);
    return 1;
}

/* ---- souls -> Area::AddEnergy 0x513350 (call at 0x41619C, once per delivered soul): statistics only ---- */
typedef void (__thiscall *PFN_AE)(void*, float);
static DWORD g_soul_next = 0x513350;   /* v0.03: game or Roar Trainer (town factor) */
static void __fastcall hk_addenergy(void *area, void *edx, float e) { g_st_souls++; g_st_en += e; ((PFN_AE)g_soul_next)(area, e); }

/* ---- Auto target (keys AUTO TARGET / NEXT / PREVIOUS) ----------------------------------
   Player controller PC: 0x42BC60 collects candidates in list 0x65AAAC (+8 count, +0x14 array),
   search 0x406480 with U+0xE28 range, U+0xE2C near radius (all directions), U+0xE30 cone (degrees).
   Selection 0x42BAA0(PC, list): angle to view direction ascending, index PC+0x60.
   The call at 0x42BDC5 is redirected to hk_pick (default mode without filter -> original). */
typedef BYTE *(__thiscall *PFN_PICK)(void*, BYTE*);
static float aim_d2(BYTE *a, BYTE *b)
{
    float dx = PF(b, 0x144) - PF(a, 0x144), dy = PF(b, 0x148) - PF(a, 0x148), dz = PF(b, 0x14C) - PF(a, 0x14C);
    return dx * dx + dy * dy + dz * dz;
}
static float aim_hp(BYTE *e)
{
    BYTE *h;
    if (!rd(e + 0xC8, 4) || !(h = (BYTE *)P32(e, 0xC8)) || !rd(h, 0x10)) return 0;
    return PF(h, 8);
}
static float aim_key(BYTE *me, BYTE *e)   /* smaller = better */
{
    switch (cfg.aimmode) {
    case 1: return aim_d2(me, e);
    case 2: return -aim_d2(me, e);
    case 3: return -aim_hp(e);
    default: return aim_hp(e);
    }
}
static BYTE *__fastcall hk_pick(BYTE *pc, void *edx, BYTE *list)
{
    int n, i, j, idx; BYTE **it, *u, *me = 0;
    if ((!cfg.aimmode && !cfg.aimmin) || !rd(list, 0x18)) return ((PFN_PICK)0x42BAA0)(pc, list);
    n = (int)P32(list, 8); it = (BYTE **)P32(list, 0x14);
    if (n <= 0 || n > 4096 || !rd(it, n * 4)) return ((PFN_PICK)0x42BAA0)(pc, list);
    if ((u = ((BYTE *(__thiscall *)(void*))0x427C80)(pc + 0x30)) != 0) me = ((BYTE *(__thiscall *)(void*))0x415320)(u);
    if (!me || !rd(me, 0x150)) return ((PFN_PICK)0x42BAA0)(pc, list);
    if (cfg.aimmin) {                               /* drop targets that are too close (only if at least one remains) */
        float m2 = (float)aim_min[cfg.aimmin] * (float)aim_min[cfg.aimmin];
        for (i = j = 0; i < n; i++) if (it[i] && rd(it[i], 0x150) && aim_d2(me, it[i]) >= m2) j++;
        if (j > 0) { for (i = j = 0; i < n; i++) if (it[i] && rd(it[i], 0x150) && aim_d2(me, it[i]) >= m2) it[j++] = it[i]; P32(list, 8) = n = j; }
    }
    if (!cfg.aimmode) return ((PFN_PICK)0x42BAA0)(pc, list);
    for (i = 1; i < n; i++) {                       /* insertion sort by key */
        BYTE *e = it[i]; float k = aim_key(me, e);
        for (j = i - 1; j >= 0 && aim_key(me, it[j]) > k; j--) it[j + 1] = it[j];
        it[j + 1] = e;
    }
    idx = (int)P32(pc, 0x60);
    return idx >= 0 && idx < n ? it[idx] : it[0];
}
/* search values set every frame; "GAME" restores the remembered game value */
static void aim_field(int k, int off, int on, float v)
{
    static BYTE *au[3]; static float sv[3];
    if (au[k] && au[k] != g_U) au[k] = 0;            /* other player / new level: reset nothing */
    if (on) { if (!au[k]) { sv[k] = PF(g_U, off); au[k] = g_U; } if (PF(g_U, off) != v) PF(g_U, off) = v; }
    else if (au[k]) { PF(g_U, off) = sv[k]; au[k] = 0; }
}
static void apply_aim(void)
{
    aim_field(0, 0xE28, cfg.aimrng > 0, (float)aim_rng[cfg.aimrng]);
    aim_field(1, 0xE2C, cfg.aimnear > 0, (float)aim_near[cfg.aimnear]);
    aim_field(2, 0xE30, cfg.aimang > 0, (float)aim_ang[cfg.aimang]);
}

/* ---- altitude limit: U+0xE1C = max height above ground (from type descriptor +0x2C, never written at runtime);
   clamps at 0x417C51 (Q/A target U+0xE20), 0x4176B5 (climb brake) ---- */
static void height_tick(void)
{
    static BYTE *hU; static float hbase;
    float c;
    if (!g_U || !rd(g_U + 0xE1C, 12)) return;
    c = PF(g_U, 0xE1C);
    if (g_U != hU) { hU = g_U; hbase = 0; }
    if (cfg.nohlim) { if (c != HLIM_MAX) { char m[64]; hbase = c; PF(g_U, 0xE1C) = HLIM_MAX; wsprintfA(m, "Hoehe: Max %d -> %d", (int)c, (int)HLIM_MAX); logw(m); } }
    else if (hbase > 0) {                               /* switched off: restore, pull the target back into range */
        if (c == HLIM_MAX) PF(g_U, 0xE1C) = hbase;
        if (PF(g_U, 0xE20) > hbase) PF(g_U, 0xE20) = hbase;
        hbase = 0; }
}

/* ======================================================================= */
/* Enemies, damage, XP, kills                                                */
/* ======================================================================= */
/* Enemies: entity hash table [App+0x50]+4 (+0x10 buckets, +0x14 count; node +0 next, +4 {id, E}).
   Units (E+0xC4) alive, not own side, not civilian (2). */
static BYTE *g_al[256];
static int area_list(BYTE ***out)
{
    BYTE *h, **bk; int nb, b, n = 0, guard = 0, side;
    *out = g_al;
    if (!g_app || !g_E || !rd(g_app + 0x50, 4) || !(h = (BYTE *)P32(g_app, 0x50))) return 0;
    h += 4; side = (int)P32(g_E, 0x120);
    if (!rd(h, 0x18) || (nb = (int)P32(h, 0x14)) <= 0 || nb > 65536 || !(bk = (BYTE **)P32(h, 0x10)) || !rd(bk, nb * 4)) return 0;
    for (b = 0; b < nb && n < 256; b++) {
        BYTE *nd = bk[b];
        while (nd && rd(nd, 8) && guard++ < 100000 && n < 256) {
            BYTE *it = (BYTE *)P32(nd, 4), *e; int s;
            if (it && rd(it, 8) && (e = (BYTE *)P32(it, 4)) && rd(e, 0x150) && (P32(e, 8) & 8) && !(P32(e, 8) & 0x20) && e != g_E
                && P32(e, 0xC4) && P32(e, 0xC8) && (s = (int)P32(e, 0x120)) != side && s != 2 && !((BYTE (__thiscall *)(void*))0x43BD50)(e))
                g_al[n++] = e;
            nd = (BYTE *)P32(nd, 0);
        }
    }
    return n;
}
static int ent_level(BYTE *e)   /* unit level U+0xE44 (1 = no star), U = [E+0xC4] */
{
    BYTE *u;
    if (!rd(e + 0xC4, 4) || !(u = (BYTE *)P32(e, 0xC4)) || !rd(u + 0xE40, 0xC)) return 0;
    return (int)P32(u, 0xE44);
}

/* ---- v0.13: access to unit types, forces and game text ---- */
static float fsqrt(float x) { float r; __asm__("sqrtss %1, %0" : "=x"(r) : "x"(x)); return r; }
static float fatan2(float y, float x) { float r; __asm__("fpatan" : "=t"(r) : "0"(x), "u"(y) : "st(1)"); return r; }
static float awrap(float a) { while (a > 3.14159265f) a -= 6.2831853f; while (a < -3.14159265f) a += 6.2831853f; return a; }
static int in_world(void) { return g_U && rd(g_app + 0xA8, 8) && P32(g_app, 0xA8) == P32(g_app, 0xAC); }   /* game world runs (no game menu, no loading) */
static int is_dead(BYTE *e) { return ((BYTE (__thiscall *)(void*))0x43BD50)(e) != 0; }
static int type_num(void) { BYTE *db; return g_app && rd(g_app + 0x4C, 4) && (db = (BYTE *)P32(g_app, 0x4C)) && rd(db, 4) && (int)P32(db, 0) > 0 && (int)P32(db, 0) <= 4096 ? (int)P32(db, 0) : 0; }
static BYTE *type_get(int i)   /* type info TI, 0 = no such type */
{
    BYTE *t;
    if (i < 0 || i >= type_num()) return 0;
    t = ((BYTE *(__thiscall *)(void*, int))0x446DF0)((void *)P32(g_app, 0x4C), i);
    return t && rd(t, 0xC4) ? t : 0;
}
static const char *type_name(int i) { BYTE *t = type_get(i); const char *n = t ? (const char *)P32(t, 0) : 0; return n && rd(n, 2) && n[0] ? n : "?"; }
static BYTE *force_get(int i)   /* force table [App+0x58]: +8 count, +0x14 array */
{
    BYTE *f, **a;
    if (!g_app || !rd(g_app + 0x58, 4) || !(f = (BYTE *)P32(g_app, 0x58)) || !rd(f, 0x18) || i < 0 || i >= (int)P32(f, 8) || !(a = (BYTE **)P32(f, 0x14))) return 0;
    return rd(a + i, 4) && a[i] && rd(a[i], 0x74) ? a[i] : 0;
}
static const char *force_name(int i) { BYTE *f = force_get(i); const char *n = f ? (const char *)P32(f, 0) : 0; return n && rd(n, 2) && n[0] ? n : "?"; }
static int force_find(const char *n) { int i; for (i = 0; i < 4096 && force_get(i); i++) if (!lstrcmpiA(force_name(i), n)) return i; return -1; }
static const char *gstr(const char *id) { const char *p = ((const char *(__thiscall *)(void*, const char*))0x5087B0)((void *)P32(g_app, 0x54), id); return p && rd(p, 1) ? p : ""; }
/* game text (code page 1252) -> overlay font: umlauts as two letters, unknown characters dropped; line = 1: only the first line */
static void gtext(char *o, int cap, const char *p, int line)
{
    int n = 0;
    for (; *p && n < cap - 3; p++) {
        BYTE c = (BYTE)*p; const char *r = 0;
        if (line && (c == '\r' || c == '\n')) break;
        if (c == 0xE4 || c == 0xC4) r = "AE"; else if (c == 0xF6 || c == 0xD6) r = "OE"; else if (c == 0xFC || c == 0xDC) r = "UE"; else if (c == 0xDF) r = "SS";
        else if (c == 0x91 || c == 0x92 || c == 0xB4) r = "'"; else if (c == 0x96 || c == 0x97) r = "-";
        if (r) while (*r) o[n++] = *r++; else if (c < 0x80) o[n++] = (char)c;
    }
    o[n] = 0;
}
static void type_label(char *o, int cap, const char *n)   /* BigEarther -> BIG EARTHER */
{
    int i, k = 0;
    for (i = 0; n[i] && k < cap - 2; i++) {
        char c = n[i] == '_' || n[i] == '-' ? ' ' : n[i];
        if (i && c >= 'A' && c <= 'Z' && n[i - 1] >= 'a' && n[i - 1] <= 'z') o[k++] = ' ';
        o[k++] = c;
    }
    o[k] = 0;
}
/* message over the game (menu closed), e.g. for the spell set keys */
static char g_hmsg[72]; static DWORD g_hmsgt;
static int hmsg_on(void) { return g_hmsgt && (int)(g_hmsgt - GetTickCount()) > 0; }

/* ---- v0.13: elite enemies. No own list of units: a unit is elite when a hash of its entity ID (E+0xB4, kept in savegames) is below
   the chance, so the same enemies are elite again after loading. Only normal monsters: side 3, XP > 0, no mission unit (type +0xC0),
   type HP <= 600. HP and move speed are set in diff_tick, damage in hk_udmg, XP in hk_killxp, bounty in bty_kill. ---- */
static int el_is(BYTE *e)
{
    BYTE *t, *v; DWORD h;
    if (!cfg.elch || g_netlock || !e || e == g_E || !rd(e, 0x150) || P32(e, 0x120) != 3 || !P32(e, 0xC4)) return 0;
    h = P32(e, 0xB4) * 2654435761u; h ^= h >> 15; h *= 0x85EBCA6Bu; h ^= h >> 13;
    if (h % 100 >= (DWORD)el_ch[cfg.elch]) return 0;
    if (!(t = type_get((int)P32(e, 0xB8))) || P8(t, 0xC0) || !(v = (BYTE *)P32(t, 0x20)) || !rd(v, 12)) return 0;
    return PF(v, 8) > 0 && PF(v, 0) > 0 && PF(v, 0) <= 600;
}
static struct { BYTE *e; DWORD id; int vis; } g_el[48]; static int g_nel;   /* elites near the player (diff_tick), for the marker */
static struct { BYTE *e; DWORD id, t; } g_lh, g_tn;   /* v0.14: unit last hit by the player / unit whose name is shown (t = time of the hit / 1 = in sight) */
static int g_tntype = -1, g_eshud;   /* v0.14: type of the last named unit (bestiary); EmberSight hides the game HUD (hub open) */
static BYTE *g_vic;          /* unit whose HP object takes damage right now (hk_hpdmg) */
static DWORD g_hitt;         /* time of the last hit on the player */

/* ---- v0.04: bounty + challenges. Kills come from hk_die, hits on the player from hk_udmg; rewards are queued
   and paid in do_requests (game thread, outside Begin/EndScene) like the trainer does:
   XP 0x43D000(E, float), character points P::Get 0x429680 / Set 0x4296B0, crystals P::AddMagicStone 0x429B80(type) ---- */
enum { CH_COMBO, CH_CLEAN, CH_ELITE, NCHT };
enum { RW_XP, RW_SP, RW_CRY, NRW };
#define NCH 3
static struct { int str, hud, pos, sz, fx, fy, stage, kills, done;   /* fx/fy: free position in 1/1000 of the screen, -1 = preset pos */ int ct[NCH], cl[NCH], cr[NCH], cp[NCH]; } bty;   /* str: 0 off, 1 low, 2 normal, 3 high */
static DWORD g_ck[NCH][8];                  /* combo: times of the last kills, newest first */
static int g_rw_xp, g_rw_sp, g_rw_cry;      /* pending rewards */
static char g_bmsg[64]; static DWORD g_bmsgt;   /* HUD message shown until this tick */
/* v0.06: EmberSight overlay mouse (render pixels) for dragging the bounty display */
static int g_om, g_omx, g_omy, g_obtn, g_oover, g_orw, g_orh, g_bdrag, g_bprev, g_bdx, g_bdy;
/* v0.09: buff display free position ([Buffs] X/Y, 1/1000, -1 = preset), example display while moving, press edge of the overlay mouse */
static int g_bpv, g_opress, g_olast;
static DWORD g_rnd;
static int rnd(int n) { g_rnd = g_rnd * 1103515245u + 12345u; return (int)((g_rnd >> 16) % (DWORD)n); }
static const struct { char n, t; } ch_combo[3] = { { 3, 10 }, { 5, 15 }, { 8, 20 } };   /* n kills within t seconds */
static const char ch_clean[3] = { 5, 10, 20 }, ch_elite[3] = { 1, 2, 3 };   /* v0.05: star enemies are rare */
static const short bty_pct[] = { 40, 50, 60, 70, 80, 100, 125, 150 };      /* size of the bounty display */
#define NBTS 8
static int ch_need(int i) { int l = bty.cl[i]; return bty.ct[i] == CH_COMBO ? ch_combo[l].n : bty.ct[i] == CH_CLEAN ? ch_clean[l] : ch_elite[l]; }
static int bty_need(void) { int n = 25 + 15 * (bty.stage - 1); return n > 150 ? 150 : n; }
static int plv(void) { int L = g_E ? ent_level(g_E) : 1; return L < 1 ? 1 : L > 50 ? 50 : L; }
/* reward amount for a challenge of level d (0..2); points and crystals: low 1/1/2, normal 1/2/3, high 2/3/5 */
static int rw_amount(int type, int d)
{
    int m = bty.str;
    if (type == RW_XP) return 250 * (d + 1) * m * plv();
    return ((d + 1) * m + 1) / 2;
}
static void rw_text(char *o, int type, int n)
{
    if (type == RW_XP) wsprintfA(o, "+%d XP", n);
    else if (type == RW_SP) wsprintfA(o, n == 1 ? TR("+%d SKILLPUNKT", "+%d SKILL POINT") : TR("+%d SKILLPUNKTE", "+%d SKILL POINTS"), n);
    else wsprintfA(o, n == 1 ? TR("+%d KRISTALL", "+%d CRYSTAL") : TR("+%d KRISTALLE", "+%d CRYSTALS"), n);
}
static void rw_add(int type, int n) { if (type == RW_XP) g_rw_xp += n; else if (type == RW_SP) g_rw_sp += n; else g_rw_cry += n; }
static void bty_save(void)
{
    int i; char k[4];
    ini_set("Bounty", "Stage", bty.stage); ini_set("Bounty", "Kills", bty.kills); ini_set("Bounty", "Done", bty.done);
    for (i = 0; i < NCH; i++) { wsprintfA(k, "C%d", i + 1); ini_set("Bounty", k, bty.ct[i] + bty.cl[i] * 10 + bty.cr[i] * 100 + (bty.ct[i] == CH_COMBO ? 0 : bty.cp[i]) * 1000); }
}
static void ch_new(int i)
{
    int t, k;
    for (;;) { t = rnd(NCHT); for (k = 0; k < NCH; k++) if (k != i && bty.ct[k] == t) break; if (k == NCH) break; }   /* one of each kind */
    bty.ct[i] = t; bty.cl[i] = rnd(3); bty.cr[i] = rnd(NRW); bty.cp[i] = 0;
    for (k = 0; k < 8; k++) g_ck[i][k] = 0;
}
static void bty_load(void)
{
    int i; char k[4];
    g_rnd = GetTickCount();
    bty.str = clampi(ini_int("Bounty", "Strength", 2), 4, 2); bty.hud = ini_int("Bounty", "HUD", 1);
    bty.pos = clampi(ini_int("Bounty", "Position", cfg.bufpos ^ 1), NBP, cfg.bufpos ^ 1);   /* default: opposite of the buffs */
    bty.sz = clampi(ini_int("Bounty", "Size", 4), NBTS, 4);
    bty.fx = ini_int("Bounty", "X", -1); bty.fy = ini_int("Bounty", "Y", -1);
    if (bty.fx < 0 || bty.fx > 1000 || bty.fy < 0 || bty.fy > 1000) bty.fx = bty.fy = -1;
    bty.stage = ini_int("Bounty", "Stage", 1); if (bty.stage < 1) bty.stage = 1;
    bty.kills = ini_int("Bounty", "Kills", 0); if (bty.kills < 0) bty.kills = 0;
    bty.done = ini_int("Bounty", "Done", 0);
    for (i = 0; i < NCH; i++) bty.ct[i] = -1;
    for (i = 0; i < NCH; i++) {
        int v; wsprintfA(k, "C%d", i + 1); v = ini_int("Bounty", k, -1);
        if (v < 0 || v % 10 >= NCHT || v / 10 % 10 > 2 || v / 100 % 10 >= NRW) { ch_new(i); continue; }
        bty.ct[i] = v % 10; bty.cl[i] = v / 10 % 10; bty.cr[i] = v / 100 % 10; bty.cp[i] = v / 1000;
        if (bty.cp[i] >= ch_need(i)) bty.cp[i] = 0;
    }
}
static int ch_combo_now(int i)   /* kills inside the combo window right now */
{
    DWORD now = GetTickCount(), w = (DWORD)ch_combo[bty.cl[i]].t * 1000; int k, c = 0;
    for (k = 0; k < 8 && g_ck[i][k] && now - g_ck[i][k] <= w; k++) c++;
    return c;
}
static void bty_msg(const char *head, const char *rw) { wsprintfA(g_bmsg, "%s: %s", head, rw); g_bmsgt = GetTickCount() + 5000; }
static void bty_kill(BYTE *e)
{
    DWORD now = GetTickCount(); int i, n, el = el_is(e); char r[48];
    if (!bty.str) return;
    if ((bty.kills += el ? 3 : 1) >= bty_need()) {   /* v0.13: an elite enemy counts three times */
        int sp = bty.str + 1, xp = 500 * bty.str * plv(); char r2[24];
        g_rw_sp += sp; g_rw_xp += xp; bty.kills = 0; bty.stage++; bty.done++;
        rw_text(r, RW_SP, sp); rw_text(r2, RW_XP, xp); scat(r, " "); scat(r, r2);
        bty_msg(TR("BOUNTY ERFUELLT", "BOUNTY DONE"), r); bty_save();
    }
    for (i = 0; i < NCH; i++) {
        int t = bty.ct[i], done = 0;
        if (t == CH_COMBO) { int k; for (k = 7; k > 0; k--) g_ck[i][k] = g_ck[i][k - 1]; g_ck[i][0] = now; done = (bty.cp[i] = ch_combo_now(i)) >= ch_need(i); }
        else if (t == CH_CLEAN || el || ent_level(e) >= 2) done = ++bty.cp[i] >= ch_need(i);
        if (done) {
            n = rw_amount(bty.cr[i], bty.cl[i]); rw_add(bty.cr[i], n); rw_text(r, bty.cr[i], n);
            bty_msg(TR("CHALLENGE ERFUELLT", "CHALLENGE DONE"), r); bty.done++; ch_new(i); bty_save();
        }
    }
}
static void bty_hit(void) { int i; for (i = 0; i < NCH; i++) if (bty.ct[i] == CH_CLEAN) bty.cp[i] = 0; }
static void bty_pay(void)   /* do_requests: pending rewards to the player */
{
    if (!(g_rw_xp || g_rw_sp || g_rw_cry) || !find_player() || !g_E) return;
    if (g_rw_xp) ((void (__thiscall *)(void*, float))0x43D000)(g_E, (float)g_rw_xp);
    if (g_rw_sp) ((void (__thiscall *)(void*, int))0x4296B0)(g_P, ((int (__thiscall *)(void*))0x429680)(g_P) + g_rw_sp);
    while (g_rw_cry > 0) { ((void (__thiscall *)(void*, int))0x429B80)(g_P, 1 + rnd(3)); g_rw_cry--; }
    g_rw_xp = g_rw_sp = 0;
}

/* damage to units: call 0x43CA9D (U::0x4221F0, return value = final damage) -> hk_udmg: only damage to the player */
typedef float (__thiscall *PFN_UDMG)(void*, int, float, int, int, void*, int, int);
static DWORD g_udmg_next = 0x4221F0;   /* v0.03: game or Roar Trainer (damage x / one hit) */
static float __fastcall hk_udmg(BYTE *u, void *edx, int a1, float a2, int a3, int a4, void *att, int a6, int a7)
{
    float r = ((PFN_UDMG)g_udmg_next)(u, a1, a2, a3, a4, att, a6, a7);
    if (u && u == g_U && r > 0 && cfg.dpd != DIF1) r *= dif_f[cfg.dpd] / 100.0f;
    if (u && u == g_U && r > 0 && cfg.elch) {   /* v0.13: hit by an elite enemy (or its missile: owner chain +0x98) */
        BYTE *a = (BYTE *)att; int i;
        for (i = 0; i < 16 && a && rd(a + 0x98, 4) && P32(a, 0x98); i++) a = (BYTE *)P32(a, 0x98);
        if (a && el_is(a)) r *= el_f[cfg.elst].dmg / 100.0f;
    }
    if (u && u == g_U && r > 0) { bty_hit(); g_hitt = GetTickCount(); }
    return r;
}
/* XP reward: on death (0x446140) each living damage dealer gets its share via 0x4463F8 "call 0x43D000"
   (ecx = E_dealer, float share) -> hk_killxp, x factor when the dealer is the player */
static void __fastcall hk_killxp(BYTE *e, void *edx, float x)
{
    if (e && e == g_E && cfg.dxp != DIF1) x *= dif_f[cfg.dxp] / 100.0f;
    if (e && e == g_E && g_vic && el_is(g_vic)) x *= el_f[cfg.elst].xp / 100.0f;   /* v0.13 */
    ((void (__thiscall *)(void*, float))0x43D000)(e, x);
}
/* kills: HP object damage 0x446140 (VTable slot 0x61D2D4) remembers the attacker; death finalisation call 0x446737
   -> 0x440BC0(E_victim) runs once per death. Attacker chain E+0x98 up to the dragon. */
static BYTE *g_att;
typedef int (__thiscall *PFN_HPD)(void*, void*, float, float);
static int __fastcall hk_hpdmg(void *hp, void *edx, BYTE *att, float d, float x)
{
    BYTE *o = g_att, *v = g_vic; int r;
    g_att = att; g_vic = hp && rd((BYTE *)hp + 4, 4) ? (BYTE *)P32(hp, 4) : 0;   /* v0.13: H+4 = unit */
    if (cfg.tname && d > 0 && g_vic && g_vic != g_E && att && rd(g_vic, 0x150)) {   /* v0.14: hit by the dragon (owner chain +0x98) */
        BYTE *a = att; int i;
        for (i = 0; i < 16 && a && rd(a + 0x98, 4) && P32(a, 0x98); i++) a = (BYTE *)P32(a, 0x98);
        if (a == g_E) { g_lh.e = g_vic; g_lh.id = P32(g_vic, 0xB4); g_lh.t = GetTickCount(); }
    }
    r = ((PFN_HPD)0x446140)(hp, att, d, x); g_att = o; g_vic = v; return r;
}
static void __fastcall hk_die(BYTE *e, void *edx)
{
    BYTE *a = g_att; int i;
    for (i = 0; i < 16 && a && rd(a + 0x98, 4) && P32(a, 0x98); i++) a = (BYTE *)P32(a, 0x98);
    if (a && g_E && a == g_E && e && e != g_E && rd(e + 0x120, 4) && P32(e, 0x120) != 1 && rd(e + 0xC4, 4) && P32(e, 0xC4)) { g_st_kills++; bty_kill(e); }
    ((void (__thiscall *)(void*))0x440BC0)(e);
}
static int patch_kills(void)
{
    DWORD *vs = (DWORD *)0x61D2D4; DWORD op;
    if (*vs != 0x446140) { logw("Kill-Zaehler 0x61D2D4: belegt - Funktion aus"); return 0; }
    if (!patch_call(0x446737, 0x440BC0, (void *)hk_die, 0, "Kill-Zaehler")) return 0;
    VirtualProtect(vs, 4, 0x04, &op); *vs = (DWORD)hk_hpdmg; VirtualProtect(vs, 4, op, &op);
    return 1;
}

/* ---- difficulty: enemies every 0.5 s: max HP = type MaxHP ([TI+0x20][0]) * (1 + 0.5 * (level - 1)) * factor
   (HP kept in proportion), attack speed U+0xC7C, move speed U+0xC84, regeneration factor H+0x14 set when they are
   at 1.0 or at the previous factor (values changed by buffs are left alone). All at 100 % = no writes. ---- */
#define DFABS(v) ((v) < 0 ? -(v) : (v))
static void diff_save(void)
{
    ini_set("Difficulty", "DamageToPlayer", cfg.dpd); ini_set("Difficulty", "EnemyHP", cfg.dhp); ini_set("Difficulty", "EnemyAttackSpeed", cfg.das);
    ini_set("Difficulty", "EnemyMoveSpeed", cfg.dms); ini_set("Difficulty", "EnemyRegen", cfg.drg); ini_set("Difficulty", "XPReward", cfg.dxp);
}
static void diff_tick(void)
{
    static DWORD last; static float php = 1, pas = 1, pms = 1, prg = 1, peh = 1, pes = 1;   /* v0.13: peh/pes = elite factors of the last pass, 1 = off */
    float fhp = dif_f[cfg.dhp] / 100.0f, fas = dif_f[cfg.das] / 100.0f, fms = dif_f[cfg.dms] / 100.0f, frg = dif_f[cfg.drg] / 100.0f;
    float feh = cfg.elch ? el_f[cfg.elst].hp / 100.0f : 1, fes = cfg.elch ? el_f[cfg.elst].spd / 100.0f : 1;
    static struct { BYTE *e; DWORD id; int vis; } old[48]; int on, q;
    DWORD now = GetTickCount(); BYTE **l; int n, i;
    if (g_netlock) { php = pas = pms = prg = peh = pes = 1; g_nel = 0; return; }   /* v0.12: the units of a network game are new, nothing to restore */
    if (!g_U || !g_E || now - last < 500) return;
    last = now;
    if (fhp == 1 && php == 1 && fas == 1 && pas == 1 && fms == 1 && pms == 1 && frg == 1 && prg == 1 && feh == 1 && peh == 1) { g_nel = 0; return; }
    n = area_list(&l); on = g_nel; memcpy(old, g_el, sizeof(old)); g_nel = 0;
    for (i = 0; i < n; i++) {
        BYTE *e = l[i], *u = (BYTE *)P32(e, 0xC4), *h = (BYTE *)P32(e, 0xC8), *ti, *tv; float v, tm; int el = el_is(e);
        if (!rd(u + 0xC7C, 0xC) || !rd(h, 0x18)) continue;
        if ((!(fhp == 1 && php == 1) || el || peh != 1) && (ti = ((BYTE *(__thiscall *)(void*))0x43BD30)(e)) && rd(ti + 0x20, 4) && (tv = (BYTE *)P32(ti, 0x20)) && rd(tv, 4)) {
            int L = ent_level(e); float base = PF(tv, 0) * (1.0f + 0.5f * (float)((L >= 1 && L <= 100 ? L : 1) - 1)), tg = base * fhp * (el ? feh : 1), mx = PF(h, 0xC);
            /* v0.13: with 100 % enemy HP only elites are changed, and units that were elite before (HP = old elite value) are set back */
            if (el || !(fhp == 1 && php == 1) || DFABS(mx - base * peh) < 0.5f)
                if (base > 0 && mx > 0 && PF(h, 8) > 0 && DFABS(mx - tg) > 0.5f) { PF(h, 8) = PF(h, 8) / mx * tg; PF(h, 0xC) = tg; }
        }
        v = PF(u, 0xC7C); if (v != fas && (DFABS(v - pas) < 1e-4f || DFABS(v - 1.0f) < 1e-4f)) PF(u, 0xC7C) = fas;
        v = PF(u, 0xC84); tm = el ? fms * fes : fms;
        if (v != tm && (DFABS(v - pms) < 1e-4f || DFABS(v - 1.0f) < 1e-4f || (peh != 1 && DFABS(v - pms * pes) < 1e-4f))) PF(u, 0xC84) = tm;
        v = PF(h, 0x14);  if (v != frg && (DFABS(v - prg) < 1e-4f || DFABS(v - 1.0f) < 1e-4f)) PF(h, 0x14) = frg;
        if (el && cfg.elmark && g_nel < 48 && rd(e, 0x150)) {
            float dx = PF(e, 0x144) - PF(g_E, 0x144), dy = PF(e, 0x148) - PF(g_E, 0x148);
            if (dx * dx + dy * dy < 160000.0f) {
                g_el[g_nel].e = e; g_el[g_nel].id = P32(e, 0xB4); g_el[g_nel].vis = 0;
                for (q = 0; q < on; q++) if (old[q].e == e && old[q].id == g_el[g_nel].id) g_el[g_nel].vis = old[q].vis;
                g_nel++; }
        }
    }
    php = fhp; pas = fas; pms = fms; prg = frg; peh = feh; pes = fes;
}
/* ---- invasions. GlobalWorld G = [App+0x1C]: +0x38 current Area*. Area: +0xAC name, +0x58/+0x64 linked areas,
   Area::Invasion 0x518EE0 (thiscall, int size 0..2, Area *source) queues the monsters (from the source area's lairs);
   0x512EE0(area) = sum of lair product counts (> 0 = can deliver monsters). Console "Invasion n" = 0x51B590(int*). ---- */
static BYTE *inv_area(void)
{
    BYTE *g;
    if (!g_app || !rd(g_app + 0x1C, 4) || !(g = (BYTE *)P32(g_app, 0x1C)) || !rd(g + 0x38, 4)) return 0;
    g = (BYTE *)P32(g, 0x38);
    return g && rd(g, 0x1B8) ? g : 0;
}
static int inv_start(int idx)   /* 1 = from a neighbour with lairs, 0 = console way (random neighbour), -1 = not in game */
{
    BYTE *a = inv_area(), **nb, *c[32]; int n, i, nc = 0;
    if (!a || !g_U || idx < 0 || idx > 2) return -1;
    n = (int)P32(a, 0x58); nb = (BYTE **)P32(a, 0x64);
    if (n > 0 && n <= 64 && rd(nb, n * 4))
        for (i = 0; i < n && nc < 32; i++) if (nb[i] && rd(nb[i], 0x1B8) && ((int (__thiscall *)(void*))0x512EE0)(nb[i]) > 0) c[nc++] = nb[i];
    if (nc) { ((void (__thiscall *)(void*, int, void*))0x518EE0)(a, idx, c[GetTickCount() % (DWORD)nc]); return 1; }
    { int v = idx; ((void (__cdecl *)(int*))0x51B590)(&v); }
    return 0;
}
/* ---- lairs. New lairs come only from the .lair sites of an area (Area::UpdateLairs 0x518D00); a living town blocks it
   for the whole area: 0x518DE6 "je" 74 1C -> EB 1C lifts that. Lair types = unit types with lair block [desc+0x80] != 0
   (+4 ProductionTime, +8 MonsterHoursToBuild, +0xC ProductRespawnDelay; the speed divides them, originals kept).
   v0.02: building a lair type here is in the Roar Trainer again. ---- */
static int g_lt[128], g_nlt; static BYTE *g_ltdb;
static float g_lorig[128][3]; static int g_lapplied = 100;
static int lair_types(void)   /* refresh the list when the type DB changes */
{
    BYTE *db, *d; int n, i;
    if (!g_app || !rd(g_app + 0x4C, 4) || !(db = (BYTE *)P32(g_app, 0x4C)) || !rd(db, 4)) return g_nlt = 0;
    if (db == g_ltdb && g_nlt) return g_nlt;
    g_ltdb = db; g_nlt = 0; g_lapplied = 100;
    n = (int)P32(db, 0); if (n <= 0 || n > 4096) return 0;
    for (i = 0; i < n && g_nlt < 128; i++) {
        d = ((BYTE *(__thiscall *)(void*, int))0x446DF0)(db, i);
        if (d && rd(d + 0x80, 4) && P32(d, 0x80) && rd((void *)P32(d, 0x80), 0x10) && rd(d, 4) && rd((void *)P32(d, 0), 2)) {
            BYTE *l = (BYTE *)P32(d, 0x80);
            g_lorig[g_nlt][0] = PF(l, 4); g_lorig[g_nlt][1] = PF(l, 8); g_lorig[g_nlt][2] = PF(l, 0xC);
            g_lt[g_nlt++] = i;
        }
    }
    return g_nlt;
}
static void lair_tick(void)
{
    static int lastnb = -1; BYTE *p = (BYTE *)0x518DE6; int k, nb = cfg.lairnb && !g_netlock, f = g_netlock ? 100 : lt_f[cfg.lairsp];   /* v0.12: game values in a network game */
    if (g_hk[HK_LAIR] && nb != lastnb && (p[0] == 0x74 || p[0] == 0xEB) && p[1] == 0x1C) {
        DWORD op; VirtualProtect(p, 1, 0x40, &op); p[0] = nb ? 0xEB : 0x74; VirtualProtect(p, 1, op, &op); lastnb = nb;
    }
    if (!g_U || !lair_types() || f == g_lapplied) return;
    for (k = 0; k < g_nlt; k++) {
        BYTE *d = ((BYTE *(__thiscall *)(void*, int))0x446DF0)(g_ltdb, g_lt[k]), *l;
        if (!d || !rd(d + 0x80, 4) || !(l = (BYTE *)P32(d, 0x80)) || !rd(l, 0x10)) continue;
        PF(l, 4) = g_lorig[k][0] * 100.0f / f; PF(l, 8) = g_lorig[k][1] * 100.0f / f; PF(l, 0xC) = g_lorig[k][2] * 100.0f / f;
    }
    g_lapplied = f;
}

/* ---- v0.13: autosave. Same way as the game's quicksave (0x46D0A0): 0x468410(App) orders the preview picture, the renderer takes it
   in the next frame (App+0x125 = 1), then RequestSaveLoad 0x46A540(App, GString *name, 1 = save); the main loop saves after the frame
   and shows its own message. Files Saves\ScaleUp Auto 1..n.sav in turn. Rules in claude\analyse\speichern.md. ---- */
static int g_as_now, g_as_step; static DWORD g_as_ms, g_as_ok;   /* manual request, picture ordered; play time since the last save, time the conditions are met */
static int as_allowed(void)
{
    BYTE *st, *h, *w, *g;
    if (!g_app || !g_U || !g_E || !g_H || !rd(g_app + 0xA0, 0x90) || net_state()) return 0;
    st = (BYTE *)P32(g_app, 0xAC);
    if (!st || !in_world() || P32(g_app, 0xBC) != (DWORD)st || !rd(st + 0x80, 1) || !P8(st, 0x80)) return 0;   /* world runs, not game over */
    if (P8(g_app, 0xA1) || P32(g_app, 0xA4) || (int)P32(g_app, 0xD0) > 0 || (int)P32(g_app, 0xDC) > 0 || P8(g_app, 0xE0)) return 0;   /* tutorial, locked controls, save or area change pending */
    if (!(h = (BYTE *)P32(g_app, 0x5C)) || !rd(h + 0x35EC, 4) || P32(h, 0x35EC)) return 0;                     /* dialog open */
    if (!(w = (BYTE *)P32(g_app, 0x1C)) || !rd(w + 0x28, 0x14) || !P32(w, 0x38) || P32(w, 0x28)) return 0;     /* no area, dragon transformed */
    if (!(g = (BYTE *)P32(g_app, 0x44)) || !rd(g + 0x30, 4) || P32(g, 0x30)) return 0;                         /* JetMan */
    return PF(g_H, 8) > 0 && PF(g_H, 8) >= 0.25f * PF(g_H, 0xC);
}
static void as_tick(void)   /* do_requests, every frame */
{
    static DWORD lt; static char nm[40]; struct { char *p; int len; } gs; char b[96];
    DWORD now = GetTickCount(), dt = lt ? now - lt : 0, due = (DWORD)as_min[cfg.asint] * 60000; int n, fight;
    lt = now; if (dt > 1000) dt = 0;
    if (!g_U || (!cfg.asint && !g_as_now)) { g_as_ms = g_as_ok = 0; g_as_step = 0; if (!g_U) g_as_now = 0; return; }
    if (!g_om) g_as_ms += dt;
    if (g_om || !as_allowed()) { g_as_ok = 0; g_as_step = 0; return; }   /* menu open or not allowed: wait */
    g_as_ok += dt;
    if (!g_as_step) {
        fight = g_hitt && now - g_hitt < 10000 && g_as_ms < due + 180000;   /* in a fight: up to 3 minutes later */
        if (g_as_now ? g_as_ok < 500 : g_as_ms < due || g_as_ok < 3000 || fight) return;
        ((void (__thiscall *)(void*))0x468410)(g_app); g_as_step = 1; return;
    }
    if (P8(g_app, 0x124) && ++g_as_step < 30) return;   /* picture not taken yet */
    n = g_as_last % (cfg.asslots + 1) + 1;
    wsprintfA(nm, "Saves\\ScaleUp Auto %d.sav", n); gs.p = nm; gs.len = slen(nm);
    ((void (__thiscall *)(void*, void*, int))0x46A540)(g_app, &gs, 1);
    wsprintfA(b, (int)P32(g_app, 0xD0) > 0 ? "Autosave: %s" : "Autosave: %s vom Spiel abgelehnt", nm); logw(b);
    g_as_last = n; ini_set("Autosave", "Last", n); g_as_ms = g_as_ok = 0; g_as_step = 0; g_as_now = 0;
}

/* ---- v0.13: compass targets, once per second (do_requests). Town, lairs and items only where the minimap is uncovered (same test as the
   minimap, 0x4ED220); mission targets = active script events like the trainer's mission markers. claude\analyse\kompass.md ---- */
enum { CT_TOWN, CT_SITE, CT_LAIR, CT_STONE, CT_SPELL, CT_ART, CT_MIS, NCT };
#define CMAX 96
static struct { float x, y; int t; } g_ct[CMAX]; static int g_nct;
static BYTE g_ity[4096], *g_itydb; static int g_ityn; static DWORD g_ctt;   /* g_ctt: time of the last scan, 0 = scan now */
static int cmp_on(void) { return cfg.cmp && in_world() && !P32((BYTE *)P32(g_app, 0x44), 0x30); }
static void ct_add(float x, float y, int t)
{
    int i;
    for (i = 0; i < g_nct; i++) if (g_ct[i].t == t && g_ct[i].x == x && g_ct[i].y == y) return;
    if (g_nct < CMAX) { g_ct[g_nct].x = x; g_ct[g_nct].y = y; g_ct[g_nct++].t = t; }
}
static int explored(BYTE *hud, float x, float y)
{
    float p[2]; if (!rd(hud + 0x54A8, 0x10) || (int)P32(hud, 0x54B4) < 0) return 0;
    p[0] = x; p[1] = y; return ((BYTE (__thiscall *)(void*, float*))0x4ED220)(hud, p) != 0;
}
static void item_types(void)   /* kind of pick-up per unit type (TI+0x34), once per type table */
{
    BYTE *db = (BYTE *)P32(g_app, 0x4C); int i, n = type_num();
    if (db == g_itydb && n == g_ityn) return;
    g_itydb = db; g_ityn = n;
    for (i = 0; i < n; i++) { BYTE *t = type_get(i); int k = t ? (int)P32(t, 0x34) : 0; g_ity[i] = k >= 1 && k <= 3 ? CT_STONE : k == 4 ? CT_SPELL : k == 5 || k == 6 ? CT_ART : 0xFF; }
}
static int mt_live(BYTE *e) { return e && e != g_E && rd(e, 0x150) && !(P32(e, 8) & 0x20) && !is_dead(e); }
static int g_mty[16], g_nmty;
static void mt_target(int id, int type)   /* script event: entity ID or any unit of a type (collected in g_mty) */
{
    int i;
    if (id > 0) { BYTE *e = ((BYTE *(__thiscall *)(void*, int))0x442090)((void *)P32(g_app, 0x50), id); if (mt_live(e)) ct_add(PF(e, 0x144), PF(e, 0x148), CT_MIS); return; }
    if (type < 0) return;
    for (i = 0; i < g_nmty; i++) if (g_mty[i] == type) return;
    if (g_nmty < 16) g_mty[g_nmty++] = type;
}
static void mt_events(BYTE *hud)   /* script manager [App+0x6C]: +4 count, +0x10 scripts: +8 count, +0x14 events (see roar.c mission_scan) */
{
    BYTE *sm, **sa, *ml, **ma; const char *area = cur_area(); int ns, nm, i, j;
    if (rd(hud + 0x35E0, 4) && (ml = (BYTE *)P32(hud, 0x35E0)) && rd(ml, 0x88) && (nm = (int)P32(ml, 0x68)) > 0 && nm < 1024 && (ma = (BYTE **)P32(ml, 0x74)) && rd(ma, nm * 4))
        for (i = 0; i < nm; i++) if (mt_live(ma[i])) ct_add(PF(ma[i], 0x144), PF(ma[i], 0x148), CT_MIS);   /* spell DETECT MISSION */
    if (!(sm = (BYTE *)P32(g_app, 0x6C)) || !rd(sm, 0x14) || (ns = (int)P32(sm, 4)) <= 0 || ns > 256 || !(sa = (BYTE **)P32(sm, 0x10)) || !rd(sa, ns * 4)) return;
    for (i = 0; i < ns; i++) {
        BYTE *s = sa[i], **ev; int ne;
        if (!s || !rd(s, 0x18) || (ne = (int)P32(s, 8)) <= 0 || ne > 256 || !(ev = (BYTE **)P32(s, 0x14)) || !rd(ev, ne * 4)) continue;
        for (j = 0; j < ne; j++) {
            BYTE *e = ev[j]; int t; const char *ar;
            if (!e || !rd(e, 0x58)) continue;
            t = (int)P32(e, 0);
            if (t == 2 || t == 0xF) {   /* player / unit at place */
                ar = (const char *)P32(e, 0x10);
                if (!ar || !rd(ar, 1) || !ar[0] || !area || !lstrcmpiA(ar, area)) ct_add(PF(e, 0x18), PF(e, 0x1C), CT_MIS);
                if (t == 0xF) mt_target((int)P32(e, 0x24), -1);
            } else if (t == 0xB || t == 0xE) mt_target((int)P32(e, 0x24), (int)P32(e, 0x28));
            else if (t == 0x10) mt_target((int)P32(e, 0x24), -1);
            else if (t == 0xD) { mt_target((int)P32(e, 0x24), (int)P32(e, 0x28)); mt_target((int)P32(e, 0x2C), (int)P32(e, 0x30)); }
        }
    }
}
static void cmp_scan(void)
{
    BYTE *a = inv_area(), *hud = (BYTE *)P32(g_app, 0x5C), *t, **l, *h, **bk; int i, n, nb, b, guard = 0;
    g_nct = 0; g_nmty = 0;
    if (!a || !hud || !rd(hud + 0x3650, 0x10)) return;
    if (cfg.cmpmis) mt_events(hud);
    if (cfg.cmptown) {
        if ((t = (BYTE *)P32(a, 0x24)) && rd(t, 0x24) && ((float (__thiscall *)(void*))0x51DE40)(t) > 0) { if (explored(hud, PF(t, 8), PF(t, 0xC))) ct_add(PF(t, 8), PF(t, 0xC), CT_TOWN); }
        else if (PF(a, 0x1C) >= 0 && PF(a, 0x20) >= 0 && explored(hud, PF(a, 0x1C), PF(a, 0x20))) ct_add(PF(a, 0x1C), PF(a, 0x20), CT_SITE);
    }
    if (cfg.cmplair && (n = (int)P32(a, 0x28)) > 0 && n <= 256 && (l = (BYTE **)P32(a, 0x34)) && rd(l, n * 4))
        for (i = 0; i < n; i++) {
            BYTE *q = l[i], *e;
            if (!q || !rd(q, 0x80) || !(e = (BYTE *)P32(q, 8)) || !rd(e, 0x150) || is_dead(e) || ((int (__fastcall *)(void*))0x5921D0)(q) != 3) continue;
            if (P8(hud, 0x3659) || explored(hud, PF(e, 0x144), PF(e, 0x148))) ct_add(PF(e, 0x144), PF(e, 0x148), CT_LAIR);   /* +0x3659: spell DETECT LAIRS */
        }
    if (!cfg.cmpitem && !g_nmty) return;
    item_types();
    if (!(h = (BYTE *)P32(g_app, 0x50)) || !rd(h + 4, 0x18)) return;
    h += 4; nb = (int)P32(h, 0x14); bk = (BYTE **)P32(h, 0x10);
    if (nb <= 0 || nb > 65536 || !bk || !rd(bk, nb * 4)) return;
    for (b = 0; b < nb && g_nct < CMAX; b++) {
        BYTE *nd = bk[b];
        while (nd && rd(nd, 8) && guard++ < 100000) {
            BYTE *it = (BYTE *)P32(nd, 4), *e; int ty, k;
            nd = (BYTE *)P32(nd, 0);
            if (!it || !rd(it, 8) || !(e = (BYTE *)P32(it, 4)) || !rd(e, 0x150) || !(P32(e, 8) & 8) || (P32(e, 8) & 0x20)) continue;
            ty = (int)P32(e, 0xB8); if (ty < 0 || ty >= g_ityn) continue;
            for (k = 0; k < g_nmty; k++) if (g_mty[k] == ty) { if (mt_live(e)) ct_add(PF(e, 0x144), PF(e, 0x148), CT_MIS); break; }
            if (cfg.cmpitem && g_ity[ty] != 0xFF && !P32(e, 0x98) && explored(hud, PF(e, 0x144), PF(e, 0x148))) ct_add(PF(e, 0x144), PF(e, 0x148), g_ity[ty]);   /* +0x98: carried by a unit */
        }
    }
}
/* elite marker: only in sight (0x52D1C0 = does the terrain block the line from the camera [App+8]+0x520, as for the game's own markers) */
static void el_vis(void)
{
    BYTE *r = (BYTE *)P32(g_app, 8), *g = (BYTE *)P32(g_app, 0x44), *ter; int i; float p[3];
    if (!r || !rd(r + 0x520, 12) || !g || !rd(g, 8) || !(ter = (BYTE *)P32(g, 4))) return;
    for (i = 0; i < g_nel; i++) {
        BYTE *e = g_el[i].e;
        if (!rd(e, 0x150) || P32(e, 0xB4) != g_el[i].id || (P32(e, 8) & 0x20)) { g_el[i].vis = 0; continue; }
        p[0] = PF(e, 0x144); p[1] = PF(e, 0x148); p[2] = PF(e, 0x12C);
        g_el[i].vis = !((BYTE (__thiscall *)(void*, float*, float*, void*, void*))0x52D1C0)(ter, (float *)(r + 0x520), p, 0, 0);
    }
}

/* ---- v0.13: spells of the dragon and spell sets. S = U+0xD34: slots +0x10 count / +0x1C Spell*[], book +0x24 / +0x30, Spell+0x64 = force index.
   The visible slot is only in the HUD entry: HUD+0x38E8 count, +0x38F4 entries: +0 force, +0x11C slot (-1 = book), +0x118 queue number,
   byte +0xD4 1 = book. Slot 0 is on the right, number key n = slot 12 - n. claude\analyse\zauberplaetze.md ---- */
static int sp_list(int slots, BYTE ***a)
{
    BYTE *s = g_U + 0xD34; int n;
    if (!g_U || !rd(s, 0x34)) return 0;
    n = (int)P32(s, slots ? 0x10 : 0x24); *a = (BYTE **)P32(s, slots ? 0x1C : 0x30);
    return n > 0 && n <= 256 && *a && rd(*a, n * 4) ? n : 0;
}
static int sp_has(int slots, int f) { BYTE **a; int n = sp_list(slots, &a), i; for (i = 0; i < n; i++) if (a[i] && rd(a[i], 0x68) && (int)P32(a[i], 0x64) == f) return 1; return 0; }
static int sp_entries(BYTE **hud, BYTE ***a)   /* HUD entries, 0 = none */
{
    BYTE *h = g_app && rd(g_app + 0x5C, 4) ? (BYTE *)P32(g_app, 0x5C) : 0; int n;
    if (!h || !rd(h + 0x38E8, 0x40)) return 0;
    n = (int)P32(h, 0x38E8); *a = (BYTE **)P32(h, 0x38F4); *hud = h;
    return n > 0 && n <= 512 && *a && rd(*a, n * 4) ? n : 0;
}
static BYTE *sp_entry(int f)
{
    BYTE *h, **a; int n = sp_entries(&h, &a), i;
    for (i = 0; i < n; i++) if (a[i] && rd(a[i], 0x120) && (int)P32(a[i], 0) == f) return a[i];
    return 0;
}
static char g_msg[64]; static int g_msgt;   /* footer message (defined with the input code) */
static int g_req_set, g_setn[NSET], g_settype = -1;
/* ---- v0.14: name of the enemy in front of the dragon, because the game never tells what its monsters are called. For 5 s the unit hit last,
   otherwise the enemy closest to the dragon's direction: 0x416590 thiscall(U, E) = |angle| in degrees (same function as auto target, needs [U+0xF88]). ---- */
static int tn_ok(BYTE *e, DWORD id)
{
    BYTE *h; return e && e != g_E && rd(e, 0x150) && P32(e, 0xB4) == id && (P32(e, 8) & 8) && !(P32(e, 8) & 0x20) && (h = (BYTE *)P32(e, 0xC8)) && rd(h, 0x10) && PF(h, 8) > 0 && PF(h, 0xC) > 0;
}
static void tn_tick(void)
{
    static BYTE *tl[256]; static DWORD tid[256], tt; static int tn;   /* v0.15: the full search only every 600 ms, in between the units are checked by ID */
    BYTE **l, *best = 0; int n, i; float bs = 1e9f;
    if (g_lh.e && GetTickCount() - g_lh.t < 5000 && tn_ok(g_lh.e, g_lh.id) && P32(g_lh.e, 0x120) != 2) best = g_lh.e;
    else if (g_E && rd(g_E, 0x150) && rd(g_U + 0xF88, 4) && P32(g_U, 0xF88) && rd((BYTE *)P32(g_U, 0xF88), 0x130)) {
        if (!tt || GetTickCount() - tt >= 600) { tt = GetTickCount() | 1; tn = area_list(&l); for (i = 0; i < tn; i++) { tl[i] = l[i]; tid[i] = P32(l[i], 0xB4); } }
        n = tn; l = tl;
        for (i = 0; i < n; i++) {
            if (!tn_ok(l[i], tid[i])) continue;
            float dx = PF(l[i], 0x144) - PF(g_E, 0x144), dy = PF(l[i], 0x148) - PF(g_E, 0x148), d2 = dx * dx + dy * dy, a, k;
            if (d2 > 90000.0f) continue;
            a = ((float (__thiscall *)(void*, void*))0x416590)(g_U, l[i]); if (!(a < 15.0f)) continue;
            k = a + fsqrt(d2) * 0.05f; if (k < bs) { bs = k; best = l[i]; }
        }
    }
    if (!best) { g_tn.e = 0; return; }
    if (best != g_tn.e || P32(best, 0xB4) != g_tn.id) { g_tn.e = best; g_tn.id = P32(best, 0xB4); }
    {   /* behind a mountain: no name (same test as el_vis) */
        BYTE *r = (BYTE *)P32(g_app, 8), *g = (BYTE *)P32(g_app, 0x44), *ter; float p[3];
        g_tn.t = 0;
        if (!r || !rd(r + 0x520, 12) || !g || !rd(g, 8) || !(ter = (BYTE *)P32(g, 4))) return;
        p[0] = PF(best, 0x144); p[1] = PF(best, 0x148); p[2] = PF(best, 0x12C);
        g_tn.t = !((BYTE (__thiscall *)(void*, float*, float*, void*, void*))0x52D1C0)(ter, (float *)(r + 0x520), p, 0, 0);
        if (g_tn.t) g_tntype = (int)P32(best, 0xB8);
    }
}
static int tn_on(void) { return cfg.tname && g_tn.e && g_tn.t && in_world(); }
static void set_name(char *o, int k) { wsprintfA(o, "%.24s_%d", type_name((int)P32(g_E, 0xB8)), k + 1); }   /* sets belong to the dragon type */
static int set_read(int k, int *wf, int *ws)   /* "slot:Force|slot:Force" -> force index + slot; returns the number */
{
    char key[40], b[640], *p = b; int n = 0;
    set_name(key, k); GetPrivateProfileStringA("SpellSets", key, "", b, sizeof(b), g_ini);
    while (*p && n < 12) {
        int sl = 0; char *nm;
        while (*p >= '0' && *p <= '9') sl = sl * 10 + (*p++ - '0');
        if (*p != ':') break;
        nm = ++p; while (*p && *p != '|') p++;
        if (*p) *p++ = 0;
        if ((wf[n] = force_find(nm)) >= 0) ws[n++] = sl;
    }
    return n;
}
static int set_save(int k)
{
    char key[40], b[640]; BYTE *h, **a; int ne = sp_entries(&h, &a), n = 0, i;
    b[0] = 0;
    for (i = 0; i < ne && n < 12; i++) {
        int f; if (!a[i] || !rd(a[i], 0x120) || (int)P32(a[i], 0x11C) < 0 || !sp_has(1, f = (int)P32(a[i], 0))) continue;
        wsprintfA(b + slen(b), "%s%d:%.44s", n ? "|" : "", (int)P32(a[i], 0x11C), force_name(f)); n++;
    }
    set_name(key, k); if (n) WritePrivateProfileStringA("SpellSets", key, b, g_ini);
    return n;
}
static int sp_free(BYTE *h, int want, int ns)   /* wanted slot if free, else the first free one, -1 = none */
{
    if (want >= 0 && want < ns && !((BYTE *(__thiscall *)(void*, int))0x4E7150)(h, want)) return want;
    want = ((int (__thiscall *)(void*))0x4E7100)(h); return want >= 0 && want < ns ? want : -1;
}
static void set_apply(int k)
{
    int (__thiscall *mv)(void*, int, int) = (int (__thiscall *)(void*, int, int))0x42A690;   /* (team, force, to slot): 0 = refused */
    int wf[12], ws[12], n, ne, ns, i, j, put = 0, miss = 0; BYTE *h, **a;
    n = set_read(k, wf, ws); ne = sp_entries(&h, &a); ns = ne ? (int)P32(h, 0x390C) : 0;
    if (!n || ns <= 0 || ns > 32) { wsprintfA(g_hmsg, TR("ZAUBER-SATZ %d IST LEER", "SPELL SET %d IS EMPTY"), k + 1); return; }
    if (P32(g_U, 0xFE0) == 1) ((void (__thiscall *)(void*))0x42B180)(g_P);   /* a spell is selected: deselect */
    for (i = 0; i < ne; i++) {                  /* 1. spells that are not in the set go to the book */
        BYTE *e = a[i]; int f;
        if (!e || !rd(e, 0x120) || (int)P32(e, 0x11C) < 0 || !sp_has(1, f = (int)P32(e, 0))) continue;
        for (j = 0; j < n; j++) if (wf[j] == f) break;
        if (j < n || !mv(g_P, f, 0)) continue;
        P32(e, 0x11C) = P32(e, 0x118) = (DWORD)-1; P8(e, 0xD4) = 1;
        if (P32(h, 0x3910) == (DWORD)f) { P32(h, 0x3914) = (DWORD)f; P32(h, 0x3910) = (DWORD)-1; ((void (__thiscall *)(void*))0x42B180)(g_P); }
    }
    for (j = 0; j < n; j++) { BYTE *e = sp_entry(wf[j]); if (e && sp_has(1, wf[j])) P32(e, 0x11C) = (DWORD)-1; }   /* 2. staying spells only move, they keep their charge */
    for (j = 0; j < n; j++) { BYTE *e = sp_entry(wf[j]); int sl; if (e && sp_has(1, wf[j]) && (sl = sp_free(h, ws[j], ns)) >= 0) { P32(e, 0x11C) = (DWORD)sl; put++; } }
    for (j = 0; j < n; j++) {                   /* 3. the rest comes from the book */
        BYTE *e = sp_entry(wf[j]); int sl;
        if (sp_has(1, wf[j])) continue;
        if (!e || !sp_has(0, wf[j]) || (sl = sp_free(h, ws[j], ns)) < 0 || !mv(g_P, wf[j], 1)) { miss++; continue; }
        P32(e, 0x11C) = (DWORD)sl; P8(e, 0xD4) = 0; put++;
    }
    ((void (__thiscall *)(void*))0x4EB750)(h);  /* new layout */
    if (miss) wsprintfA(g_hmsg, TR("ZAUBER-SATZ %d: %d ZAUBER, %d FEHLEN", "SPELL SET %d: %d SPELLS, %d MISSING"), k + 1, put, miss);
    else wsprintfA(g_hmsg, TR("ZAUBER-SATZ %d: %d ZAUBER", "SPELL SET %d: %d SPELLS"), k + 1, put);
}
static void set_tick(void)   /* do_requests: waits until no spell is being cast and no mouse button is held */
{
    static int wait; int k = g_req_set - 1; BYTE *w;
    if (!g_req_set) { wait = 0; return; }
    if (!g_U || !g_E || !g_P || !in_world() || !(w = (BYTE *)P32(g_app, 0x1C)) || !rd(w + 0x28, 4) || P32(w, 0x28) || P8(g_app, 0xA1)) { g_req_set = 0; return; }   /* not in the tutorial, not while transformed */
    if ((P32(g_U, 0xF08) || (GetAsyncKeyState(1) & 0x8000) || (GetAsyncKeyState(2) & 0x8000)) && ++wait < 180) return;
    g_req_set = 0;
    if (wait >= 180) scpy(g_hmsg, TR("ZAUBER-SATZ: GERADE NICHT MOEGLICH", "SPELL SET: NOT POSSIBLE RIGHT NOW")); else set_apply(k);
    wait = 0; g_hmsgt = GetTickCount() + 2500; if (!g_hmsgt) g_hmsgt = 1; scpy(g_msg, g_hmsg); g_msgt = 180;
}
/* full tooltip of the game for a spell (level, power, capacity, distance, times, description): 0x42D4D0(TeamMgr, GString *out, force) */
static char g_sptxt[1600]; static int g_spf = -1, g_req_spt;
static void sp_text(void)
{
    struct { char *p; int len; } gs = { 0, 0 }; BYTE *g; int f = g_req_spt - 1;
    g_req_spt = 0; g_sptxt[0] = 0;
    if (!g_U || !g_E || !force_get(f) || !(g = (BYTE *)P32(g_app, 0x44)) || !rd(g + 0x28, 4) || !P32(g, 0x28)) return;
    ((void *(__thiscall *)(void*, void*, int))0x42D4D0)((void *)P32(g, 0x28), &gs, f);
    if (gs.p && rd(gs.p, 1)) gtext(g_sptxt, sizeof(g_sptxt), gs.p, 0);
    ((void (__fastcall *)(void*))0x4A7F10)(&gs);
}

/* ---- per frame (game thread, Present) ---- */
static void tick(void)
{
    static DWORD lastt; DWORD now = GetTickCount(), dt = lastt ? now - lastt : 0;
    lastt = now;
    if (g_U && dt < 1000) g_st_ms += dt;                        /* play time only with a player */
    if (now - g_st_saved > 15000) { g_st_saved = now; if (g_st_kills || g_st_souls || g_st_ms) stats_save(); if (bty.str) bty_save(); }
    lair_tick();
    if (!g_U) return;
    height_tick();
    apply_aim();
    diff_tick();
}

/* ======================================================================= */
/* Drawing (5x7 bitmap font as rectangles) - buff display; inside the       */
/* EmberSight panel rect/text go to EmberSight                               */
/* ======================================================================= */
static const BYTE font_digits[10][7] = {
 {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},{31,2,4,2,1,17,14},{2,6,10,18,31,2,2},
 {31,16,30,1,1,17,14},{6,8,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},{14,17,17,15,1,2,12}};
static const BYTE font_alpha[26][7] = {
 {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},{28,18,17,17,17,18,28},
 {31,16,16,30,16,16,31},{31,16,16,30,16,16,16},{14,17,16,23,17,17,15},{17,17,17,31,17,17,17},
 {14,4,4,4,4,4,14},{7,2,2,2,2,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
 {17,27,21,21,17,17,17},{17,17,25,21,19,17,17},{14,17,17,17,17,17,14},{30,17,17,30,16,16,16},
 {14,17,17,17,21,18,13},{30,17,17,30,20,18,17},{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},
 {17,17,17,17,17,17,14},{17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
 {17,17,17,10,4,4,4},{31,1,2,4,8,16,31}};
static const char punct_ch[] = ".:-/%()=<>,+";
static const BYTE font_punct[12][7] = {
 {0,0,0,0,0,12,12},{0,12,12,0,12,12,0},{0,0,0,31,0,0,0},{0,1,2,4,8,16,0},{24,25,2,4,8,19,3},
 {2,4,8,8,8,4,2},{8,4,2,2,2,4,8},{0,0,31,0,31,0,0},{2,4,8,16,8,4,2},{8,4,2,1,2,4,8},{0,0,0,0,12,4,8},{0,4,4,31,4,4,0}};
static const BYTE *glyph(char c)
{
    int i;
    if (c >= 'a' && c <= 'z') c -= 32;
    if (c >= '0' && c <= '9') return font_digits[c - '0'];
    if (c >= 'A' && c <= 'Z') return font_alpha[c - 'A'];
    for (i = 0; punct_ch[i]; i++) if (punct_ch[i] == c) return font_punct[i];
    return 0;
}

enum { D_Release = 2, D_GetViewport = 41, D_SetViewport = 40, D_BeginScene = 34, D_EndScene = 35,
       D_SetRenderState = 50, D_GetRenderState = 51, D_GetTexture = 60, D_SetTexture = 61,
       D_GetTSS = 62, D_SetTSS = 63, D_DrawPrimitiveUP = 72, D_SetVertexShader = 76, D_GetVertexShader = 77,
       D_SetPixelShader = 88, D_GetPixelShader = 89 };
typedef HRESULT (WINAPI *PFN_v)(void*);
typedef HRESULT (WINAPI *PFN_u)(void*, DWORD);
typedef HRESULT (WINAPI *PFN_uu)(void*, DWORD, DWORD);
typedef HRESULT (WINAPI *PFN_up)(void*, DWORD, DWORD*);
typedef HRESULT (WINAPI *PFN_uup)(void*, DWORD, DWORD, DWORD*);
typedef HRESULT (WINAPI *PFN_uuu)(void*, DWORD, DWORD, DWORD);
typedef HRESULT (WINAPI *PFN_p)(void*, DWORD*);
typedef HRESULT (WINAPI *PFN_upp)(void*, DWORD, void**);
typedef HRESULT (WINAPI *PFN_upv)(void*, DWORD, void*);
typedef HRESULT (WINAPI *PFN_vp)(void*, void*);
typedef HRESULT (WINAPI *PFN_DPUP)(void*, DWORD, UINT, const void*, UINT);

typedef struct { float x, y, z, rhw; DWORD col; } VTX;
#define MAXV 6000
#include "embersight.h"
static ES_UI *g_esui;   /* set while the EmberSight panel callback runs: rect/text go to EmberSight */
static VTX g_v[MAXV]; static int g_nv; static void *g_dev; static int g_s = 1;
static float g_k = 1; static int g_uw = 800, g_uh = 600, g_ux, g_uy;   /* UI space (scaled with g_k) */
static int g_gw = 800, g_gh = 600;

static void flush(void)
{
    if (g_nv) ((PFN_DPUP)VT(g_dev)[D_DrawPrimitiveUP])(g_dev, 4 /*TRIANGLELIST*/, g_nv / 3, g_v, sizeof(VTX));
    g_nv = 0;
}
static void rect(float x, float y, float w, float h, DWORD c)
{
    VTX *v; int i;
    if (g_esui) { g_esui->rect(g_esui, (int)x, (int)y, (int)w, (int)h, c); return; }
    if (g_nv + 6 > MAXV) flush();
    x *= g_k; y *= g_k; w *= g_k; h *= g_k;
    v = &g_v[g_nv]; g_nv += 6;
    v[0].x = x;     v[0].y = y;     v[1].x = x + w; v[1].y = y;     v[2].x = x;     v[2].y = y + h;
    v[3].x = x + w; v[3].y = y;     v[4].x = x + w; v[4].y = y + h; v[5].x = x;     v[5].y = y + h;
    for (i = 0; i < 6; i++) { v[i].z = 0; v[i].rhw = 1; v[i].col = c; }
}
static void text(int x, int y, const char *s, DWORD c)
{
    if (g_esui) { g_esui->text(g_esui, x, y, s, c); return; }
    for (; *s; s++, x += 6 * g_s) {
        const BYTE *g = glyph(*s); int r;
        if (!g) continue;
        for (r = 0; r < 7; r++) {
            int b = 4;
            while (b >= 0) {
                if (g[r] & (1 << b)) { int st = b; while (b >= 0 && (g[r] & (1 << b))) b--;
                    rect((float)(x + (4 - st) * g_s), (float)(y + r * g_s), (float)((st - b) * g_s), (float)g_s, c); }
                else b--;
            }
        }
    }
}

/* ======================================================================= */
/* Input: DInput hooks (keyboard for keymapper and key capture)              */
/* ======================================================================= */
typedef HRESULT (WINAPI *PFN_DICreateDev)(void*, const GUID*, void**, void*);
typedef HRESULT (WINAPI *PFN_GetState)(void*, DWORD, void*);
typedef HRESULT (WINAPI *PFN_GetData)(void*, DWORD, void*, DWORD*, DWORD);

static struct { void **vt; PFN_GetState st; PFN_GetData dt; } g_divt[2]; static int g_ndivt;
static int g_mousemode;   /* 1 only inside the EmberSight panel callback while it has the mouse */
static int g_btn, g_click, g_drag;

static void *g_kbdev; static int g_capture = -1, g_capblock;
static char g_msg[64]; static int g_msgt;
static int vt_idx(void *dev) { int i; for (i = 0; i < g_ndivt; i++) if (g_divt[i].vt == VT(dev)) return i; return -1; }
static HRESULT WINAPI hk_GetState(void *dev, DWORD cb, void *data)
{
    int vi = vt_idx(dev); HRESULT hr;
    if (vi < 0) return -1;
    hr = g_divt[vi].st(dev, cb, data);
    if (hr >= 0 && (g_capture >= 0 || g_capblock > 0) && dev == g_kbdev) memset(data, 0, cb);
    return hr;
}
static void km_filter(BYTE *rg, DWORD cbo, DWORD cap, DWORD *inout);
static HRESULT WINAPI hk_GetData(void *dev, DWORD cbo, void *rg, DWORD *inout, DWORD fl)
{
    int vi = vt_idx(dev); HRESULT hr; DWORD cap = inout ? *inout : 0;
    if (vi < 0) return -1;
    hr = g_divt[vi].dt(dev, cbo, rg, inout, fl);
    if (hr >= 0 && dev == g_kbdev && rg && inout && cbo >= 20 && !(fl & 1 /*PEEK*/)) km_filter((BYTE *)rg, cbo, cap, inout);
    if (hr >= 0 && (g_capture >= 0 || g_capblock > 0) && dev == g_kbdev && inout) *inout = 0;
    return hr;
}
static void hook_divt(void *dev)
{
    void **vt = VT(dev); int i; void *a, *b;
    for (i = 0; i < g_ndivt; i++) if (g_divt[i].vt == vt) return;
    if (g_ndivt >= 2) return;
    a = hook_slot(vt, 9, (void *)hk_GetState); b = hook_slot(vt, 10, (void *)hk_GetData);
    if (!a || !b) return;
    g_divt[g_ndivt].vt = vt; g_divt[g_ndivt].st = (PFN_GetState)a; g_divt[g_ndivt].dt = (PFN_GetData)b;
    g_ndivt++;
}

/* ======================================================================= */
/* Keymapper: DInput action mapping (game 0x4B9EDF BuildActionMap / 0x4B9FAD SetActionMap)              */
/* DIACTIONFORMAT +0x0C count, +0x10 DIACTION[] (0x28: +0 uAppData, +4 semantic, +8 flags,               */
/* +0x0C name, +0x10 guidInstance, +0x20 dwObjID, +0x24 dwHow). Remapping = replace the key in the records. */
/* ======================================================================= */
static const GUID GUID_SysKeyboard = {0x6F1D2B61,0xD5A0,0x11CF,{0xBF,0xC7,0x44,0x45,0x53,0x54,0x00,0x00}};
typedef HRESULT (WINAPI *PFN_SetAM)(void*, void*, const void*, DWORD);
static struct { void **vt; PFN_SetAM set; } g_amvt[2]; static int g_namvt;
typedef struct { DWORD sem, app, ofs; int orig, map, down, active; char name[28]; } KMAP;
#define MAXKM 96
static KMAP g_km[MAXKM]; static int g_nkm;
static BYTE *g_diaf; static const void *g_amuser;

static int guid_eq(const void *a, const void *b) { const DWORD *x = a, *y = b; return x[0] == y[0] && x[1] == y[1] && x[2] == y[2] && x[3] == y[3]; }
static KMAP *km_find(DWORD sem, DWORD app) { int i; for (i = 0; i < g_nkm; i++) if (g_km[i].sem == sem && g_km[i].app == app) return &g_km[i]; return 0; }
static void km_name(KMAP *k, BYTE *act)
{
    const BYTE *n = (const BYTE *)P32(act, 0xC); char t[40]; int i = 0, j;
    t[0] = 0;
    if (n && rd(n, 2)) {
        int wide = n[1] == 0;
        for (j = 0; i < 39 && n[j * (wide ? 2 : 1)] && rd(n + j * (wide ? 2 : 1), 2); j++) t[i++] = (char)n[j * (wide ? 2 : 1)];
        t[i] = 0;
    }
    { const char *p = t; if (t[0] == 'D' && t[1] == 'I' && t[2] == 'A' && t[3] == '_' && i > 9 && t[8] == '_') p = t + 9;
      if (!*p) { wsprintfA(k->name, "AKTION %08X", k->sem); return; }
      if (p[0] == 'S' && p[1] == 'P' && p[2] == 'E' && p[3] == 'L' && p[4] == 'L' && p[5] >= '0' && p[5] <= '9') { wsprintfA(k->name, "ZAUBER %s", p + 5); return; }
      if (p[0] == 'W' && p[1] == 'E' && p[2] == 'A' && p[3] == 'P' && p[4] == 'O' && p[5] == 'N') { const char *q = p + 6; while (*q == '_' || *q == ' ') q++;
          if (*q >= '0' && *q <= '9') { wsprintfA(k->name, "WAFFE %s", q); return; } }
      for (i = 0; i < 27 && p[i]; i++) k->name[i] = p[i] == '_' ? ' ' : p[i]; k->name[i] = 0; }
}
static int pfx(const char *s, const char *p) { while (*p) if (*s++ != *p++) return 0; return 1; }
static void km_disp(const char *n, char *out)   /* internal German name -> display */
{
    if (!g_en) { scpy(out, n); return; }
    if (pfx(n, "ZAUBER ")) { scpy(out, "SPELL "); scat(out, n + 7); return; }
    if (pfx(n, "WAFFE ")) { scpy(out, "WEAPON "); scat(out, n + 6); return; }
    if (pfx(n, "AKTION ")) { scpy(out, "ACTION "); scat(out, n + 7); return; }
    scpy(out, n);
}
static int km_wanted(const KMAP *k)   /* only spells and weapons 1-3 */
{
    const char *n = k->name;
    if ((k->app >= 115 && k->app <= 117) || (k->app >= 150 && k->app <= 161)) return 1;   /* factory actions WEAPON1-3, SPELL1-12 */
    return pfx(n, "ZAUBER ") || (pfx(n, "WAFFE ") && n[6] >= '1' && n[6] <= '3' && !n[7]);
}
static int obj_dik(DWORD id) { return (int)((id >> 8) & 0xFFFF); }
static void km_record(BYTE *diaf)   /* do NOT change the action map, only remember keyboard actions */
{
    int n = (int)P32(diaf, 0xC), i; BYTE *a = (BYTE *)P32(diaf, 0x10);
    if (n <= 0 || n > 512 || !rd(a, n * 0x28)) return;
    for (i = 0; i < g_nkm; i++) g_km[i].active = 0;   /* the game has separate sets (game/menu): only inject the current one */
    for (i = 0; i < n; i++) {
        BYTE *act = a + i * 0x28; KMAP *k;
        int mapped = guid_eq(act + 0x10, &GUID_SysKeyboard) && P32(act, 0x24);
        int weap = P32(act, 0) >= 115 && P32(act, 0) <= 117 && (P32(act, 4) >> 24) == 0x81;   /* weapons 1-3 also without binding */
        if (!mapped && !weap) continue;
        if (!(k = km_find(P32(act, 4), P32(act, 0)))) {
            char key[24];
            if (g_nkm >= MAXKM) continue;
            k = &g_km[g_nkm++]; k->sem = P32(act, 4); k->app = P32(act, 0); k->down = 0; k->ofs = 0;
            wsprintfA(key, "%08X_%d", k->sem, k->app); k->map = ini_int("Keys", key, -1);
            km_name(k, act);
            if (!km_wanted(k)) { g_nkm--; continue; }
        } k->orig = mapped ? obj_dik(P32(act, 0x20)) : -1; k->active = 1;
        if (k->map == k->orig) k->map = -1;
    }
}
static int devtype(void *dev)
{
    DWORD caps[11];
    memset(caps, 0, sizeof(caps)); caps[0] = 44;
    if (((PFN_vp)VT(dev)[3])(dev, caps) < 0) return 0;
    return caps[2] & 0xFF;
}
/* Repair: a broken mapping may have been saved permanently via SetActionMap (DirectInput user maps).
   Reset keyboard actions, BuildActionMap(DIDBAM_HWDEFAULTS = 4), then SetActionMap(DIDSAM_FORCESAVE = 2). */
typedef HRESULT (WINAPI *PFN_BAM)(void*, void*, const void*, DWORD);
static int g_direpair = -1;
static void di_defaults(void *dev, BYTE *diaf, const void *user)
{
    int n = (int)P32(diaf, 0xC), i, cnt = 0; BYTE *a = (BYTE *)P32(diaf, 0x10); HRESULT hr; char b[80];
    if (n <= 0 || n > 512 || !rd(a, n * 0x28)) return;
    for (i = 0; i < n; i++) {
        BYTE *act = a + i * 0x28; static const BYTE z[16];
        int kb = guid_eq(act + 0x10, &GUID_SysKeyboard) || (P32(act, 4) >> 24) == 0x81 || !P32(act, 0x24) || guid_eq(act + 0x10, z);
        if (!kb) continue;
        P32(act, 8) &= ~2u; memset(act + 0x10, 0, 16); P32(act, 0x20) = 0; P32(act, 0x24) = 0; cnt++;
    }
    hr = ((PFN_BAM)VT(dev)[29])(dev, diaf, user, 4);
    wsprintfA(b, "Reparatur: %d Aktionen zurueckgesetzt, BuildActionMap(HWDEFAULTS) hr=0x%08X", cnt, hr); logw(b);
}
static HRESULT WINAPI hk_SetActionMap(void *dev, void *diaf, const void *user, DWORD fl)
{
    int i, vi = -1;
    for (i = 0; i < g_namvt; i++) if (g_amvt[i].vt == VT(dev)) vi = i;
    if (vi < 0) return (HRESULT)0x80004005;
    if (diaf && rd(diaf, 0x14) && devtype(dev) == 0x13 /*DI8DEVTYPE_KEYBOARD*/) {
        g_kbdev = dev; g_diaf = diaf; g_amuser = user;
        if (g_direpair < 0) g_direpair = ini_int("ScaleUp", "DIRepair", 0);   /* default 0: repair only on request */
        if (g_direpair) {
            HRESULT hr; char b[64];
            di_defaults(dev, diaf, user);
            hr = g_amvt[vi].set(dev, diaf, user, 2 /*DIDSAM_FORCESAVE*/);
            wsprintfA(b, "Reparatur: SetActionMap(FORCESAVE) hr=0x%08X", hr); logw(b);
            if (hr >= 0) { g_direpair = 0; ini_set("ScaleUp", "DIRepair", 0); }
            g_nkm = 0; km_record(diaf);
            return hr;
        }
        km_record(diaf);
        { static int first = 1; if (first) { char b[64]; first = 0; wsprintfA(b, "SetActionMap Tastatur: %d Tasten-Aktionen", g_nkm); dlogw(b); } }
    }
    { HRESULT hr = g_amvt[vi].set(dev, diaf, user, fl);
      if (hr < 0) { char b[64]; wsprintfA(b, "SetActionMap hr=0x%08X", hr); logw(b); }
      return hr; }
}
static void km_reapply(void) { int i; for (i = 0; i < g_nkm; i++) g_km[i].down = 0; }
typedef HRESULT (WINAPI *PFN_DI8C)(HMODULE, DWORD, const GUID*, void**, void*);
static PFN_DI8C o_DI8Create;
static HRESULT WINAPI my_DI8Create(HMODULE h, DWORD ver, const GUID *riid, void **out, void *outer)
{
    HRESULT hr = o_DI8Create(h, ver, riid, out, outer);
    if (hr >= 0 && out && *out && g_namvt < 2) {
        void *dev = 0, *old;
        if (((PFN_DICreateDev)VT(*out)[3])(*out, &GUID_SysKeyboard, &dev, 0) >= 0 && dev) {
            void **vt = VT(dev); int i, have = 0;
            for (i = 0; i < g_namvt; i++) if (g_amvt[i].vt == vt) have = 1;
            hook_divt(dev);   /* hook GetDeviceState/GetDeviceData before the game starts */
            if (!have && (old = hook_slot(vt, 30, (void *)hk_SetActionMap))) {
                g_amvt[g_namvt].vt = vt; g_amvt[g_namvt].set = (PFN_SetAM)old; g_namvt++;
                logw("SetActionMap-Hook aktiv");
            }
            ((PFN_v)VT(dev)[2])(dev);
        }
    }
    return hr;
}
#define IAT_DI8CREATE 0x61B04C
static int hook_iat_di(void)
{
    void **slot = (void **)IAT_DI8CREATE;
    if (!rd(slot, 4) || (DWORD)*slot < 0x00300000) { logw("FEHLER: IAT DirectInput8Create - Keymapper aus"); return 0; }
    o_DI8Create = (PFN_DI8C)*slot;
    set_slot(slot, (void *)my_DI8Create);
    logw("IAT DirectInput8Create: Keymapper aktiv");
    return 1;
}
/* Records (DIDEVICEOBJECTDATA: +0 ofs, +4 data, +8 time, +0xC seq, +0x10 uAppData):
   remove the old keys of remapped actions, insert the new keys (GetAsyncKeyState) as the action */
static int fg_game(void) { DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid); return pid == GetCurrentProcessId(); }
static void km_filter(BYTE *rg, DWORD cbo, DWORD cap, DWORD *inout)
{
    static DWORD seq = 0x40000000; DWORD n = *inout, i, j; int k, any = 0, fg;
    for (k = 0; k < g_nkm; k++) if (g_km[k].map >= 0) any = 1;
    if (!any) return;
    for (i = j = 0; i < n; i++) {                 /* remove real records of remapped actions (by uAppData) */
        BYTE *r = rg + i * cbo; int drop = 0;
        for (k = 0; k < g_nkm; k++) if (g_km[k].active && g_km[k].map >= 0 && P32(r, 0x10) == g_km[k].app) { g_km[k].ofs = P32(r, 0); drop = 1; break; }
        if (!drop) { if (i != j) memcpy(rg + j * cbo, r, cbo); j++; }
    }
    fg = fg_game() && g_capture < 0 && !g_capblock;
    for (k = 0; k < g_nkm; k++) {                 /* add new keys */
        KMAP *m = &g_km[k]; int vk, d;
        if (m->map < 0 || !m->active) { m->down = 0; continue; }
        vk = (int)MapVirtualKeyA((m->map & 0x80) ? (0xE000 | (m->map & 0x7F)) : m->map, 3);
        d = fg && vk && (GetAsyncKeyState(vk) & 0x8000) != 0;
        if (d != m->down && j < cap) {
            BYTE *r = rg + j * cbo; memset(r, 0, cbo);
            P32(r, 0) = m->ofs ? m->ofs : m->orig >= 0 ? (DWORD)m->orig : (m->sem & 0xFF); P32(r, 4) = d ? 0x80 : 0; P32(r, 8) = GetTickCount(); P32(r, 0xC) = seq++; P32(r, 0x10) = m->app;
            m->down = d; j++;
        }
    }
    *inout = j;
}
/* fixed English names for non-character keys (GetKeyNameText uses the Windows language); sc = scan code, ext = extended flag */
static const char *key_en(int sc, int ext)
{
    static const struct { unsigned char sc, ext; const char *n; } t[] = {
        {0x01,0,"ESC"}, {0x0E,0,"BACKSPACE"}, {0x0F,0,"TAB"}, {0x1C,0,"ENTER"}, {0x1C,1,"NUM ENTER"},
        {0x1D,0,"CTRL"}, {0x1D,1,"RIGHT CTRL"}, {0x2A,0,"SHIFT"}, {0x36,0,"RIGHT SHIFT"}, {0x38,0,"ALT"},
        {0x38,1,"ALT GR"}, {0x39,0,"SPACE"}, {0x3A,0,"CAPS LOCK"}, {0x3B,0,"F1"}, {0x3C,0,"F2"}, {0x3D,0,"F3"},
        {0x3E,0,"F4"}, {0x3F,0,"F5"}, {0x40,0,"F6"}, {0x41,0,"F7"}, {0x42,0,"F8"}, {0x43,0,"F9"}, {0x44,0,"F10"},
        {0x57,0,"F11"}, {0x58,0,"F12"}, {0x45,0,"NUM LOCK"}, {0x45,1,"PAUSE"}, {0x46,0,"SCROLL LOCK"},
        {0x37,0,"NUM *"}, {0x37,1,"PRINT"}, {0x35,1,"NUM /"}, {0x4A,0,"NUM -"}, {0x4E,0,"NUM +"},
        {0x47,0,"NUM 7"}, {0x48,0,"NUM 8"}, {0x49,0,"NUM 9"}, {0x4B,0,"NUM 4"}, {0x4C,0,"NUM 5"}, {0x4D,0,"NUM 6"},
        {0x4F,0,"NUM 1"}, {0x50,0,"NUM 2"}, {0x51,0,"NUM 3"}, {0x52,0,"NUM 0"}, {0x53,0,"NUM DEL"},
        {0x47,1,"HOME"}, {0x48,1,"UP"}, {0x49,1,"PAGE UP"}, {0x4B,1,"LEFT"}, {0x4D,1,"RIGHT"}, {0x4F,1,"END"},
        {0x50,1,"DOWN"}, {0x51,1,"PAGE DOWN"}, {0x52,1,"INSERT"}, {0x53,1,"DELETE"},
        {0x5B,1,"LEFT WIN"}, {0x5C,1,"RIGHT WIN"}, {0x5D,1,"MENU"} };
    int i;
    for (i = 0; i < (int)(sizeof(t) / sizeof(t[0])); i++) if (t[i].sc == sc && t[i].ext == ext) return t[i].n;
    return 0;
}
static void key_label(int dik, char *out)
{
    char t[32]; LONG lp = ((dik & 0x7F) << 16) | ((dik & 0x80) ? (1 << 24) : 0); int i; const char *en;
    if (dik < 0) { scpy(out, "-"); return; }
    if (g_en && (en = key_en(dik & 0x7F, (dik & 0x80) != 0))) scpy(t, en);
    else if (!GetKeyNameTextA(lp, t, sizeof(t)) || !t[0]) wsprintfA(t, TR("TASTE %02X", "KEY %02X"), dik);
    for (i = 0; i < 11 && t[i]; i++) out[i] = t[i]; out[i] = 0;
}
static int vk_to_dik(int vk)
{
    int sc = (int)MapVirtualKeyA(vk, 0);
    if (!sc) return -1;
    if ((vk >= 0x21 && vk <= 0x28) || vk == 0x2D || vk == 0x2E || vk == 0x6F || vk == 0xA3 || vk == 0xA5 || vk == 0x5B || vk == 0x5C || vk == 0x90) sc |= 0x80;
    if (vk == 0x90) sc = 0x45;          /* Num */
    return sc;
}
static void km_save(KMAP *k)
{
    char key[24];
    wsprintfA(key, "%08X_%d", k->sem, k->app);
    if (k->map < 0) WritePrivateProfileStringA("Keys", key, 0, g_ini); else ini_set("Keys", key, k->map);
}
#define CAP_OPEN 1000   /* g_capture value for "key to open the menu"; v0.13: + 1..NSET = key of a spell set */
static int g_kd;
static void vk_label(int vk, char *out)   /* name of a VK key for display */
{
    int dik = vk_to_dik(vk);
    if (dik > 0) key_label(dik, out); else wsprintfA(out, "VK %02X", vk);
}
static void km_capture_poll(void)
{
    static BYTE prev[256]; static int armed; int vk;
    if (g_capture < 0) { armed = 0; return; }   /* only ask Windows for all keys while a key is being assigned (was every frame) */
    if (!armed) { armed = 1; for (vk = 0; vk < 256; vk++) prev[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0; return; }
    for (vk = 8; vk < 256; vk++) {
        int d = (GetAsyncKeyState(vk) & 0x8000) != 0;
        if (d && !prev[vk] && !(vk >= 0x10 && vk <= 0x12) && vk != cfg.key) {
            if (vk == 0x1B) { g_capture = -1; scpy(g_msg, TR("ABGEBROCHEN", "CANCELLED")); g_msgt = 120; }
            else if (g_capture == CAP_OPEN) { char nm[16];
                cfg.key = vk; ini_set("ScaleUp", "Key", vk); g_kd = 1;   /* g_kd: a new key does not close the menu immediately */
                vk_label(vk, nm); wsprintfA(g_msg, TR("MENUE-TASTE: %s", "MENU KEY: %s"), nm); g_msgt = 180; g_capture = -1; }
            else if (g_capture > CAP_OPEN && g_capture <= CAP_OPEN + NSET) { char nm[16], kn[8]; int k = g_capture - CAP_OPEN - 1, o;   /* v0.13: Delete / Backspace = no key */
                if (vk == 0x2E || vk == 0x08) vk = 0;
                for (o = 0; o < NSET; o++) if (o != k && vk && g_setkey[o] == vk) { g_setkey[o] = 0; wsprintfA(kn, "Key%d", o + 1); ini_set("SpellSets", kn, 0); }
                g_setkey[k] = vk; wsprintfA(kn, "Key%d", k + 1); ini_set("SpellSets", kn, vk);
                if (vk) vk_label(vk, nm); else scpy(nm, "-");
                wsprintfA(g_msg, TR("SATZ %d: TASTE %s", "SET %d: KEY %s"), k + 1, nm); g_msgt = 180; g_capture = -1; if (!vk) { g_capblock = 20; prev[0x2E] = prev[0x08] = 1; return; } }
            else { int dik = vk_to_dik(vk);
                if (dik > 0 && g_capture < g_nkm) { KMAP *k = &g_km[g_capture]; char nm[16]; int o, old = k->map >= 0 ? k->map : k->orig;
                    for (o = 0; o < g_nkm; o++) {            /* key already in use -> swap */
                        KMAP *b = &g_km[o]; int cur = b->map >= 0 ? b->map : b->orig;
                        if (o != g_capture && b->active && cur == dik) { b->map = old == b->orig ? -1 : old; km_save(b); }
                    }
                    k->map = dik == k->orig ? -1 : dik; km_save(k);
                    km_reapply(); key_label(dik, nm);
                    wsprintfA(g_msg, TR("BELEGT: %s", "ASSIGNED: %s"), nm); g_msgt = 180; }
                g_capture = -1; }
            if (g_msgt > 1000) g_msgt = 0;
            g_capblock = 20;
        }
        prev[vk] = (BYTE)d;
    }
}

/* ======================================================================= */
/* Widgets (coordinates in EmberSight UI space)                              */
/* ======================================================================= */
static int g_save;
static int hit(int x, int y, int w, int h) { return g_mousemode && g_ux >= x && g_ux < x + w && g_uy >= y && g_uy < y + h; }
static int button(int x, int y, int w, int h, const char *t, int enabled)
{
    int over = enabled && hit(x, y, w, h);
    rect((float)x, (float)y, (float)w, (float)h, !enabled ? 0x80303030 : over ? 0xE0806030 : 0xC0403020);
    text(x + (w - slen(t) * 6 * g_s) / 2, y + (h - 7 * g_s) / 2, t, enabled ? 0xFFFFE0A0 : 0xFF707070);
    return over && g_click;
}
/* ON/OFF switch on the right of the row; clicking anywhere on the row toggles */
static int toggle(int x, int y, int w, const char *label, int on)
{
    int s = g_s, sw = 22 * s, sh = 9 * s, sx = x + w - sw, rowh = 11 * s;
    int over = hit(x, y - s, w, rowh);
    text(x, y + s, label, over ? 0xFFFFFFFF : 0xFFD0D0D0);
    rect((float)sx, (float)y, (float)sw, (float)sh, on ? 0xFF2E8B3A : 0xFF505050);
    rect((float)(on ? sx + sw - sh + s : sx + s), (float)(y + s), (float)(sh - 2 * s), (float)(sh - 2 * s), 0xFFF0F0F0);
    return over && g_click ? !on : on;
}
static int slider(int id, int tx, int ty, int tw, int n, int cur)
{
    int i, kx, s = g_s;
    rect((float)tx, (float)ty, (float)tw, (float)(2 * s), 0xFF808080);
    for (i = 0; i < n; i++) rect((float)(tx + tw * i / (n - 1) - s / 2), (float)(ty - 2 * s), (float)s, (float)(6 * s), 0xFFA0A0A0);
    if (g_mousemode) {
        if (g_btn && !g_drag && g_ux >= tx - 6 * s && g_ux <= tx + tw + 6 * s && g_uy >= ty - 8 * s && g_uy <= ty + 10 * s) g_drag = id;
        if (g_drag == id) {
            int st = ((g_ux - tx) * (n - 1) + tw / 2) / tw;
            if (st < 0) st = 0; if (st > n - 1) st = n - 1;
            if (st != cur) { cur = st; g_save |= id; }
        }
    }
    kx = tx + tw * cur / (n - 1);
    rect((float)(kx - 3 * s), (float)(ty - 4 * s), (float)(6 * s), (float)(10 * s), g_drag == id ? 0xFFFFD060 : 0xFFE0A040);
    return cur;
}
static void fmt_num(char *b, int v)   /* 12345 -> "12.345" */
{
    char t[16]; int n, i, j = 0, neg = v < 0;
    if (neg) v = -v;
    wsprintfA(t, "%d", v); n = slen(t);
    if (neg) b[j++] = '-';
    for (i = 0; i < n; i++) { b[j++] = t[i]; if ((n - i - 1) % 3 == 0 && i < n - 1) b[j++] = '.'; }
    b[j] = 0;
}
/* section heading with separator line */
static void sect(int x, int *y, int w, const char *t)
{
    int s = g_s;
    text(x, *y, t, 0xFFFFB060);
    rect((float)(x + (slen(t) + 1) * 6 * s), (float)(*y + 3 * s), (float)(w - (slen(t) + 1) * 6 * s), (float)s, 0x60FFB060);
    *y += 10 * s + 2 * s;
}
/* hint line when a function is not available (roar.dll loaded or hook place taken) */
static int na_line(int x, int *y, int hk)
{
    if (hk < 0 || g_hk[hk]) return 0;
    text(x, *y, TR("AUS: HOOK-STELLE BELEGT (SIEHE SCALEUP.LOG)", "OFF: HOOK PLACE TAKEN (SEE SCALEUP.LOG)"), 0xFFFF7050);
    *y += 10 * g_s + 2 * g_s;
    return 1;
}

/* ======================================================================= */
/* Buff display: effect list of the unit [U+0xCEC] (managed by 0x42FA60 every frame):                   */
/* +0xC count, +0x18 array of 0x18 bytes: +0 GoalQuality ID, +4 remaining time (counts down), +8 value   */
/* ======================================================================= */
static const char *const buf_name_l[2][33] = { { "GIFT / SAEURE", "SICHT", "GEHOER", "BLIND", "EINGEFROREN", "VERLANGSAMT",
    "SCHUTZHAUT", "RESISTENZ", "UNSICHTBAR", "UNSICHTBAR (FEUER)", "ANGRIFFSTEMPO", "FURCHT", "BEKEHRUNG", "EILE",
    "REGENERATION", "BANNEN", "IMMUN (KATASTROPHEN)", "ZIELEN", "MAGEN", "MANAFLUSS", "AUSDAUER", "FEUERKRAFT",
    "FEUERQUELLE", "RUESTUNG", "RESISTENZ", "SPIEGEL", "SUPERSPIEGEL", "MONSTER AUFSPUEREN", "LAIRS AUFSPUEREN",
    "MISSION AUFSPUEREN", "BLINK", "BLINK (ERWEITERT)", "HIMMELSSCHUTZ" },
  { "POISON / ACID", "SIGHT", "HEARING", "BLIND", "FROZEN", "SLOWED", "SKIN SHIELD", "RESISTANCE", "INVISIBLE",
    "INVISIBLE (FIRE)", "ATTACK SPEED", "FEAR", "CONVERT", "HASTE", "REGENERATION", "DISPEL", "IMMUNE (DISASTERS)", "AIM",
    "STOMACH", "MANA INFLOW", "STAMINA", "FIRE POWER", "FIRE SOURCE", "ARMOR", "RESISTANCE", "MIRROR", "SUPER MIRROR",
    "DETECT MONSTERS", "DETECT LAIRS", "DETECT MISSION", "BLINK", "BLINK (EXTENDED)", "HEAVEN DEFENSE" } };
#define buf_name buf_name_l[g_en]
static struct { int id, occ, seen; float mx, last; } g_bt[32]; static int g_nbt; static BYTE *g_btU;
static int buff_list(BYTE **arr)
{
    BYTE *m; int n;
    if (!g_U || !rd(g_U + 0xCEC, 4) || !(m = (BYTE *)P32(g_U, 0xCEC)) || !rd(m, 0x1C)) return 0;
    n = (int)P32(m, 0xC); *arr = (BYTE *)P32(m, 0x18);
    if (n <= 0 || n > 64 || !rd(*arr, n * 0x18)) return 0;
    return n;
}
static int buff_ok(BYTE *e) { int id = (int)P32(e, 0); float t = PF(e, 4); return id >= 0 && id <= 32 && t > 0 && t < 1e8f; }
static float g_brate = 1; static float g_bsum; static DWORD g_bms, g_btick;   /* time unit: decrease of the remaining time per second */
static int buff_active(void)
{
    BYTE *a; int n = buff_list(&a), i;
    for (i = 0; i < n; i++) if (buff_ok(a + i * 0x18)) return 1;
    g_nbt = 0;
    return 0;
}
static int buff_pv(void) { return g_bpv && cfg.visible; }
/* v0.09: preset or free position of the buff display; drag with the EmberSight overlay mouse (menu open) */
static int g_fdrag, g_fdx, g_fdy;
static void buff_place(int *px, int *py, int w, int h)
{
    int x, y, s = g_s, mx = -100000, my = 0, over;
    if (g_bfx >= 0) { x = g_bfx * g_uw / 1000; y = g_bfy * g_uh / 1000; }
    else { x = cfg.bufpos % 2 == 0 ? g_uw - w - 8 * s : 8 * s;
           y = cfg.bufpos < 2 ? g_uh / 8 : cfg.bufpos < 4 ? (g_uh - h) / 2 : g_uh - h - g_uh / 8; }
    if (g_om && g_orw > 0 && g_orh > 0) { mx = (int)(g_omx * g_gw / g_orw / g_k); my = (int)(g_omy * g_gh / g_orh / g_k); }
    over = mx >= x && mx < x + w && my >= y && my < y + h;
    if (g_om && g_obtn) {
        if (!g_fdrag && g_opress && over && !g_oover) { g_fdrag = 1; g_fdx = mx - x; g_fdy = my - y; }
        if (g_fdrag) { x = mx - g_fdx; y = my - g_fdy; }
    } else if (g_fdrag) { g_fdrag = 0; ini_set("Buffs", "X", g_bfx); ini_set("Buffs", "Y", g_bfy); }
    if (x > g_uw - w) x = g_uw - w; if (y > g_uh - h) y = g_uh - h; if (x < 0) x = 0; if (y < 0) y = 0;
    if (g_fdrag) { g_bfx = x * 1000 / g_uw; g_bfy = y * 1000 / g_uh; }
    if (g_om && (over || g_fdrag)) rect((float)(x - s), (float)(y - s), (float)(w + 2 * s), (float)(h + 2 * s), g_fdrag ? 0x80FFD060 : 0x50FFD060);
    *px = x; *py = y;
}
static void buff_hud(void)
{
    BYTE *a; int n = buff_list(&a), i, j, k, rows = 0, s = g_s, lh, pad, rh, w, h, x, y;
    int idx[32], slot[32]; char l[24];
    if (g_btU != g_U) { g_nbt = 0; g_btU = g_U; }
    { DWORD now = GetTickCount(), dms = now - g_btick; float d = 0; int c = 0;   /* estimate the time unit from the decrease */
      for (j = 0; j < g_nbt; j++) for (i = 0; i < n; i++) { BYTE *e = a + i * 0x18;
          if (buff_ok(e) && (int)P32(e, 0) == g_bt[j].id && g_bt[j].occ == 0 && PF(e, 4) < g_bt[j].last) { d += g_bt[j].last - PF(e, 4); c++; break; } }
      if (c && g_btick && dms < 500) { g_bsum += d / c; g_bms += dms;
          if (g_bms >= 1000) { float r = g_bsum * 1000.0f / g_bms; if (r > 0.05f) g_brate = r > 200 ? 1000 : r > 20 ? 100 : 1; g_bsum = 0; g_bms = 0; } }
      g_btick = now; }
    for (j = 0; j < g_nbt; j++) g_bt[j].seen = 0;
    for (i = 0; i < n && rows < 32; i++) {
        BYTE *e = a + i * 0x18; int id, occ = 0; float t;
        if (!buff_ok(e)) continue;
        id = (int)P32(e, 0); t = PF(e, 4);
        for (k = 0; k < rows; k++) if ((int)P32(a + idx[k] * 0x18, 0) == id) occ++;
        for (j = 0; j < g_nbt; j++) if (g_bt[j].id == id && g_bt[j].occ == occ) break;
        if (j == g_nbt) { if (g_nbt >= 32) continue; g_nbt++; g_bt[j].id = id; g_bt[j].occ = occ; g_bt[j].mx = t; }
        else if (t > g_bt[j].last + 0.5f * g_brate || t > g_bt[j].mx) g_bt[j].mx = t;   /* newly cast / extended */
        g_bt[j].last = t; g_bt[j].seen = 1; slot[rows] = j; idx[rows++] = i;
    }
    if (rows) {
        /* one line per effect; only merge known combinations of one spell (same remaining time) */
        static const struct { unsigned need, eat; const char *de, *en; } cmb[] = {
            { (1u << 21) | (1u << 10), (1u << 21) | (1u << 10), "RAGE (WUT)", "RAGE" },
            { (1u << 5) | (1u << 10), (1u << 5) | (1u << 10), "VERLANGSAMT", "SLOWED" },
            { 1u << 6, (1u << 6) | (1u << 7) | (1u << 23) | (1u << 24), "SCHUTZHAUT", "SKIN SHIELD" },
            { 1u << 13, (1u << 13) | (1u << 10), "EILE", "HASTE" },
            { 1u << 3, (1u << 3) | (1u << 1) | (1u << 2), "BLIND", "BLIND" } };
        int rk[64], nr = 0, cols, per, cw, k2, ss, avail; const char *rn[64]; unsigned used[32];
        for (k = 0; k < rows; k++) used[k] = 0;
        for (k = 0; k < rows && nr < 64; k++) {
            float t = PF(a + idx[k] * 0x18, 4); unsigned m = 0; int c;
            if (used[k]) continue;
            for (k2 = k; k2 < rows; k2++) { float d = PF(a + idx[k2] * 0x18, 4) - t; if (!used[k2] && d < 0.05f * g_brate && d > -0.05f * g_brate) m |= 1u << ((int)P32(a + idx[k2] * 0x18, 0) & 31); }
            for (c = 0; c < (int)(sizeof(cmb) / sizeof(cmb[0])); c++) if ((m & cmb[c].need) == cmb[c].need) break;
            if (c < (int)(sizeof(cmb) / sizeof(cmb[0]))) {
                for (k2 = k; k2 < rows; k2++) { float d = PF(a + idx[k2] * 0x18, 4) - t; int id2 = (int)P32(a + idx[k2] * 0x18, 0);
                    if (!used[k2] && d < 0.05f * g_brate && d > -0.05f * g_brate && (cmb[c].eat & (1u << (id2 & 31)))) used[k2] = 1; }
                rk[nr] = k; rn[nr++] = g_en ? cmb[c].en : cmb[c].de;
            } else {
                int id = (int)P32(a + idx[k] * 0x18, 0);
                for (k2 = k; k2 < rows; k2++) { float d = PF(a + idx[k2] * 0x18, 4) - t;
                    if (!used[k2] && (int)P32(a + idx[k2] * 0x18, 0) == id && d < 0.05f * g_brate && d > -0.05f * g_brate) used[k2] = 1; }
                rk[nr] = k; rn[nr++] = id >= 0 && id <= 32 ? buf_name[id] : "?";
            }
        }
        /* size: with many lines use columns (max. 3) and a smaller scale until it fits */
        ss = s; avail = g_uh * 3 / 4;
        for (;;) {
            lh = 10 * ss; pad = 3 * ss; rh = lh + 4 * ss; per = (avail - 2 * pad) / rh; if (per < 1) per = 1;
            cols = (nr + per - 1) / per;
            if (cols <= 3 || ss <= 1) break;
            ss--;
        }
        if (cols > 3) cols = 3;
        per = (nr + cols - 1) / cols;
        { int os = g_s; g_s = ss; s = ss;
          cw = 24 * 6 * s + 2 * pad; w = cols * cw; h = per * rh + 2 * pad - 2 * s;
          buff_place(&x, &y, w, h);
          rect((float)x, (float)y, (float)w, (float)h, 0x90000000);
          for (j = 0; j < nr; j++) {
              int k = rk[j]; float t = PF(a + idx[k] * 0x18, 4), mx = g_bt[slot[k]].mx;
              int sec = (int)(t / g_brate + 0.99f), xx = x + (j / per) * cw, yy = y + pad + (j % per) * rh, bw = cw - 2 * pad; char nm[20];
              { int q = 0; while (q < 17 && rn[j][q]) { nm[q] = rn[j][q]; q++; } nm[q] = 0; }
              if (sec >= 60) wsprintfA(l, "%d:%02d", sec / 60, sec % 60); else wsprintfA(l, "%d S", sec);
              text(xx + pad, yy, nm, 0xFFFFE0A0);
              text(xx + cw - pad - slen(l) * 6 * s, yy, l, sec <= 10 ? 0xFFFF7050 : 0xFFFFFFFF);
              rect((float)(xx + pad), (float)(yy + 8 * s), (float)bw, (float)(2 * s), 0x50FFFFFF);
              rect((float)(xx + pad), (float)(yy + 8 * s), bw * (mx > 0 ? (t < mx ? t / mx : 1) : 1), (float)(2 * s), sec <= 10 ? 0xFFFF7050 : 0xFF60C0FF);
          }
          g_s = os; }
    }
    if (!rows && buff_pv()) {   /* v0.09: example while moving the window */
        static const char *const en[2][2] = { { "BEISPIEL-BUFF", "BEISPIEL-DEBUFF" }, { "EXAMPLE BUFF", "EXAMPLE DEBUFF" } };
        int cw, bw; pad = 3 * s; rh = 10 * s + 4 * s; cw = 24 * 6 * s + 2 * pad; bw = cw - 2 * pad; w = cw; h = 2 * rh + 2 * pad - 2 * s;
        buff_place(&x, &y, w, h);
        rect((float)x, (float)y, (float)w, (float)h, 0x90000000);
        for (j = 0; j < 2; j++) {
            int yy = y + pad + j * rh; const char *tl = j ? "8 S" : "1:30";
            text(x + pad, yy, en[g_en][j], 0xFFFFE0A0);
            text(x + cw - pad - slen(tl) * 6 * s, yy, tl, j ? 0xFFFF7050 : 0xFFFFFFFF);
            rect((float)(x + pad), (float)(yy + 8 * s), (float)bw, (float)(2 * s), 0x50FFFFFF);
            rect((float)(x + pad), (float)(yy + 8 * s), (float)(j ? bw / 5 : bw * 3 / 4), (float)(2 * s), j ? 0xFFFF7050 : 0xFF60C0FF);
        }
    }
    for (i = j = 0; i < g_nbt; i++) if (g_bt[i].seen) g_bt[j++] = g_bt[i];   /* forget expired ones */
    g_nbt = j;
}

/* ======================================================================= */
/* Menu tabs                                                                 */
/* ======================================================================= */
static int g_req_inv;
static void tab_dragon(int x, int y, int w, int ingame)
{
    char l[80], a[24], b[24]; int s = g_s, lh = 10 * s, n;
    sect(x, &y, w, "STATUS");
    if (!ingame) { text(x, y, TR("KEIN SPIELER AKTIV", "NO PLAYER ACTIVE"), 0xFF909090); y += 3 * lh; }
    else {
        int lvl = (int)P32(g_U, 0xE44), xp = (int)PF(g_U, 0xE40), next = lvl * lvl * 500;
        fmt_num(a, xp); fmt_num(b, next);
        wsprintfA(l, TR("STUFE %d   XP %s / %s", "LEVEL %d   XP %s / %s"), lvl, a, b); text(x, y, l, 0xFFFFFFFF); y += lh;
        if (g_H) { wsprintfA(l, "HP %d/%d", (int)PF(g_H, 8), (int)PF(g_H, 0xC)); text(x, y, l, 0xFFC0C0C0); }
        y += lh;
        wsprintfA(l, TR("AUSDAUER %d/%d   SATT %d/%d", "STAMINA %d/%d   FED %d/%d"), (int)PF(g_U, 0xE5C), (int)PF(g_U, 0xE38), (int)PF(g_U, 0xE60), (int)PF(g_U, 0xE3C));
        text(x, y, l, 0xFFC0C0C0); y += lh;
    }
    y += 4 * s;
    sect(x, &y, w, TR("FLUGHOEHE", "ALTITUDE"));
    na_line(x, &y, -1);
    n = toggle(x, y, w, TR("FLUGHOEHE OHNE GRENZE", "NO ALTITUDE LIMIT"), cfg.nohlim); if (n != cfg.nohlim) { cfg.nohlim = n; ini_set("Dragon", "NoHeightLimit", n); } y += lh + 3 * s;
    if (ingame && P32(g_U, 0xF9C) == 2) { wsprintfA(l, TR("HOEHE %d  ZIEL %d  MAX %d", "HEIGHT %d  TARGET %d  MAX %d"), (int)PF(g_U, 0xE0C), (int)PF(g_U, 0xE20), (int)PF(g_U, 0xE1C)); text(x, y, l, 0xFF909090); }
    else text(x, y, TR("(WERTE NUR IM FLUG)", "(VALUES ONLY WHILE FLYING)"), 0xFF909090);
}
static void tab_target(int x, int y, int w)
{
    char l[96]; int s = g_s, lh = 10 * s, bw = 4 * 6 * s, sx = x + w * 11 / 20, sw = w - (sx - x) - 6 * s;
    sect(x, &y, w, TR("AUTO-ZIEL (TASTE AUTO/NAECHSTES ZIEL)", "AUTO TARGET (KEY AUTO/NEXT TARGET)"));
    na_line(x, &y, HK_AIM);
    if (button(x, y, bw, lh, "<", 1)) { cfg.aimmode = (cfg.aimmode + NAMODE - 1) % NAMODE; ini_set("AutoTarget", "Mode", cfg.aimmode); }
    text(x + (w - slen(aim_modes[cfg.aimmode]) * 6 * s) / 2, y + 2 * s, aim_modes[cfg.aimmode], 0xFFFFFFFF);
    if (button(x + w - bw, y, bw, lh, ">", 1)) { cfg.aimmode = (cfg.aimmode + 1) % NAMODE; ini_set("AutoTarget", "Mode", cfg.aimmode); }
    y += lh + 5 * s;
#define AROW(lbl, id, var, n, val, unit) \
    if (!cfg.var) wsprintfA(l, TR("%s: SPIEL", "%s: GAME"), lbl); else wsprintfA(l, "%s: %d%s", lbl, val, unit); \
    text(x, y, l, cfg.var ? 0xFFFFFFFF : 0xFFA0A0A0); cfg.var = slider(id, sx, y + 3 * s, sw, n, cfg.var); y += lh + 3 * s;
    AROW(TR("REICHWEITE", "RANGE"), 256, aimrng, NAR, aim_rng[cfg.aimrng], "")
    AROW(TR("NAHRADIUS", "NEAR RADIUS"), 512, aimnear, NANR, aim_near[cfg.aimnear], "")
    AROW(TR("BLICKWINKEL", "VIEW ANGLE"), 1024, aimang, NAA, aim_ang[cfg.aimang], TR(" GRAD", " DEG"))
#undef AROW
    if (!cfg.aimmin) scpy(l, TR("MINDESTABSTAND: AUS", "MIN. DISTANCE: OFF")); else wsprintfA(l, TR("MINDESTABSTAND: %d", "MIN. DISTANCE: %d"), aim_min[cfg.aimmin]);
    text(x, y, l, cfg.aimmin ? 0xFFFFFFFF : 0xFFA0A0A0); cfg.aimmin = slider(2048, sx, y + 3 * s, sw, NAM, cfg.aimmin); y += lh + 3 * s;
    if (g_U) { wsprintfA(l, TR("AKTUELL: WEITE %d  NAH %d  WINKEL %d", "CURRENT: RANGE %d  NEAR %d  ANGLE %d"), (int)PF(g_U, 0xE28), (int)PF(g_U, 0xE2C), (int)PF(g_U, 0xE30)); text(x, y, l, 0xFF909090); }
    y += lh + 4 * s;
    text(x, y, TR("MODUS SORTIERT DIE KANDIDATEN, REGLER AENDERN DIE SUCHE.", "MODE SORTS THE CANDIDATES, SLIDERS CHANGE THE SEARCH."), 0xFF707070);
}
#define DIF_BITS (16777216 | 33554432 | 67108864 | 134217728 | 268435456 | 536870912)
static void tab_diff(int x, int y, int w)
{
    static const char pre[4][6] = { { 1, 1, 2, 3, 1, 4 }, { 4, 4, 4, 4, 4, 4 }, { 7, 8, 6, 5, 8, 7 }, { 9, 10, 7, 6, 10, 9 } };   /* dpd dhp das dms drg dxp */
    static const char *const pn[2][4] = { { "LEICHT", "NORMAL", "SCHWER", "ALBTRAUM" }, { "EASY", "NORMAL", "HARD", "NIGHTMARE" } };
    char l[80]; int s = g_s, lh = 10 * s, sx = x + w * 11 / 20, sw = w - (sx - x) - 6 * s, bw = (w - 6 * s) / 4, k, *dv[6];
    dv[0] = &cfg.dpd; dv[1] = &cfg.dhp; dv[2] = &cfg.das; dv[3] = &cfg.dms; dv[4] = &cfg.drg; dv[5] = &cfg.dxp;
    sect(x, &y, w, TR("VOREINSTELLUNG", "PRESET"));
    na_line(x, &y, -1);
    for (k = 0; k < 4; k++) {
        int j, on = 1; for (j = 0; j < 6; j++) if (*dv[j] != pre[k][j]) on = 0;
        if (button(x + k * (bw + 2 * s), y, bw, lh + 2 * s, pn[g_en][k], !on)) { for (j = 0; j < 6; j++) *dv[j] = pre[k][j]; diff_save(); }
    }
    y += lh + 8 * s;
#define DROW(lbl, var, id) wsprintfA(l, lbl, dif_f[cfg.var]); text(x, y, l, cfg.var != DIF1 ? 0xFFFFFFFF : 0xFFA0A0A0); \
    cfg.var = slider(id, sx, y + 3 * s, sw, NDIF, cfg.var); y += lh + 4 * s;
    DROW(TR("SCHADEN AM SPIELER: %d %%", "DAMAGE TO PLAYER: %d %%"), dpd, 16777216)
    if (!g_hk[HK_DMG]) { text(x, y, TR("(SCHADEN-HOOK BELEGT - WIRKUNGSLOS)", "(DAMAGE HOOK TAKEN - NO EFFECT)"), 0xFFFF7050); y += lh; }
    DROW(TR("GEGNER-LEBENSPUNKTE: %d %%", "ENEMY HIT POINTS: %d %%"), dhp, 33554432)
    DROW(TR("GEGNER-ANGRIFFSTEMPO: %d %%", "ENEMY ATTACK SPEED: %d %%"), das, 67108864)
    DROW(TR("GEGNER-LAUFTEMPO: %d %%", "ENEMY MOVE SPEED: %d %%"), dms, 134217728)
    DROW(TR("GEGNER-REGENERATION: %d %%", "ENEMY REGENERATION: %d %%"), drg, 268435456)
    DROW(TR("XP FUER KILLS: %d %%", "XP FOR KILLS: %d %%"), dxp, 536870912)
#undef DROW
    if (!g_hk[HK_XP]) { text(x, y, TR("(XP-HOOK BELEGT - WIRKUNGSLOS)", "(XP HOOK TAKEN - NO EFFECT)"), 0xFFFF7050); y += lh; }
    text(x, y, TR("GEGNER = ALLE NICHT EIGENEN (AUCH NEUE), OHNE ZIVILISTEN; BUFF-WERTE BLEIBEN.", "ENEMIES = ALL NOT OWN SIDE (ALSO NEW), NO CIVILIANS; BUFF VALUES KEPT."), 0xFF909090); y += lh + 5 * s;
    {   /* invasions of the current area (timers Area+0x18C.., rate +0x198, period +0x174.., group size +0x180..) */
        static const char *const iz[2][3] = { { "KLEIN", "MITTEL", "GROSS" }, { "SMALL", "MEDIUM", "BIG" } };
        BYTE *a = inv_area(); int hw3 = (w - 4 * s) / 3;
        if (a && rd(a + 0xAC, 4) && rd((void *)P32(a, 0xAC), 2)) wsprintfA(l, TR("INVASION: %.30s", "INVASION: %.30s"), (const char *)P32(a, 0xAC));
        else scpy(l, TR("INVASION (NUR IM SPIEL)", "INVASION (IN GAME ONLY)"));
        sect(x, &y, w, l);
        for (k = 0; k < 3; k++) {
            char b[40]; int bx = x + k * (hw3 + 2 * s);
            wsprintfA(b, TR("%s AUSLOESEN", "START %s"), iz[g_en][k]);
            if (button(bx, y, hw3, lh, b, a != 0)) g_req_inv = k + 1;
            if (a) {
                float t = PF(a, 0x18C + k * 4), r = PF(a, 0x198), p = PF(a, 0x174 + k * 4);
                if (p <= 0) scpy(b, TR("NIE VON SELBST", "NEVER BY ITSELF"));
                else if (t > 0 && r > 0) wsprintfA(b, TR("IN %d S, ~%d MONSTER", "IN %d S, ~%d MONSTERS"), (int)(t / r), (int)PF(a, 0x180 + k * 4));
                else wsprintfA(b, TR("PAUSIERT, ~%d MONSTER", "PAUSED, ~%d MONSTERS"), (int)PF(a, 0x180 + k * 4));
                text(bx, y + lh + 2 * s, b, 0xFF909090);
            }
        }
        y += 2 * lh + 6 * s;
    }
    {   /* lairs */
        int n;
        sect(x, &y, w, "LAIRS");
        n = toggle(x, y, w, TR("NEUE LAIRS TROTZ STADT", "NEW LAIRS DESPITE TOWN"), cfg.lairnb);
        if (n != cfg.lairnb) { cfg.lairnb = n; ini_set("Difficulty", "LairsIgnoreTown", n); } y += lh + 3 * s;
        if (!g_hk[HK_LAIR]) { text(x, y, TR("(STADT-SPERRE: BYTE BELEGT - WIRKUNGSLOS)", "(TOWN BLOCK: BYTE TAKEN - NO EFFECT)"), 0xFFFF7050); y += lh; }
        y += 2 * s;
        wsprintfA(l, TR("LAIR-TEMPO (BAU + PRODUKTION): x%d.%d", "LAIR SPEED (BUILD + PRODUCTION): x%d.%d"), lt_f[cfg.lairsp] / 100, lt_f[cfg.lairsp] % 100 / 10);
        text(x, y, l, cfg.lairsp ? 0xFFFFFFFF : 0xFFA0A0A0); y += lh;
        cfg.lairsp = slider(1073741824, x + 3 * s, y + 3 * s, w - 6 * s, NLT, cfg.lairsp); y += lh + 5 * s;
    }
    {   /* v0.13: elite enemies */
        int n;
        sect(x, &y, w, TR("ELITE-GEGNER", "ELITE ENEMIES"));
        if (!cfg.elch) scpy(l, TR("HAEUFIGKEIT: AUS", "CHANCE: OFF")); else wsprintfA(l, TR("HAEUFIGKEIT: %d %% DER MONSTER", "CHANCE: %d %% OF MONSTERS"), el_ch[cfg.elch]);
        text(x, y, l, cfg.elch ? 0xFFFFFFFF : 0xFFA0A0A0); cfg.elch = slider(16384, sx, y + 3 * s, sw, NELC, cfg.elch); y += lh + 4 * s;
        wsprintfA(l, TR("STAERKE: HP X%d, SCHADEN X%d.%02d", "STRENGTH: HP X%d, DAMAGE X%d.%02d"), el_f[cfg.elst].hp / 100, el_f[cfg.elst].dmg / 100, el_f[cfg.elst].dmg % 100);
        text(x, y, l, cfg.elch ? 0xFFFFFFFF : 0xFFA0A0A0); cfg.elst = slider(32768, sx, y + 3 * s, sw, NELS, cfg.elst); y += lh + 4 * s;
        n = toggle(x, y, w, TR("ELITE-GEGNER IM SPIEL MARKIEREN", "MARK ELITE ENEMIES IN GAME"), cfg.elmark); if (n != cfg.elmark) { cfg.elmark = n; ini_set("Elite", "EliteMarker", n); } y += lh + 3 * s;
        wsprintfA(l, TR("BELOHNUNG: XP X%d, ZAEHLT 3-FACH FUER BOUNTY UND ALS STERN-GEGNER.", "REWARD: XP X%d, COUNTS 3 TIMES FOR BOUNTY AND AS STAR ENEMY."), el_f[cfg.elst].xp / 100); text(x, y, l, 0xFF909090);
    }
}
static int g_kmpage;
static void tab_keys(int x0, int py, int w, int ph)
{
    char l[80], kn[16]; int s = g_s, lh = 10 * s, y, i, rows, n = 0, pages, shown;
    int idx[MAXKM];
    y = py;
    {   /* key to open the menu (EmberSight single mode) */
        int bw1 = 7 * 6 * s, bw2 = 3 * 6 * s + 4 * s, bx2 = x0 + w - bw2, bx1 = bx2 - 2 * s - bw1;
        text(x0, y + 2 * s, TR("MENUE OEFFNEN", "OPEN MENU"), cfg.key != SU_KEY_DEF ? 0xFF80FF80 : 0xFFFFE0A0);
        if (g_capture == CAP_OPEN) scpy(kn, "???"); else vk_label(cfg.key, kn);
        text(bx1 - 12 * 6 * s, y + 2 * s, kn, g_capture == CAP_OPEN ? 0xFFFFD060 : 0xFFFFFFFF);
        if (button(bx1, y, bw1, lh, TR("AENDERN", "CHANGE"), g_capture < 0)) { g_capture = CAP_OPEN; scpy(g_msg, TR("TASTE DRUECKEN (ESC = ABBRUCH)", "PRESS KEY (ESC = CANCEL)")); g_msgt = 100000; }
        if (button(bx2, y, bw2, lh, TR("STD", "DEF"), cfg.key != SU_KEY_DEF && g_capture < 0)) { cfg.key = SU_KEY_DEF; ini_set("ScaleUp", "Key", SU_KEY_DEF); scpy(g_msg, TR("MENUE-TASTE: F11", "MENU KEY: F11")); g_msgt = 180; }
        y += lh + 1 * s;
        text(x0, y + 2 * s, TR("(NUR IM EINZELMODUS VON EMBERSIGHT; SONST EINFG -> SCALEUP)", "(ONLY IN EMBERSIGHT SINGLE MODE; ELSE INSERT -> SCALEUP)"), 0xFF707070);
        y += lh + 3 * s;
        rect((float)x0, (float)y, (float)w, (float)s, 0x60FFB060);
        y += 5 * s;
    }
    if (na_line(x0, &y, HK_KEYS)) return;
    for (i = 0; i < g_nkm; i++) if (g_km[i].active) idx[n++] = i;
    if (!g_nkm) { text(x0, y, TR("NOCH KEINE TASTENBELEGUNG ERKANNT", "NO KEY BINDINGS DETECTED YET"), 0xFF909090); y += lh; text(x0, y, TR("(SPIEL EINMAL STARTEN / LEVEL LADEN)", "(START THE GAME / LOAD A LEVEL)"), 0xFF909090); }
    rows = (ph - (y - py) - 5 * lh - 10 * s) / (lh + 2 * s); if (rows < 3) rows = 3;
    pages = n ? (n + rows - 1) / rows : 1; if (g_kmpage >= pages) g_kmpage = pages - 1; if (g_kmpage < 0) g_kmpage = 0;
    for (shown = g_kmpage * rows; shown < n && shown < (g_kmpage + 1) * rows; shown++) {
        KMAP *k = &g_km[idx[shown]]; int cur = k->map >= 0 ? k->map : k->orig, bw1 = 7 * 6 * s, bw2 = 3 * 6 * s + 4 * s;
        int bx2 = x0 + w - bw2, bx1 = bx2 - 2 * s - bw1, nm;
        char t[20], dn[40]; km_disp(k->name, dn); for (nm = 0; nm < 17 && dn[nm]; nm++) t[nm] = dn[nm]; t[nm] = 0;
        text(x0, y + 2 * s, t, k->map >= 0 ? 0xFF80FF80 : 0xFFD0D0D0);
        if (g_capture == idx[shown]) scpy(kn, "???"); else key_label(cur, kn);
        text(bx1 - 12 * 6 * s, y + 2 * s, kn, g_capture == idx[shown] ? 0xFFFFD060 : 0xFFFFFFFF);
        if (button(bx1, y, bw1, lh, TR("AENDERN", "CHANGE"), g_capture < 0)) { g_capture = idx[shown]; scpy(g_msg, TR("TASTE DRUECKEN (ESC = ABBRUCH)", "PRESS KEY (ESC = CANCEL)")); g_msgt = 100000; }
        if (button(bx2, y, bw2, lh, TR("STD", "DEF"), k->map >= 0 && g_capture < 0)) {
            k->map = -1; km_save(k); km_reapply();
            scpy(g_msg, TR("STANDARD WIEDERHERGESTELLT", "DEFAULT RESTORED")); g_msgt = 180; }
        y += lh + 2 * s;
    }
    y = py + ph - lh;
    if (g_capture >= 0) text(x0, y - 3 * lh - 7 * s, TR("NEUE TASTE DRUECKEN - ESC = ABBRUCH", "PRESS NEW KEY - ESC = CANCEL"), 0xFFFFD060);
    else text(x0, y - 3 * lh - 7 * s, TR("GRUEN = UMBELEGT, BELEGTE TASTE WIRD GETAUSCHT", "GREEN = REMAPPED, USED KEY GETS SWAPPED"), 0xFF909090);
    if (button(x0, y - 2 * lh - 6 * s, w, lh, TR("STEUERUNG REPARIEREN (SPIEL-STANDARD)", "REPAIR CONTROLS (GAME DEFAULT)"), g_capture < 0 && g_kbdev && g_diaf)) {
        if (rd(g_diaf, 0x14)) { ((PFN_v)VT(g_kbdev)[8])(g_kbdev); g_direpair = 1; hk_SetActionMap(g_kbdev, g_diaf, g_amuser, 0); ((PFN_v)VT(g_kbdev)[7])(g_kbdev);
            scpy(g_msg, g_direpair ? TR("REPARATUR FEHLGESCHLAGEN (LOG)", "REPAIR FAILED (LOG)") : TR("STEUERUNG REPARIERT", "CONTROLS REPAIRED")); g_msgt = 240; } }
    if (button(x0, y - lh - 3 * s, w, lh, TR("ALLE ZURUECKSETZEN", "RESET ALL"), g_capture < 0)) {
        int i2; for (i2 = 0; i2 < g_nkm; i2++) if (g_km[i2].map >= 0) { g_km[i2].map = -1; km_save(&g_km[i2]); }
        km_reapply(); scpy(g_msg, TR("ALLE TASTEN ZURUECKGESETZT", "ALL KEYS RESET")); g_msgt = 180; }
    if (button(x0, y, 4 * 6 * s, lh, "<", g_kmpage > 0)) g_kmpage--;
    wsprintfA(l, TR("SEITE %d/%d", "PAGE %d/%d"), g_kmpage + 1, pages); text(x0 + (w - slen(l) * 6 * s) / 2, y + 2 * s, l, 0xFFC0C0C0);
    if (button(x0 + w - 4 * 6 * s, y, 4 * 6 * s, lh, ">", g_kmpage < pages - 1)) g_kmpage++;
}
static void tab_buffs(int x, int y, int w)
{
    char l[96]; int s = g_s, lh = 10 * s, n, bw = 4 * 6 * s, sx = x + w * 11 / 20, sw = w - (sx - x) - 6 * s;
    sect(x, &y, w, TR("BUFF-ANZEIGE (RESTZEITEN IM SPIEL)", "BUFF DISPLAY (REMAINING TIMES)"));
    na_line(x, &y, -1);
    n = toggle(x, y, w, TR("RESTZEITEN IM SPIEL ANZEIGEN", "SHOW REMAINING TIMES IN GAME"), cfg.buff); if (n != cfg.buff) { cfg.buff = n; ini_set("Buffs", "Display", n); }
    y += lh + 3 * s;
    {   /* v0.09: < > = fixed places (also leaves a dragged position) */
        int fr = g_bfx >= 0, np = -1;
        if (button(x, y, bw, lh, "<", 1)) np = fr ? cfg.bufpos : (cfg.bufpos + NBP - 1) % NBP;
        if (fr) scpy(l, TR("POSITION: FREI (MIT MAUS GEZOGEN)", "POSITION: FREE (DRAGGED)")); else wsprintfA(l, "POSITION: %s", buf_posn[cfg.bufpos]);
        text(x + (w - slen(l) * 6 * s) / 2, y + 2 * s, l, 0xFFFFFFFF);
        if (button(x + w - bw, y, bw, lh, ">", 1)) np = fr ? cfg.bufpos : (cfg.bufpos + 1) % NBP;
        if (np >= 0) { cfg.bufpos = np; g_bfx = g_bfy = -1; ini_set("Buffs", "Position", np); ini_set("Buffs", "X", -1); ini_set("Buffs", "Y", -1); }
    }
    y += lh + 4 * s;
    if (button(x, y, w, lh + 2 * s, g_bpv ? TR("VERSCHIEBEN BEENDEN", "STOP MOVING")
                                          : TR("FENSTER VERSCHIEBEN (BEISPIEL ANZEIGEN)", "MOVE WINDOW (SHOW EXAMPLE)"), g_U != 0)) g_bpv = !g_bpv;
    y += lh + 4 * s;
    if (g_bpv) { text(x, y, TR("BUFF-FENSTER IM SPIEL MIT DER MAUS ZIEHEN.", "DRAG THE BUFF WINDOW IN GAME WITH THE MOUSE."), 0xFF60C0FF); y += lh + 2 * s; }
    wsprintfA(l, TR("GROESSE: %d%%", "SIZE: %d%%"), buf_pct[cfg.bufsz]); text(x, y, l, 0xFFFFFFFF);
    cfg.bufsz = slider(4096, sx, y + 3 * s, sw, NBS, cfg.bufsz); y += lh + 6 * s;
    text(x, y, TR("ZEIGT EIGENE BUFFS UND DEBUFFS MIT RESTZEIT UND BALKEN.", "SHOWS OWN BUFFS AND DEBUFFS WITH TIME LEFT AND BAR."), 0xFF707070);
}
/* ---- v0.07: tab MISSION. Mission list from Data\Scripts\English\MainMission.dsc (claude\analyse\missionen.md):
   the script has no real bonus system; "bonus" = optional goals and conditional extra rewards ---- */
static const struct { const char *name, *area, *rw[2], *bn[2]; } mis[] = {
    { "TUTORIAL: REACH LEVEL 4", "MEDITERRANO", { "1000 XP (NUR WENN STUFE < 4 AM ENDE)", "1000 XP (ONLY IF LEVEL < 4 AT THE END)" }, { "KRISTALLE SAMMELN (OHNE BELOHNUNG)", "COLLECT CRYSTALS (NO REWARD)" } },
    { "GOLDEN WOODS ARRIVAL", "GOLDEN WOODS", { 0, 0 }, { 0, 0 } },
    { "GOLDEN WOODS LAIRS", "GOLDEN WOODS", { 0, 0 }, { 0, 0 } },
    { "HOLE: TOKOLOSH ARTIFACT", "HOLE", { "+1 ZAUBERPLATZ, 3000 XP", "+1 SPELL SLOT, 3000 XP" }, { 0, 0 } },
    { "HOLE: ENERGY PILLAR TOWN", "HOLE", { 0, 0 }, { 0, 0 } },
    { "NORTH STAR: UPGRADE ARTIFACT", "NORTH STAR", { 0, 0 }, { 0, 0 } },
    { "NORTH STAR: TOWN LEVEL 3", "NORTH STAR", { 0, 0 }, { "ZWISCHENZIEL: METEORSTEIN ZERSTOEREN", "STEP: DESTROY THE METEOR STONE" } },
    { "QUINGOR IN MEDITERRANO", "MEDITERRANO", { "6000 XP", "6000 XP" }, { "ARTEFAKT VON QUINGOR HOLEN", "TAKE QUINGOR'S ARTIFACT" } },
    { "HOLE: REPAIR TOWN", "HOLE", { 0, 0 }, { "STADT AUF STUFE 3 (OHNE BELOHNUNG)", "TOWN TO LEVEL 3 (NO REWARD)" } },
    { "FERRA: REGIMENT SCOUT", "FERRA", { 0, 0 }, { 0, 0 } },
    { "FERRA: ACADEMY TOWN LEVEL 4", "FERRA", { 0, 0 }, { 0, 0 } },
    { "DESTROY THE EVIL TOWER", "FERRA", { "BEIM START: ZAUBER LONGSTAR (JE NACH DRACHENFARBE)", "AT START: SPELL LONGSTAR (BY DRAGON COLOUR)" }, { 0, 0 } },
    { "TOWER ARTIFACT TO ALTAR", "FERRA", { 0, 0 }, { 0, 0 } },
    { "ROCKWOOD: ROADRUNNER", "ROCKWOOD", { "BEIM START: ZAUBER INSTANTRETURN", "AT START: SPELL INSTANTRETURN" }, { 0, 0 } },
    { "ROCKWOOD: TOWN LEVEL 3", "ROCKWOOD", { 0, 0 }, { 0, 0 } },
    { "ROCKWOOD: NIGHT ATTACK", "ROCKWOOD", { 0, 0 }, { 0, 0 } },
    { "SINISTER WINGS CIRCLE", "ROCKWOOD", { 0, 0 }, { 0, 0 } },
    { "ROADRUNNER TO ALTAR", "ROCKWOOD", { 0, 0 }, { 0, 0 } },
    { "WONDERLAND ARRIVAL", "WONDERLAND", { 0, 0 }, { 0, 0 } },
    { "FIND THE MAD HUNTER", "WONDERLAND", { 0, 0 }, { 0, 0 } },
    { "DESTROY THE DARK BUILDING", "WONDERLAND", { "ZAUBER DETECTMISSION", "SPELL DETECTMISSION" }, { 0, 0 } },
    { "WONDERLAND: FREE TOWN", "WONDERLAND", { 0, 0 }, { 0, 0 } },
    { "WONDERLAND: CLEAR LAIRS", "WONDERLAND", { 0, 0 }, { 0, 0 } },
    { "FIND THE HUNTER", "WONDERLAND", { 0, 0 }, { 0, 0 } },
    { "MAGIC KEY", "WONDERLAND", { "ALLE LAIRS WERDEN VERBRANNT", "ALL LAIRS ARE INCINERATED" }, { 0, 0 } },
    { "DEFEND WONDERLAND TOWN", "WONDERLAND", { 0, 0 }, { 0, 0 } },
    { "EARTHSKULL: CARAVAN ESCORT", "EARTHSKULL", { "1 UEBERLEBT: DETECTMONSTERS, 2: + 10000 XP", "1 SURVIVES: DETECTMONSTERS, 2: + 10000 XP" }, { "BEIDE SIMORUNS AM LEBEN HALTEN", "KEEP BOTH SIMORUNS ALIVE" } },
    { "EARTHSKULL: TOWN LEVEL 5", "EARTHSKULL", { 0, 0 }, { 0, 0 } },
    { "FOREST: CARAVAN INTERCEPT", "FOREST", { 0, 0 }, { "VOR DER STADT ABFANGEN (SONST 4 TUERME)", "STOP IT BEFORE THE TOWN (ELSE 4 TOWERS)" } },
    { "FOREST: DESTROY ENEMY TOWN", "FOREST", { 0, 0 }, { 0, 0 } },
    { "FOREST: TOWN LEVEL 5", "FOREST", { 0, 0 }, { 0, 0 } },
    { "DEMONIC WIZARDS", "FOREST", { 0, 0 }, { "ZEALOTS VERSCHONEN (OHNE BELOHNUNG)", "SPARE THE ZEALOTS (NO REWARD)" } },
    { "GOLDEN WOODS: RAZE TOWN", "GOLDEN WOODS", { 0, 0 }, { 0, 0 } },
    { "CLEAR OUR AREAS", "9 GEBIETE / AREAS", { 0, 0 }, { 0, 0 } },
    { "TERRA: GENERATORS", "TERRA", { 0, 0 }, { 0, 0 } },
    { "TERRA: TOWN LEVEL 6", "TERRA", { 0, 0 }, { 0, 0 } },
    { "ZEALOT ESCORT TO CRIMEA", "TERRA, CRIMEA", { 0, 0 }, { 0, 0 } },
    { "DESTROY KHARARR'S TOWER", "CRIMEA", { 0, 0 }, { 0, 0 } },
    { "RETURN THE HERO TO TERRA", "TERRA", { 0, 0 }, { 0, 0 } },
    { "PURGE TERRA OF MONSTERS", "TERRA", { "BEIM START: 20000 XP", "AT START: 20000 XP" }, { 0, 0 } },
    { "CRIMEA: TOWN + LAIRS", "CRIMEA", { 0, 0 }, { 0, 0 } },
    { "STAR OF HEALTH", "CRIMEA", { "25000 XP (STERN LEBT), 15000 XP (KINDJAL LEBT)", "25000 XP (STAR ALIVE), 15000 XP (KINDJAL ALIVE)" }, { "STERN UND KINDJAL RETTEN", "SAVE THE STAR AND KINDJAL" } },
    { "CRIMEA: TOWN LEVEL 5", "CRIMEA", { 0, 0 }, { 0, 0 } },
    { "TURF: TOWN LEVEL 6", "TURF", { 0, 0 }, { 0, 0 } },
    { "SKARBORR: OPEN FIGHT", "TURF", { 0, 0 }, { 0, 0 } },
    { "FOLLOW SKARBORR", "TURF, GERRA", { 0, 0 }, { 0, 0 } },
    { "KILL SKARBORR", "GERRA", { 0, 0 }, { 0, 0 } },
    { "FINAL THANKS", "-", { 0, 0 }, { 0, 0 } },
};
#define NMIS ((int)(sizeof(mis) / sizeof(mis[0])))
/* beginning of each SetMissionDescription text -> mission number (1-based); 'has' = must also contain */
static const struct { char nr; const char *key, *has; } mis_keys[] = {
    { 1, "Kill as many monsters and destroy as man", 0 }, { 2, "Use your map to travel to Golden Woods", 0 },
    { 3, "Destroy all the lairs in this area and re", 0 }, { 4, "Travel to Hole, kill the evil Tokolosh", 0 },
    { 5, "Find the Energy Pillar in the Hole area", 0 }, { 6, "Travel to North Star and recover the tow", 0 },
    { 7, "Build a town in North Star, upgrade it", 0 }, { 8, "Fly to Mediterrano and try to defeat", 0 },
    { 9, "Repair and, if you can, upgrade the town", 0 }, { 10, "Try to discover what happened to the regi", 0 },
    { 11, "Build a town, upgrade it to level 4", 0 }, { 12, "Destroy the evil tower, grab an artifact", 0 },
    { 13, "Get the artifact from the evil tower you", 0 }, { 13, "There is no Magic Academy in the town yet", 0 },
    { 14, "The King believes that the peaceful", 0 }, { 15, "First of all we need a town so that you", 0 },
    { 16, "Skarborr has prepared an assault", 0 }, { 16, "Survive the night and protect the town", 0 },
    { 17, "SinisterWings have pooled their magic", 0 }, { 18, "Upgrade a town to the fourth level", 0 },
    { 18, "Bring a live Roadrunner to the", 0 }, { 19, "Check out the Wonderland area", 0 },
    { 20, "Find the 'mad hunter'", 0 }, { 21, "Some kind of evil magic has enslaved", 0 },
    { 22, "Get away! Get away!", 0 }, { 23, "Free Wonderland of lairs and monsters", 0 },
    { 24, "Find the hunter - he has", 0 }, { 25, "Get the Magic Key from a place", 0 },
    { 26, "Defend the local town and clean the area", 0 }, { 27, "Protect the caravan marching through Earth", 0 },
    { 28, "Upgrade the town in Earthskull to level 5", 0 }, { 29, "A caravan carrying something evil", 0 },
    { 30, "Destroy the enemy town", 0 }, { 31, "Build and upgrade this town to level 5", 0 },
    { 32, "Kill all three Demonic Wizards", 0 }, { 32, "The Zealots are free now", 0 },
    { 33, "Help our army, led by Pardis", 0 }, { 34, "Clean all the areas that we control", 0 },
    { 35, "The warlord and a couple of his best", 0 }, { 36, "To clone Maloriks the magicians", 0 },
    { 37, "Take one of the Zealots from Terra", 0 }, { 38, "Destroy Khararr's tower", 0 },
    { 39, "Return our hero to Terra", 0 }, { 40, "Purge Terra of monsters", 0 },
    { 43, "Build a level 5 town in Crimea", "to prepare for" }, { 41, "Build a level 5 town in Crimea", 0 },
    { 42, "The hunter Kindjal, is in serious trouble", 0 }, { 44, "Fly to the Turf and build a level 6 town", 0 },
    { 45, "Here he is: Skarborr himself", 0 }, { 46, "Follow Skarborr into the Portal", 0 },
    { 47, "Save the world. Kill Scharborr", 0 }, { 48, "Thanks for saving everything", 0 },
};
static int wsp(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
static int lc(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int mis_pre(const char *t, const char *k)   /* t starts with k; whitespace runs count as one space */
{
    while (*k) {
        if (wsp(*k)) { if (!wsp(*t)) return 0; while (wsp(*t)) t++; while (wsp(*k)) k++; continue; }
        if (lc(*t) != lc(*k)) return 0; t++; k++;
    }
    return 1;
}
static int mis_has(const char *t, const char *k) { int i; for (i = 0; t[i] && i < 2000; i++) if (mis_pre(t + i, k)) return 1; return 0; }
static int mis_find(const char *t)   /* 0 = unknown */
{
    int i; while (wsp(*t)) t++;
    for (i = 0; i < (int)(sizeof(mis_keys) / sizeof(mis_keys[0])); i++)
        if (mis_pre(t, mis_keys[i].key) && (!mis_keys[i].has || mis_has(t, mis_keys[i].has))) return mis_keys[i].nr;
    return 0;
}
static int g_mlist, g_mfirst = -1, g_msel = -1;   /* list of all missions shown, first entry, opened entry (v0.08) */
/* v0.11: full mission texts are read at run time from the game's own script (no game text in the source):
   Data\Scripts\English\MainMission.dsc, every SetMissionDescription("...") string; "\" + line end = continuation.
   Each string is matched with mis_find; the first string of a mission is its text. */
static char g_dsc[160000], g_mtpool[40000]; static const char *g_mtxt[48]; static int g_mtload;   /* 0 = not tried, 1 = ok, -1 = failed */
static void mis_load(void)
{
    char fn[300]; HANDLE f; DWORD n = 0; int i, used = 0, found = 0; const char *tag = "SetMissionDescription(\"";
    g_mtload = -1;
    scpy(fn, g_dir); scat(fn, "Data\\Scripts\\English\\MainMission.dsc");
    f = CreateFileA(fn, 0x80000000 /*GENERIC_READ*/, 1, 0, 3 /*OPEN_EXISTING*/, 0x80, 0);
    if (f == (HANDLE)-1) { logw("Missionstexte: MainMission.dsc nicht gefunden"); return; }
    if (!ReadFile(f, g_dsc, sizeof(g_dsc) - 1, &n, 0)) n = 0;
    CloseHandle(f); g_dsc[n] = 0;
    for (i = 0; i < (int)n; i++) {
        int k = 0, nr; char *o = g_mtpool + used, *p;
        while (tag[k] && g_dsc[i + k] == tag[k]) k++;
        if (tag[k]) continue;
        p = g_dsc + i + k;
        while (*p && *p != '"' && (int)(o - g_mtpool) < (int)sizeof(g_mtpool) - 2) {
            if (*p == '\\') { char *q = p + 1; while (*q == ' ' || *q == '\t' || *q == '\r') q++;
                if (*q == '\n') { p = q + 1; while (*p == ' ' || *p == '\t') p++; if (o > g_mtpool + used && o[-1] != ' ') *o++ = ' '; continue; }
                p++; if (*p) *o++ = *p++; continue; }
            if (wsp(*p)) { if (o > g_mtpool + used && o[-1] != ' ') *o++ = ' '; p++; continue; }
            *o++ = *p++;
        }
        *o++ = 0; i = (int)(p - g_dsc);
        nr = mis_find(g_mtpool + used);
        if (nr > 0 && nr <= 48 && !g_mtxt[nr - 1]) { g_mtxt[nr - 1] = g_mtpool + used; used = (int)(o - g_mtpool); found++; }
    }
    { char b[64]; wsprintfA(b, "Missionstexte: %d von 48 aus MainMission.dsc", found); logw(b); }
    if (found) g_mtload = 1;
}
static const char *mis_text(int i)
{
    if (!g_mtload) mis_load();
    return i >= 0 && i < 48 && g_mtxt[i] ? g_mtxt[i] : TR("(TEXT NICHT GEFUNDEN - DATA\\SCRIPTS\\ENGLISH\\MAINMISSION.DSC)", "(TEXT NOT FOUND - DATA\\SCRIPTS\\ENGLISH\\MAINMISSION.DSC)");
}
static void wrap_text(int x, int *y, int w, const char *p, int maxl, DWORD c)   /* word wrap, max. maxl lines */
{
    char l[112]; int cpl = w / (6 * g_s), nl = 0, i;
    if (cpl > 110) cpl = 110;
    while (*p && nl < maxl) {
        int n = 0, br = -1;
        while (wsp(*p)) p++;
        while (p[n] && n < cpl) { if (p[n] == ' ') br = n; n++; }
        if (p[n] && br > 0) n = br;
        for (i = 0; i < n; i++) l[i] = p[i]; l[n] = 0;
        text(x, *y + 2 * g_s, l, c); *y += 10 * g_s; nl++; p += n;
    }
}
static void mis_line(int x, int *y, int w, const char *lbl, const char *v, DWORD c)
{
    char l[112]; int cpl = w / (6 * g_s); if (cpl > 110) cpl = 110;
    wsprintfA(l, "%s %s", lbl, v); l[cpl] = 0; text(x, *y + 2 * g_s, l, c); *y += 10 * g_s;
}
static void tab_mislist(int x, int y, int w, int h, int cur)
{
    char l[112]; int s = g_s, lh = 10 * s, bw = 4 * 6 * s, y1 = y + h - 2 * lh, i, n = 0, step = 6;
    if (g_mfirst < 0) g_mfirst = cur > 2 ? cur - 2 : 0;
    if (button(x, y, 14 * 6 * s, lh, TR("ZURUECK", "BACK"), 1)) { g_mlist = 0; return; }
    if (button(x + w - 2 * bw - 2 * s, y, bw, lh, "<", g_mfirst > 0)) { g_mfirst -= step; if (g_mfirst < 0) g_mfirst = 0; }
    if (button(x + w - bw, y, bw, lh, ">", g_mfirst + step < NMIS)) g_mfirst += step;
    wsprintfA(l, TR("ALLE MISSIONEN %d-%d / %d", "ALL MISSIONS %d-%d / %d"), g_mfirst + 1, g_mfirst + step < NMIS ? g_mfirst + step : NMIS, NMIS);
    text(x + (w - slen(l) * 6 * s) / 2, y + 2 * s, l, 0xFFFFB060);
    y += lh + 6 * s;
    for (i = g_mfirst; i < NMIS && n < step && y < y1; i++, n++) {
        DWORD c = i + 1 == cur ? 0xFF80FF80 : cur && i + 1 < cur ? 0xFF808080 : 0xFFFFFFFF;
        wsprintfA(l, "%d. %s (%s)%s", i + 1, mis[i].name, mis[i].area, i + 1 == cur ? TR("  < AKTUELL", "  < CURRENT") : "");
        if (hit(x, y, w, lh)) { rect((float)x, (float)y, (float)w, (float)lh, 0x40FFD060); if (g_click) g_msel = i; }   /* v0.08: open the text */
        text(x, y + 2 * s, l, c); y += lh;
        if (mis[i].rw[0]) mis_line(x + 12 * s, &y, w - 12 * s, TR("BELOHNUNG:", "REWARD:"), mis[i].rw[g_en], 0xFFFFE0A0);
        if (mis[i].bn[0]) mis_line(x + 12 * s, &y, w - 12 * s, TR("ZUSATZ:", "EXTRA:"), mis[i].bn[g_en], 0xFF60C0FF);
        y += 3 * s;
    }
    text(x, y1 + lh, TR("MISSION ANKLICKEN = TEXT. GRAU = ERLEDIGT, GRUEN = AKTUELL.",
                        "CLICK A MISSION = TEXT. GREY = DONE, GREEN = CURRENT."), 0xFF909090);
}
static void tab_mistext(int x, int y, int w, int cur)   /* v0.08: one mission with its full text */
{
    char l[112]; int s = g_s, lh = 10 * s, bw = 4 * 6 * s, i = g_msel;
    if (button(x, y, 14 * 6 * s, lh, TR("ZURUECK", "BACK"), 1)) { g_msel = -1; return; }
    if (button(x + w - 2 * bw - 2 * s, y, bw, lh, "<", i > 0)) g_msel = --i;
    if (button(x + w - bw, y, bw, lh, ">", i + 1 < NMIS)) g_msel = ++i;
    y += lh + 6 * s;
    wsprintfA(l, "%d. %s%s", i + 1, mis[i].name, i + 1 == cur ? TR("  (AKTUELL)", "  (CURRENT)") : "");
    sect(x, &y, w, l);
    wsprintfA(l, TR("GEBIET: %s", "AREA: %s"), mis[i].area); text(x, y + 2 * s, l, 0xFFFFFFFF); y += lh + 4 * s;
    wrap_text(x, &y, w, mis_text(i), 12, 0xFFFFE0A0);
    y += 6 * s;
    sect(x, &y, w, TR("ZUSATZZIELE UND BELOHNUNGEN", "EXTRA GOALS AND REWARDS"));
    if (mis[i].rw[0]) mis_line(x, &y, w, TR("BELOHNUNG:", "REWARD:"), mis[i].rw[g_en], 0xFFFFE0A0);
    if (mis[i].bn[0]) mis_line(x, &y, w, TR("ZUSATZ:", "EXTRA:"), mis[i].bn[g_en], 0xFF60C0FF);
    if (!mis[i].rw[0] && !mis[i].bn[0]) { text(x, y + 2 * s, TR("KEINE.", "NONE."), 0xFF909090); y += lh; }
    y += 6 * s;
    text(x, y, TR("TEXT AUS DEM MISSIONSSKRIPT (ENGLISCH); IM SPIEL KANN ES ZWISCHENSTAENDE GEBEN.",
                  "TEXT FROM THE MISSION SCRIPT; THE GAME MAY SHOW INTERMEDIATE STEPS."), 0xFF909090);
}
static void tab_world(int x, int y, int w, int h, int ingame)
{
    /* SetMissionDescription -> string [App+0x5C]+0x39A0; SetTargetArea -> [App+0x1C]+0x6C count, +0x78 array (read only) */
    char l[96]; int s = g_s, lh = 10 * s, cpl = w / (6 * s), nl = 0, i, nta, cur = 0;
    BYTE *ui, *wd, **ta; const char *mt = 0, *ar = ingame ? cur_area() : 0;
    if (ingame && g_app && (ui = (BYTE *)P32(g_app, 0x5C)) && rd(ui + 0x39A0, 4) && (mt = (const char *)P32(ui, 0x39A0)) && !rd(mt, 1)) mt = 0;
    if (mt && *mt) cur = mis_find(mt);
    if (g_mlist && g_msel >= 0 && g_msel < NMIS) { tab_mistext(x, y, w, cur); return; }
    if (g_mlist) { tab_mislist(x, y, w, h, cur); return; }
    if (cur) { wsprintfA(l, TR("AKTUELLER AUFTRAG: %d. %s", "CURRENT MISSION: %d. %s"), cur, mis[cur - 1].name); sect(x, &y, w, l); }
    else sect(x, &y, w, TR("AKTUELLER AUFTRAG", "CURRENT MISSION"));
    if (mt && *mt) {
        const char *p = mt; if (cpl > 78) cpl = 78;
        while (*p && nl < 6) {
            int n2 = 0, br = -1;
            while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++;
            while (p[n2] && p[n2] != '\n' && p[n2] != '\r' && n2 < cpl) { if (p[n2] == ' ') br = n2; n2++; }
            if (p[n2] && p[n2] != '\n' && p[n2] != '\r' && br > 0) n2 = br;
            for (i = 0; i < n2; i++) l[i] = p[i] == '\t' ? ' ' : p[i]; l[n2] = 0;
            if (nl == 5 && p[n2]) { if (n2 > 3) { l[n2 - 3] = '.'; l[n2 - 2] = '.'; l[n2 - 1] = '.'; } }
            text(x, y + 2 * s, l, 0xFFFFE0A0); y += lh; nl++; p += n2;
        }
    } else { text(x, y + 2 * s, ingame ? TR("KEIN AUFTRAG", "NO MISSION") : TR("KEIN SPIELER AKTIV", "NO PLAYER ACTIVE"), 0xFF909090); y += lh; }
    y += 3 * s;
    if (ingame && g_app && (wd = (BYTE *)P32(g_app, 0x1C)) && rd(wd + 0x6C, 0x10) && (nta = (int)P32(wd, 0x6C)) > 0 && nta < 16
        && (ta = (BYTE **)P32(wd, 0x78)) && rd(ta, nta * 4)) {
        int here = 0, lp; char b[96];
        lp = wsprintfA(b, "%s", TR("ZIELGEBIET:", "TARGET AREA:"));
        for (i = 0; i < nta; i++) { const char *an; if (!ta[i] || !rd(ta[i], 4) || !(an = (const char *)P32(ta[i], 0)) || !rd(an, 1)) continue;
            if (ar && !lstrcmpiA(an, ar)) here = 1;
            if (lp < 60) lp += wsprintfA(b + lp, " %.20s", an); }
        if (here && lp < 66) wsprintfA(b + lp, "%s", TR(" (HIER)", " (HERE)"));
        text(x, y + 2 * s, b, here ? 0xFF80FF80 : 0xFFFFFFFF); y += lh;
    } else if (ingame) { text(x, y + 2 * s, TR("ZIELGEBIET: -", "TARGET AREA: -"), 0xFF909090); y += lh; }
    if (ar) { char t[40]; wsprintfA(t, "%.30s", ar); wsprintfA(l, TR("JETZT IN: %s", "NOW IN: %s"), t); text(x, y + 2 * s, l, 0xFF909090); y += lh; }
    y += 6 * s;
    sect(x, &y, w, TR("ZUSATZZIELE UND BELOHNUNGEN", "EXTRA GOALS AND REWARDS"));
    if (cur) {
        int any = 0;
        if (mis[cur - 1].rw[0]) { mis_line(x, &y, w, TR("BELOHNUNG:", "REWARD:"), mis[cur - 1].rw[g_en], 0xFFFFE0A0); any = 1; }
        if (mis[cur - 1].bn[0]) { mis_line(x, &y, w, TR("ZUSATZ:", "EXTRA:"), mis[cur - 1].bn[g_en], 0xFF60C0FF); any = 1; }
        if (!any) { text(x, y + 2 * s, TR("KEINE ZUSATZZIELE ODER BELOHNUNGEN IN DIESER MISSION.", "NO EXTRA GOALS OR REWARDS IN THIS MISSION."), 0xFF909090); y += lh; }
    } else { text(x, y + 2 * s, mt && *mt ? TR("MISSION NICHT ERKANNT.", "MISSION NOT RECOGNISED.") : "-", 0xFF909090); y += lh; }
    y += 6 * s;
    if (button(x, y, 24 * 6 * s, lh + 2 * s, TR("ALLE MISSIONEN ANZEIGEN", "SHOW ALL MISSIONS"), 1)) { g_mlist = 1; g_mfirst = -1; g_msel = -1; }
}
/* ---- profiles (all ScaleUp switches and sliders) in [Profile1..4] ---- */
#define NPROF 4
static const struct { int *v; const char *sec, *key; int nmax; } prof_f[] = {   /* nmax 0 = switch 0/1 */
    { &cfg.nohlim, "Dragon", "NoHeightLimit", 0 },
    { &cfg.aimmode, "AutoTarget", "Mode", NAMODE }, { &cfg.aimrng, "AutoTarget", "Range", NAR }, { &cfg.aimnear, "AutoTarget", "NearRadius", NANR },
    { &cfg.aimang, "AutoTarget", "Angle", NAA }, { &cfg.aimmin, "AutoTarget", "MinDistance", NAM },
    { &cfg.dpd, "Difficulty", "DamageToPlayer", NDIF }, { &cfg.dhp, "Difficulty", "EnemyHP", NDIF }, { &cfg.das, "Difficulty", "EnemyAttackSpeed", NDIF },
    { &cfg.dms, "Difficulty", "EnemyMoveSpeed", NDIF }, { &cfg.drg, "Difficulty", "EnemyRegen", NDIF }, { &cfg.dxp, "Difficulty", "XPReward", NDIF },
    { &cfg.lairnb, "Difficulty", "LairsIgnoreTown", 0 }, { &cfg.lairsp, "Difficulty", "LairSpeed", NLT },
    { &cfg.buff, "Buffs", "Display", 0 }, { &cfg.bufpos, "Buffs", "Position", NBP }, { &cfg.bufsz, "Buffs", "Size", NBS },
    /* v0.13 */
    { &cfg.asint, "Autosave", "AutosaveInterval", NASI }, { &cfg.asslots, "Autosave", "AutosaveSlots", NASL },
    { &cfg.cmp, "Compass", "Compass", 0 }, { &cfg.cmptown, "Compass", "CompassTown", 0 }, { &cfg.cmplair, "Compass", "CompassLairs", 0 },
    { &cfg.cmpitem, "Compass", "CompassItems", 0 }, { &cfg.cmpmis, "Compass", "CompassMission", 0 },
    { &cfg.cmppos, "Compass", "CompassPosition", 2 }, { &cfg.cmpsz, "Compass", "CompassSize", NBS },
    { &cfg.elch, "Elite", "EliteChance", NELC }, { &cfg.elst, "Elite", "EliteStrength", NELS }, { &cfg.elmark, "Elite", "EliteMarker", 0 }, { &cfg.tname, "Bestiary", "EnemyNames", 0 },
};
#define NPF ((int)(sizeof(prof_f) / sizeof(prof_f[0])))
static void prof_name(int k, char *out)
{
    static const char *const defl[2][NPROF] = { { "PROFIL 1", "PROFIL 2", "PROFIL 3", "PROFIL 4" }, { "PROFILE 1", "PROFILE 2", "PROFILE 3", "PROFILE 4" } };
    char sec[16]; wsprintfA(sec, "Profile%d", k + 1);
    GetPrivateProfileStringA(sec, "Name", defl[g_en][k], out, 20, g_ini);
}
static void prof_save(int k)
{
    char sec[16]; int i; wsprintfA(sec, "Profile%d", k + 1);
    for (i = 0; i < NPF; i++) ini_set(sec, prof_f[i].key, *prof_f[i].v);
    ini_set(sec, "Saved", 1);
}
static int prof_load(int k)
{
    char sec[16]; int i; wsprintfA(sec, "Profile%d", k + 1);
    if (!ini_int(sec, "Saved", 0)) return 0;
    for (i = 0; i < NPF; i++) {
        int v = ini_int(sec, prof_f[i].key, *prof_f[i].v);
        if (prof_f[i].nmax ? (v < 0 || v >= prof_f[i].nmax) : (v != 0 && v != 1)) continue;
        *prof_f[i].v = v; ini_set(prof_f[i].sec, prof_f[i].key, v);
    }
    return 1;
}
static int g_profc[NPROF] = { -1, -1, -1, -1 }, g_profl; static char g_profn[NPROF][24];
static void stat_time(char *o, DWORD ms) { DWORD sec = ms / 1000; wsprintfA(o, "%u:%02u:%02u", sec / 3600, sec / 60 % 60, sec % 60); }
static void tab_extra(int x, int y, int w)
{
    char l[40], nm[24], a[24], b[24]; int s = g_s, lh = 10 * s, k, bw1 = 9 * 6 * s + 4 * s, bw2 = 5 * 6 * s + 4 * s, cx = x + w * 9 / 20, cg = x + w * 3 / 4;
    sect(x, &y, w, TR("PROFILE (ALLE SCALEUP-EINSTELLUNGEN)", "PROFILES (ALL SCALEUP SETTINGS)"));
    for (k = 0; k < NPROF; k++) {
        int has, bx2 = x + w - bw2, bx1 = bx2 - 2 * s - bw1;
        if (g_profc[k] < 0 || g_profl != g_en) { char sec[16]; wsprintfA(sec, "Profile%d", k + 1); g_profc[k] = ini_int(sec, "Saved", 0); prof_name(k, g_profn[k]); }
        has = g_profc[k];
        scpy(nm, g_profn[k]); wsprintfA(l, "%d: %s", k + 1, nm);
        text(x, y + 2 * s, l, has ? 0xFFFFFFFF : 0xFF909090);
        if (!has) text(bx1 - 6 * 6 * s, y + 2 * s, TR("LEER", "EMPTY"), 0xFF707070);
        if (button(bx1, y, bw1, lh, TR("SPEICHERN", "SAVE"), 1)) { prof_save(k); g_profc[k] = 1; wsprintfA(g_msg, TR("PROFIL %s GESPEICHERT", "PROFILE %s SAVED"), nm); g_msgt = 180; }
        if (button(bx2, y, bw2, lh, TR("LADEN", "LOAD"), has)) { if (prof_load(k)) { wsprintfA(g_msg, TR("PROFIL %s GELADEN", "PROFILE %s LOADED"), nm); g_msgt = 180; } }
        y += lh + 3 * s;
    }
    text(x, y + 2 * s, TR("NAMEN AENDERN: SCALEUP.INI [PROFILE1..4] NAME=", "RENAME: SCALEUP.INI [PROFILE1..4] NAME="), 0xFF707070);
    g_profl = g_en; y += lh + 8 * s;
    sect(x, &y, w, TR("STATISTIK", "STATISTICS"));
    if (na_line(x, &y, HK_KILL)) y += 0;
    text(cx, y, TR("SITZUNG", "SESSION"), 0xFF909090); text(cg, y, TR("GESAMT", "TOTAL"), 0xFF909090); y += lh + 2 * s;
    text(x, y, TR("KILLS (DRACHE)", "KILLS (DRAGON)"), 0xFFC0C0C0); fmt_num(a, g_st_kills); fmt_num(b, g_stt_kills + g_st_kills); text(cx, y, a, 0xFFFFFFFF); text(cg, y, b, 0xFFFFFFFF); y += lh + 2 * s;
    text(x, y, TR("SEELEN ABGELIEFERT", "SOULS DELIVERED"), 0xFFC0C0C0); fmt_num(a, g_st_souls); fmt_num(b, g_stt_souls + g_st_souls); text(cx, y, a, 0xFFFFFFFF); text(cg, y, b, 0xFFFFFFFF); y += lh + 2 * s;
    text(x, y, TR("SEELEN-ENERGIE", "SOUL ENERGY"), 0xFFC0C0C0); fmt_num(a, (int)g_st_en); fmt_num(b, (int)(g_stt_en + g_st_en)); text(cx, y, a, 0xFFFFFFFF); text(cg, y, b, 0xFFFFFFFF); y += lh + 2 * s;
    text(x, y, TR("SPIELZEIT", "PLAY TIME"), 0xFFC0C0C0); stat_time(a, g_st_ms); stat_time(b, g_stt_ms + g_st_ms); text(cx, y, a, 0xFFFFFFFF); text(cg, y, b, 0xFFFFFFFF); y += lh + 5 * s;
    if (button(x, y, w, lh, TR("STATISTIK ZURUECKSETZEN", "RESET STATISTICS"), 1)) {
        g_stt_kills = g_st_kills = g_stt_souls = g_st_souls = 0; g_stt_en = g_st_en = 0; g_stt_ms = g_st_ms = 0; stats_save();
        scpy(g_msg, TR("STATISTIK ZURUECKGESETZT", "STATISTICS RESET")); g_msgt = 180; }
    y += lh + 4 * s;
    text(x, y, TR("KILLS: TOD DURCH DRACHEN-SCHADEN. EIGENE ZAEHLUNG (SCALEUP.INI).", "KILLS: DEATH BY DRAGON DAMAGE. OWN COUNT (SCALEUP.INI)."), 0xFF707070);
    y += lh + 8 * s;
    {   /* v0.13: autosave */
        char t[96]; int sx = x + w * 11 / 20, sw = w - (sx - x) - 6 * s, left;
        sect(x, &y, w, TR("AUTOMATISCH SPEICHERN", "AUTOSAVE"));
        if (!cfg.asint) scpy(t, TR("ALLE: AUS", "EVERY: OFF")); else wsprintfA(t, TR("ALLE: %d MINUTEN SPIELZEIT", "EVERY: %d MINUTES OF PLAY"), as_min[cfg.asint]);
        text(x, y, t, cfg.asint ? 0xFFFFFFFF : 0xFFA0A0A0); cfg.asint = slider(65536, sx, y + 3 * s, sw, NASI, cfg.asint); y += lh + 4 * s;
        wsprintfA(t, TR("SPIELSTAENDE IM WECHSEL: %d", "SAVES IN ROTATION: %d"), cfg.asslots + 1); text(x, y, t, cfg.asint ? 0xFFFFFFFF : 0xFFA0A0A0);
        cfg.asslots = slider(131072, sx, y + 3 * s, sw, NASL, cfg.asslots); y += lh + 4 * s;
        if (button(x, y, 20 * 6 * s, lh + s, TR("JETZT SPEICHERN", "SAVE NOW"), g_U != 0 && !net_state() && !g_as_now)) { g_as_now = 1; scpy(g_msg, TR("SPEICHERT, SOBALD DAS MENUE ZU IST", "SAVES AS SOON AS THE MENU IS CLOSED")); g_msgt = 240; }
        if (cfg.asint && g_U) { left = as_min[cfg.asint] * 60 - (int)(g_as_ms / 1000); if (left < 0) left = 0; wsprintfA(t, TR("NAECHSTER IN %d:%02d", "NEXT IN %d:%02d"), left / 60, left % 60); text(x + 22 * 6 * s, y + 2 * s, t, 0xFFC0C0C0); }
        y += lh + 5 * s;
        wrap_text(x, &y, w, TR("DATEIEN: SAVES/SCALEUP AUTO 1-5.SAV. WARTET BEI KAMPF, DIALOG UND UNTER 25 % LEBEN. NICHT IM TUTORIAL UND IM NETZSPIEL.",
                               "FILES: SAVES/SCALEUP AUTO 1-5.SAV. WAITS DURING FIGHTS, DIALOGS AND BELOW 25 % HEALTH. NOT IN THE TUTORIAL AND IN NETWORK GAMES."), 3, 0xFF909090);
    }
}
/* ---- v0.04: bounty tab + HUD ---- */
static void ch_label(int i, char *o)
{
    int n = ch_need(i);
    if (bty.ct[i] == CH_COMBO) wsprintfA(o, TR("COMBO: %d/%d KILLS IN %d S", "COMBO: %d/%d KILLS IN %d S"), ch_combo_now(i), n, ch_combo[bty.cl[i]].t);
    else if (bty.ct[i] == CH_CLEAN) wsprintfA(o, TR("OHNE TREFFER: %d/%d KILLS", "NO HIT: %d/%d KILLS"), bty.cp[i], n);
    else wsprintfA(o, TR("STERN-GEGNER: %d/%d", "STAR ENEMIES: %d/%d"), bty.cp[i], n);
}
static void bty_bar(int x, int y, int w, int v, int n, DWORD c)
{
    rect((float)x, (float)y, (float)w, (float)(2 * g_s), 0x50FFFFFF);
    rect((float)x, (float)y, (float)(n > 0 ? w * (v < n ? v : n) / n : 0), (float)(2 * g_s), c);
}
static void tab_bounty(int x, int y, int w)
{
    static const char *const sn[2][4] = { { "AUS", "GERING", "NORMAL", "HOCH" }, { "OFF", "LOW", "NORMAL", "HIGH" } };
    char l[96], r[48], r2[24]; int s = g_s, lh = 10 * s, bw = (w - 6 * s) / 4, nw = 5 * 6 * s + 4 * s, k, n, on = bty.str > 0;
    DWORD cv = on ? 0xFFFFFFFF : 0xFF808080;
    sect(x, &y, w, TR("BELOHNUNGSSTAERKE", "REWARD STRENGTH"));
    for (k = 0; k < 4; k++) if (button(x + k * (bw + 2 * s), y, bw, lh + 2 * s, sn[g_en][k], bty.str != k)) { bty.str = k; ini_set("Bounty", "Strength", k); }
    y += lh + 8 * s;
    n = toggle(x, y, w, TR("FORTSCHRITT IM SPIEL ANZEIGEN", "SHOW PROGRESS IN GAME"), bty.hud); if (n != bty.hud) { bty.hud = n; ini_set("Bounty", "HUD", n); }
    y += lh + 3 * s;
    {   /* v0.05: position + size of the in-game display */
        int pw = 4 * 6 * s, sx = x + w * 11 / 20, sw = w - (sx - x) - 6 * s;
        int fr = bty.fx >= 0, np = -1;
        if (button(x, y, pw, lh, "<", 1)) np = fr ? bty.pos : (bty.pos + NBP - 1) % NBP;
        if (fr) wsprintfA(l, TR("POSITION: FREI (MIT MAUS GEZOGEN)", "POSITION: FREE (DRAGGED)")); else wsprintfA(l, "POSITION: %s", buf_posn[bty.pos]);
        text(x + (w - slen(l) * 6 * s) / 2, y + 2 * s, l, 0xFFFFFFFF);
        if (button(x + w - pw, y, pw, lh, ">", 1)) np = fr ? bty.pos : (bty.pos + 1) % NBP;
        if (np >= 0) { bty.pos = np; bty.fx = bty.fy = -1; ini_set("Bounty", "Position", np); ini_set("Bounty", "X", -1); ini_set("Bounty", "Y", -1); }
        y += lh + 2 * s;
        text(x, y, TR("ODER IM SPIEL MIT DER MAUS ZIEHEN, SOLANGE DIESES MENUE OFFEN IST.", "OR DRAG IT IN GAME WITH THE MOUSE WHILE THIS MENU IS OPEN."), 0xFF909090);
        y += lh + 2 * s;
        wsprintfA(l, TR("GROESSE: %d%%", "SIZE: %d%%"), bty_pct[bty.sz]); text(x, y, l, 0xFFFFFFFF);
        bty.sz = slider(8192, sx, y + 3 * s, sw, NBTS, bty.sz); y += lh + 4 * s;
    }
    if (!g_hk[HK_KILL]) { text(x, y, TR("(KILL-ZAEHLER BELEGT - WIRKUNGSLOS)", "(KILL COUNTER TAKEN - NO EFFECT)"), 0xFFFF7050); y += lh; }
    y += 3 * s;
    wsprintfA(l, TR("BOUNTY - STUFE %d", "BOUNTY - STAGE %d"), bty.stage); sect(x, &y, w, l);
    wsprintfA(l, TR("KILLS: %d / %d", "KILLS: %d / %d"), bty.kills, bty_need()); text(x, y, l, cv);
    if (on) { rw_text(r, RW_SP, bty.str + 1); rw_text(r2, RW_XP, 500 * bty.str * plv()); scat(r, "  "); scat(r, r2); text(x + w - slen(r) * 6 * s, y, r, 0xFFFFE0A0); }
    y += lh; bty_bar(x, y, w, bty.kills, bty_need(), 0xFF60C0FF); y += 8 * s;
    sect(x, &y, w, "CHALLENGES");
    for (k = 0; k < NCH; k++) {
        ch_label(k, l); text(x, y + 2 * s, l, cv);
        if (on) { rw_text(r, bty.cr[k], rw_amount(bty.cr[k], bty.cl[k])); text(x + w - nw - 4 * s - slen(r) * 6 * s, y + 2 * s, r, 0xFFFFE0A0); }
        if (button(x + w - nw, y, nw, lh, TR("NEU", "NEW"), 1)) { ch_new(k); bty_save(); }
        y += lh + s; bty_bar(x, y, w - nw - 4 * s, bty.ct[k] == CH_COMBO ? ch_combo_now(k) : bty.cp[k], ch_need(k), 0xFFE0A040); y += 6 * s;
    }
    y += 2 * s;
    wsprintfA(l, TR("ERFUELLT GESAMT: %d", "COMPLETED TOTAL: %d"), bty.done); text(x, y + 2 * s, l, 0xFFC0C0C0);
    if (button(x + w - 16 * 6 * s, y, 16 * 6 * s, lh, TR("ZURUECKSETZEN", "RESET"), 1)) {
        bty.stage = 1; bty.kills = 0; bty.done = 0; for (k = 0; k < NCH; k++) bty.ct[k] = -1; for (k = 0; k < NCH; k++) ch_new(k); bty_save();
        scpy(g_msg, TR("BOUNTY ZURUECKGESETZT", "BOUNTY RESET")); g_msgt = 180; }
    y += lh + 6 * s;
    text(x, y, TR("OHNE TREFFER: JEDER SCHADEN SETZT ZURUECK. STERN-GEGNER = GEGNER AB 1 STERN.", "NO HIT: ANY DAMAGE RESETS. STAR ENEMIES = ENEMIES WITH 1+ STAR."), 0xFF909090); y += lh;
    text(x, y, TR("XP STEIGT MIT DER STUFE DES DRACHEN; KRISTALLFARBE ZUFAELLIG.", "XP GROWS WITH THE DRAGON'S LEVEL; CRYSTAL COLOUR RANDOM."), 0xFF909090);
}
static int bty_hud_on(void) { return bty.str && bty.hud; }
static void bty_hud(void)
{
    char ln[5][64]; int n = 0, i, mw = 0, s = g_s, pad = 3 * s, rh = 10 * s, w, h, x, y, msg = g_bmsgt && GetTickCount() < g_bmsgt;
    wsprintfA(ln[n++], "BOUNTY: %d/%d", bty.kills, bty_need());
    for (i = 0; i < NCH; i++) ch_label(i, ln[n++]);
    if (msg) scpy(ln[n++], g_bmsg);
    for (i = 0; i < n; i++) if (slen(ln[i]) > mw) mw = slen(ln[i]);
    w = mw * 6 * s + 2 * pad; h = n * rh + 2 * pad - 3 * s;
    if (bty.fx >= 0) { x = bty.fx * g_uw / 1000; y = bty.fy * g_uh / 1000; }
    else { x = bty.pos % 2 == 0 ? g_uw - w - 8 * s : 8 * s;
           y = bty.pos < 2 ? g_uh / 8 : bty.pos < 4 ? (g_uh - h) / 2 : g_uh - h - g_uh / 8; }
    {   /* v0.06: drag with the EmberSight overlay mouse (menu open, cursor not over a panel) */
        int mx = -100000, my = 0, over;
        if (g_om && g_orw > 0 && g_orh > 0) { mx = (int)(g_omx * g_gw / g_orw / g_k); my = (int)(g_omy * g_gh / g_orh / g_k); }
        over = mx >= x && mx < x + w && my >= y && my < y + h;
        if (g_om && g_obtn) {
            if (!g_bdrag && !g_bprev && over && !g_oover) { g_bdrag = 1; g_bdx = mx - x; g_bdy = my - y; }
            if (g_bdrag) { x = mx - g_bdx; y = my - g_bdy; }
        } else if (g_bdrag) {
            g_bdrag = 0; ini_set("Bounty", "X", bty.fx); ini_set("Bounty", "Y", bty.fy);
        }
        g_bprev = g_om && g_obtn;
        if (x > g_uw - w) x = g_uw - w; if (y > g_uh - h) y = g_uh - h; if (x < 0) x = 0; if (y < 0) y = 0;
        if (g_bdrag) { bty.fx = x * 1000 / g_uw; bty.fy = y * 1000 / g_uh; }
        if (g_om && (over || g_bdrag)) rect((float)(x - s), (float)(y - s), (float)(w + 2 * s), (float)(h + 2 * s), g_bdrag ? 0x80FFD060 : 0x50FFD060);   /* drag hint */
    }
    rect((float)x, (float)y, (float)w, (float)h, 0x90000000);
    for (i = 0; i < n; i++) text(x + pad, y + pad + i * rh, ln[i], msg && i == n - 1 ? 0xFF80FF80 : i == 0 ? 0xFF60C0FF : 0xFFFFE0A0);
}
/* ---- v0.13: compass bar ---- */
static const DWORD ct_col[NCT] = { 0xFF60E070, 0xFF80A080, 0xFFFF5040, 0xFF60D0FF, 0xFFFFE060, 0xFFE080FF, 0xFFFFB020 };
static const BYTE ct_ico[NCT][7] = { { 8, 28, 62, 127, 62, 54, 54 }, { 127, 65, 65, 65, 65, 65, 127 }, { 28, 62, 127, 73, 127, 62, 42 }, { 8, 28, 62, 127, 62, 28, 8 },
                                     { 126, 66, 90, 66, 90, 66, 126 }, { 8, 8, 127, 62, 28, 54, 99 }, { 28, 28, 28, 28, 8, 0, 28 } };
static const char *const ct_name[2][NCT] = { { "STADT", "BAUPLATZ", "LAIR", "KRISTALL", "ZAUBERROLLE", "ARTEFAKT", "AUFTRAG" }, { "TOWN", "BUILDING SITE", "LAIR", "CRYSTAL", "SPELL SCROLL", "ARTIFACT", "MISSION" } };
static void icon(int x, int y, const BYTE *g, DWORD c)   /* 7x7 */
{
    int r, s = g_s;
    for (r = 0; r < 7; r++) { int b = 6;
        while (b >= 0) if (g[r] & (1 << b)) { int st = b; while (b >= 0 && (g[r] & (1 << b))) b--; rect((float)(x + (6 - st) * s), (float)(y + r * s), (float)((st - b) * s), (float)s, c); } else b--; }
}
static void cmp_hud(void)
{
    static const char *const dn[2][8] = { { "N", "NO", "O", "SO", "S", "SW", "W", "NW" }, { "N", "NE", "E", "SE", "S", "SW", "W", "NW" } };
    static int drag, ddx, ddy; const float fov = 1.5707963f;   /* 90 degrees to each side */
    int s = g_s, w = 250 * s, h = 14 * s, x, y, cx, hw = w / 2 - 6 * s, i, j, n = g_nct, mx = -100000, my = 0, over, gm, best = -1, side = 0, ord[CMAX]; float d[CMAX], r[CMAX], ca, bq = 0.16f, mq = 1e30f;
    BYTE *cam = (BYTE *)P32(g_app, 0x34);
    if (!cam || !rd(cam, 0xA4)) return;
    if (g_cfx >= 0) { x = g_cfx * g_uw / 1000; y = g_cfy * g_uh / 1000; } else { x = (g_uw - w) / 2; y = cfg.cmppos ? g_uh - g_uh / 6 : g_uh / 14; }
    if (g_om && g_orw > 0 && g_orh > 0) { mx = (int)(g_omx * g_gw / g_orw / g_k); my = (int)(g_omy * g_gh / g_orh / g_k); }
    gm = (int)(8 * s / g_k);   /* v0.15: grab area 8 units larger on the screen at every size */
    over = mx >= x - gm && mx < x + w + gm && my >= y - gm && my < y + h + gm;
    if (g_om && g_obtn) { if (!drag && g_opress && over && !g_oover) { drag = 1; ddx = mx - x; ddy = my - y; } if (drag) { x = mx - ddx; y = my - ddy; } }   /* menu open: drag with the mouse */
    else if (drag) { drag = 0; ini_set("Compass", "X", g_cfx); ini_set("Compass", "Y", g_cfy); }
    if (x > g_uw - w) x = g_uw - w; if (y > g_uh - h) y = g_uh - h; if (x < 0) x = 0; if (y < 0) y = 0;
    if (drag) { g_cfx = x * 1000 / g_uw; g_cfy = y * 1000 / g_uh; }
    if (drag || (g_om && over) || (cfg.visible && cfg.tab == 8)) rect((float)(x - gm / 2), (float)(y - gm / 2), (float)(w + gm / 2 * 2), (float)(h + gm / 2 * 2), drag ? 0x80FFD060 : g_om && over ? 0x60FFD060 : 0x30FFD060);
    cx = x + w / 2; ca = fatan2(-PF(cam, 0x58), PF(cam, 0x54));   /* north = +x, east = -y */
    rect((float)x, (float)y, (float)w, (float)h, 0x80000000);
    for (i = 0; i < 24; i++) {
        float a = awrap((float)i * 0.26179939f - ca); int px = cx + (int)(a / fov * hw);
        if (a > fov || a < -fov) continue;
        if (i % 3) rect((float)px, (float)(y + h - 4 * s), (float)s, (float)(3 * s), 0x80FFFFFF);
        else text(px - slen(dn[g_en][i / 3]) * 3 * s, y + 4 * s, dn[g_en][i / 3], i % 6 ? 0x90FFFFFF : 0xE0FFFFFF);
    }
    for (i = 0; i < n; i++) {   /* far ones first */
        float dx = g_ct[i].x - PF(g_E, 0x144), dy = g_ct[i].y - PF(g_E, 0x148);
        d[i] = fsqrt(dx * dx + dy * dy); r[i] = awrap(fatan2(-dy, dx) - ca);
        for (j = i; j > 0 && d[ord[j - 1]] < d[i]; j--) ord[j] = ord[j - 1];
        ord[j] = i;
    }
    for (j = 0; j < n; j++) {
        int t; float q; i = ord[j]; t = g_ct[i].t; q = r[i] < 0 ? -r[i] : r[i];
        if (d[i] < 12) continue;                /* already there */
        if (t == CT_MIS && d[i] < mq) { mq = d[i]; side = q > fov ? (r[i] < 0 ? -1 : 1) : 0; }
        if (q > fov) continue;
        if (q < bq) { bq = q; best = i; }
        icon(cx + (int)(r[i] / fov * hw) - 3 * s, y + 3 * s, ct_ico[t], (ct_col[t] & 0xFFFFFF) | (d[i] < 400 ? 0xFF000000 : d[i] < 1000 ? 0xC0000000 : 0x90000000));
    }
    if (side) text(side < 0 ? x + s : x + w - 6 * s, y + 4 * s, side < 0 ? "<" : ">", ct_col[CT_MIS]);   /* nearest mission target is behind you */
    rect((float)cx, (float)y, (float)s, (float)(2 * s), 0xFFFFD060); rect((float)cx, (float)(y + h - 2 * s), (float)s, (float)(2 * s), 0xFFFFD060);
    if (best >= 0) {
        char l[40]; int lw; wsprintfA(l, "%s %d M", ct_name[g_en][g_ct[best].t], (int)d[best]); lw = slen(l) * 6 * s;
        rect((float)(cx - lw / 2 - 2 * s), (float)(y + h + s), (float)(lw + 4 * s), (float)(10 * s), 0x80000000); text(cx - lw / 2, y + h + 3 * s, l, ct_col[g_ct[best].t]);
    }
}
static void el_hud(void)   /* v0.13: name and HP bar above elite enemies in sight */
{
    BYTE *rn = (BYTE *)P32(g_app, 8); int i, s = g_s;
    if (!rn || !rd(rn, 0x530)) return;
    for (i = 0; i < g_nel; i++) {
        BYTE *e = g_el[i].e, *h; float p[3], o[3], q; int x, y, w = 34 * s;
        if (!g_el[i].vis || !rd(e, 0x150) || P32(e, 0xB4) != g_el[i].id || !(h = (BYTE *)P32(e, 0xC8)) || !rd(h, 0x10) || PF(h, 8) <= 0 || PF(h, 0xC) <= 0) continue;
        p[0] = PF(e, 0x144); p[1] = PF(e, 0x148); p[2] = PF(e, 0x12C); o[2] = 0;
        ((void (__thiscall *)(void*, float*, const float*))0x4B33C0)(rn, o, p);
        if (!(o[2] > 0) || !(o[0] > 0 && o[0] < g_gw && o[1] > 0 && o[1] < g_gh)) continue;
        x = (int)(o[0] / g_k) - w / 2; y = (int)(o[1] / g_k) - 26 * s; q = PF(h, 8) / PF(h, 0xC); if (q > 1) q = 1;
        rect((float)(x - s), (float)(y - s), (float)(w + 2 * s), (float)(13 * s), 0x70000000);
        text(x + (w - 29 * s) / 2, y, "ELITE", 0xFFFFC040);
        rect((float)x, (float)(y + 9 * s), (float)w, (float)(2 * s), 0x50FFFFFF); rect((float)x, (float)(y + 9 * s), w * q, (float)(2 * s), 0xFFFF6040);
    }
}
static void tn_hud(void)   /* v0.14: name and HP bar above the enemy in front of the dragon */
{
    BYTE *rn = (BYTE *)P32(g_app, 8), *e = g_tn.e, *h; float p[3], o[3], q; char l[64]; int s = g_s, x, y, w, el, lv;
    if (!rn || !rd(rn, 0x530) || !tn_ok(e, g_tn.id)) return;
    h = (BYTE *)P32(e, 0xC8); p[0] = PF(e, 0x144); p[1] = PF(e, 0x148); p[2] = PF(e, 0x12C); o[2] = 0;
    ((void (__thiscall *)(void*, float*, const float*))0x4B33C0)(rn, o, p);
    if (!(o[2] > 0) || !(o[0] > 0 && o[0] < g_gw && o[1] > 0 && o[1] < g_gh)) return;
    type_label(l, 40, type_name((int)P32(e, 0xB8))); lv = ent_level(e);
    if (lv > 1 && lv <= 100) wsprintfA(l + slen(l), TR(" - STUFE %d", " - LEVEL %d"), lv);
    el = cfg.elmark && el_is(e); w = slen(l) * 6 * s;
    x = (int)(o[0] / g_k) - w / 2; y = (int)(o[1] / g_k) - (el ? 38 : 26) * s; if (y < 2 * s) y = 2 * s;
    rect((float)(x - 2 * s), (float)(y - s), (float)(w + 4 * s), (float)((el ? 10 : 13) * s), 0x70000000);
    text(x, y, l, el ? 0xFFFFC040 : 0xFFFFFFFF);
    if (el) return;   /* the elite marker has its own HP bar */
    q = PF(h, 8) / PF(h, 0xC); if (q > 1) q = 1;
    rect((float)x, (float)(y + 9 * s), (float)w, (float)(2 * s), 0x50FFFFFF); rect((float)x, (float)(y + 9 * s), w * q, (float)(2 * s), 0xFFFF6040);
}
static void hmsg_hud(void) { int s = g_s, w = slen(g_hmsg) * 6 * s + 8 * s; rect((float)((g_uw - w) / 2), (float)(g_uh / 5), (float)w, (float)(13 * s), 0x90000000); text((g_uw - w) / 2 + 4 * s, g_uh / 5 + 3 * s, g_hmsg, 0xFFFFE0A0); }
static void tab_compass(int x, int y, int w)
{
    char l[96]; int s = g_s, lh = 10 * s, n, i, bw = 4 * 6 * s, sx = x + w * 11 / 20, sw = w - (sx - x) - 6 * s, fr = g_cfx >= 0, np = -1;
    static const char *const pn[2][2] = { { "OBEN", "UNTEN" }, { "TOP", "BOTTOM" } };
    sect(x, &y, w, TR("KOMPASSLEISTE", "COMPASS BAR"));
#define CROW(lbl, var, key) n = toggle(x, y, w, lbl, cfg.var); if (n != cfg.var) { cfg.var = n; ini_set("Compass", key, n); g_ctt = 0; } y += lh + 3 * s;
    CROW(TR("KOMPASS IM SPIEL ANZEIGEN", "SHOW COMPASS IN GAME"), cmp, "Compass")
    CROW(TR("STADT UND BAUPLATZ", "TOWN AND BUILDING SITE"), cmptown, "CompassTown")
    CROW("LAIRS", cmplair, "CompassLairs")
    CROW(TR("KRISTALLE, ZAUBERROLLEN, ARTEFAKTE", "CRYSTALS, SPELL SCROLLS, ARTIFACTS"), cmpitem, "CompassItems")
    CROW(TR("MISSIONSZIELE", "MISSION TARGETS"), cmpmis, "CompassMission")
#undef CROW
    if (button(x, y, bw, lh, "<", 1)) np = fr ? cfg.cmppos : !cfg.cmppos;
    if (fr) scpy(l, TR("POSITION: FREI", "POSITION: FREE")); else wsprintfA(l, "POSITION: %s", pn[g_en][cfg.cmppos]);
    text(x + (w - slen(l) * 6 * s) / 2, y + 2 * s, l, 0xFFFFFFFF);
    if (button(x + w - bw, y, bw, lh, ">", 1)) np = fr ? cfg.cmppos : !cfg.cmppos;
    if (np >= 0) { cfg.cmppos = np; g_cfx = g_cfy = -1; ini_set("Compass", "CompassPosition", np); ini_set("Compass", "X", -1); ini_set("Compass", "Y", -1); }
    y += lh + 2 * s;
    {   /* v0.15: sliders for the position (left edge / top edge, 40 steps) */
        int hs = (g_gh + 240) / 480, uw, uh, mx, my, px, py, cx, cy, nx, ny; float k = buf_pct[cfg.cmpsz] / 100.0f;
        if (hs < 1) hs = 1;
        uw = (int)(g_gw / k); uh = (int)(g_gh / k); mx = (uw - 250 * hs) * 1000 / uw; my = (uh - 26 * hs) * 1000 / uh; if (mx < 40) mx = 40; if (my < 40) my = 40;
        px = g_cfx >= 0 ? g_cfx : (uw - 250 * hs) / 2 * 1000 / uw; py = g_cfx >= 0 ? g_cfy : (cfg.cmppos ? uh - uh / 6 : uh / 14) * 1000 / uh; if (px < 0) px = 0;
        cx = (px * 40 + mx / 2) / mx; cy = (py * 40 + my / 2) / my; if (cx > 40) cx = 40; if (cy > 40) cy = 40;
        text(x, y, TR("WAAGERECHT", "HORIZONTAL"), 0xFFFFFFFF); nx = slider(524288, sx, y + 3 * s, sw, 41, cx); y += lh + 6 * s;
        text(x, y, TR("SENKRECHT", "VERTICAL"), 0xFFFFFFFF); ny = slider(1048576, sx, y + 3 * s, sw, 41, cy); y += lh + 6 * s;
        if (nx != cx || ny != cy) { g_cfx = nx != cx ? nx * mx / 40 : px; g_cfy = ny != cy ? ny * my / 40 : py; }
    }
    text(x, y, TR("ODER DEN GELBEN RAHMEN IM SPIEL MIT DER MAUS ZIEHEN.", "OR DRAG THE YELLOW FRAME IN GAME WITH THE MOUSE."), 0xFF909090); y += lh + 2 * s;
    wsprintfA(l, TR("GROESSE: %d%%", "SIZE: %d%%"), buf_pct[cfg.cmpsz]); text(x, y, l, 0xFFFFFFFF); cfg.cmpsz = slider(262144, sx, y + 3 * s, sw, NBS, cfg.cmpsz); y += lh + 8 * s;
    sect(x, &y, w, TR("ZEICHEN", "SYMBOLS"));
    for (i = 0; i < NCT; i++) {
        int c = 0, k, xx = x + (i % 2) * (w / 2);
        for (k = 0; k < g_nct; k++) if (g_ct[k].t == i) c++;
        icon(xx, y, ct_ico[i], ct_col[i]); if (g_U) wsprintfA(l, "%s (%d)", ct_name[g_en][i], c); else scpy(l, ct_name[g_en][i]);
        text(xx + 12 * s, y, l, 0xFFD0D0D0); if (i % 2 || i == NCT - 1) y += lh + 2 * s;
    }
    y += 4 * s;
    wrap_text(x, &y, w, TR("DER KOMPASS ZEIGT NUR ORTE, DIE AUF DER MINIMAP SCHON AUFGEDECKT SIND. AUSNAHME: ZIELE DES AKTUELLEN AUFTRAGS. DIE ZAHL UNTER DER LEISTE IST DIE ENTFERNUNG ZUM ZIEL IN DER MITTE. EIN PFEIL AM RAND HEISST: DAS NAECHSTE MISSIONSZIEL LIEGT HINTER DIR.",
                                    "THE COMPASS ONLY SHOWS PLACES THAT ARE ALREADY UNCOVERED ON THE MINIMAP. EXCEPTION: TARGETS OF THE CURRENT MISSION. THE NUMBER BELOW THE BAR IS THE DISTANCE TO THE TARGET IN THE MIDDLE. AN ARROW AT THE EDGE MEANS: THE NEXT MISSION TARGET IS BEHIND YOU."), 6, 0xFF909090);
}
/* ---- v0.13: tab SPELLS: spell sets and the game's own spell texts ---- */
static void para(int x, int *y, int w, const char *p, int maxl, DWORD c)   /* text with line breaks, wrapped */
{
    char l[600]; int y0 = *y;
    while (*p && maxl > 0) {
        int n = 0; while (*p == '\r' || *p == '\n') p++;
        while (p[n] && p[n] != '\r' && p[n] != '\n' && n < 598) { l[n] = p[n]; n++; }
        l[n] = 0; p += n; y0 = *y; if (n) wrap_text(x, y, w, l, maxl, c);
        maxl -= (*y - y0) / (10 * g_s); if (!n) break;
    }
}
static void tab_spells(int x, int y, int w, int h, int ingame)
{
    static struct { int f, slot; char nm[28]; } sp[128]; static int nsp, page; static DWORD last; DWORD now = GetTickCount();
    char l[96], kn[16]; int s = g_s, lh = 10 * s, k, i, y1 = y + h, b1 = 10 * 6 * s, b2 = 11 * 6 * s, b3 = 13 * 6 * s, per = 16, cw = w / 2, pages;
    sect(x, &y, w, TR("ZAUBER-SAETZE", "SPELL SETS"));
    if (!ingame) { text(x, y, TR("KEIN SPIELER AKTIV", "NO PLAYER ACTIVE"), 0xFF909090); return; }
    if (g_settype != (int)P32(g_E, 0xB8)) { int wf[12], ws[12]; g_settype = (int)P32(g_E, 0xB8); for (k = 0; k < NSET; k++) g_setn[k] = set_read(k, wf, ws); }
    for (k = 0; k < NSET; k++) {
        int bx = x + w - b1 - b2 - b3 - 4 * s;
        if (g_setn[k]) wsprintfA(l, TR("SATZ %d: %d ZAUBER", "SET %d: %d SPELLS"), k + 1, g_setn[k]); else wsprintfA(l, TR("SATZ %d: LEER", "SET %d: EMPTY"), k + 1);
        text(x, y + 2 * s, l, g_setn[k] ? 0xFFFFFFFF : 0xFF909090);
        if (g_capture == CAP_OPEN + 1 + k) scpy(l, TR("TASTE...", "KEY..."));
        else { if (g_setkey[k]) vk_label(g_setkey[k], kn); else scpy(kn, "-"); wsprintfA(l, TR("TASTE: %.7s", "KEY: %.8s"), kn); }
        if (button(bx, y, b3, lh, l, 1)) g_capture = g_capture == CAP_OPEN + 1 + k ? -1 : CAP_OPEN + 1 + k;
        if (button(bx + b3 + 2 * s, y, b1, lh, TR("SPEICHERN", "SAVE"), 1)) { g_setn[k] = set_save(k);
            if (g_setn[k]) wsprintfA(g_msg, TR("SATZ %d: %d ZAUBER GESPEICHERT", "SET %d: %d SPELLS SAVED"), k + 1, g_setn[k]); else scpy(g_msg, TR("KEINE ZAUBER AUF DEN PLAETZEN", "NO SPELLS IN THE SLOTS")); g_msgt = 180; }
        if (button(bx + b3 + b1 + 4 * s, y, b2, lh, TR("ANWENDEN", "APPLY"), g_setn[k] > 0)) g_req_set = k + 1;
        y += lh + 3 * s;
    }
    text(x, y, g_capture > CAP_OPEN ? TR("TASTE DRUECKEN. ESC = ABBRECHEN, ENTF = KEINE TASTE.", "PRESS A KEY. ESC = CANCEL, DEL = NO KEY.")
                                    : TR("SPEICHERN = BELEGTE PLAETZE MERKEN. NEUE ZAUBER MUESSEN ERST AUFLADEN.", "SAVE = REMEMBER THE SLOTS. NEWLY PLACED SPELLS HAVE TO CHARGE FIRST."), 0xFF909090); y += lh + 6 * s;
    if (now - last > 1000 || !nsp) {   /* list of the known spells: slots first (key 1..12), then the book */
        BYTE **a; int in, n, j; last = now; nsp = 0;
        for (in = 1; in >= 0; in--) { int st = nsp; n = sp_list(in, &a);
            for (i = 0; i < n && nsp < 128; i++) {
                int f, sl; BYTE *fo, *e; const char *id; char nm[28];
                if (!a[i] || !rd(a[i], 0x68) || !(fo = force_get(f = (int)P32(a[i], 0x64)))) continue;
                id = (const char *)P32(fo, 0x6C); if (!id || !rd(id, 2) || !lstrcmpiA(id, "Replacement")) continue;
                e = sp_entry(f); sl = in && e ? (int)P32(e, 0x11C) : -1; gtext(nm, sizeof(nm), gstr(id), 1);
                for (j = nsp; j > st && (in ? sp[j - 1].slot < sl : lstrcmpiA(sp[j - 1].nm, nm) > 0); j--) sp[j] = sp[j - 1];
                sp[j].f = f; sp[j].slot = sl; scpy(sp[j].nm, nm); nsp++; } }
    }
    pages = (nsp + per - 1) / per; if (pages < 1) pages = 1; if (page >= pages) page = pages - 1;
    wsprintfA(l, TR("ZAUBER-INFO: %d BEKANNT", "SPELL INFO: %d KNOWN"), nsp); sect(x, &y, w, l);
    for (i = 0; i < per && page * per + i < nsp; i++) {
        int q = page * per + i, xx = x + (i % 2) * cw, yy = y + (i / 2) * lh;
        if (hit(xx, yy, cw - 2 * s, lh)) { rect((float)xx, (float)yy, (float)(cw - 2 * s), (float)lh, 0x40FFD060); if (g_click) { g_spf = sp[q].f; g_req_spt = g_spf + 1; } }
        if (sp[q].f == g_spf) rect((float)xx, (float)yy, (float)(cw - 2 * s), (float)lh, 0x50E0A040);
        if (sp[q].slot >= 0) wsprintfA(l, "%2d %s", 12 - sp[q].slot, sp[q].nm); else wsprintfA(l, "-  %s", sp[q].nm);
        text(xx + s, yy + 2 * s, l, sp[q].slot >= 0 ? 0xFFFFE0A0 : 0xFFA0A0A0);
    }
    y += per / 2 * lh + 3 * s;
    if (pages > 1) {
        if (button(x, y, 4 * 6 * s, lh, "<", page > 0)) page--;
        wsprintfA(l, TR("SEITE %d / %d", "PAGE %d / %d"), page + 1, pages); text(x + (w - slen(l) * 6 * s) / 2, y + 2 * s, l, 0xFFC0C0C0);
        if (button(x + w - 4 * 6 * s, y, 4 * 6 * s, lh, ">", page + 1 < pages)) page++;
        y += lh + 3 * s;
    }
    if (g_spf >= 0 && g_sptxt[0]) para(x, &y, w, g_sptxt, (y1 - y) / lh, 0xFFFFFFFF);
    else text(x, y + 2 * s, TR("ZAUBER ANKLICKEN = STUFE, STAERKE, REICHWEITE, TEXT. ZAHL = TASTE.", "CLICK A SPELL = LEVEL, POWER, DISTANCE, TEXT. NUMBER = KEY."), 0xFF909090);
}
/* ---- v0.13: tab BESTIARY: values of monsters, humans and lairs from the game's own tables (claude\analyse\zauberwerte.md) ---- */
static short g_bl[3][160]; static int g_bn[3], g_bc, g_bp[3], g_bs[3] = { -1, -1, -1 }; static BYTE *g_bdb;
static int pre_ci(const char *t, const char *k) { while (*k) if (lc(*t++) != lc(*k++)) return 0; return 1; }
static void bst_build(void)
{
    BYTE *db = (BYTE *)P32(g_app, 0x4C); int i, n = type_num(), c, j;
    if (db == g_bdb && g_bn[0]) return;
    g_bdb = db; g_bn[0] = g_bn[1] = g_bn[2] = 0; g_bs[0] = g_bs[1] = g_bs[2] = -1;
    for (i = 0; i < n; i++) {
        BYTE *t = type_get(i), *v; const char *g, *nm;
        if (!t || !(v = (BYTE *)P32(t, 0x20)) || !rd(v, 12) || PF(v, 0) <= 0) continue;
        nm = type_name(i); g = (const char *)P32(t, 0x94); if (!g || !rd(g, 2)) g = "";
        if (P32(t, 0x80)) c = 2; else if (pre_ci(g, "People")) c = 1;
        else if (pre_ci(g, "Monsters") || pre_ci(g, "NPC") || (pre_ci(g, "Birds") && PF(v, 8) > 0) || !lstrcmpiA(nm, "Meduza")) c = 0; else continue;
        for (j = 0; j < g_bn[c]; j++) if (!lstrcmpiA(type_name(g_bl[c][j]), nm)) break;
        if (j < g_bn[c] || g_bn[c] >= 160) continue;
        for (j = g_bn[c]++; j > 0 && lstrcmpiA(type_name(g_bl[c][j - 1]), nm) > 0; j--) g_bl[c][j] = g_bl[c][j - 1];
        g_bl[c][j] = (short)i;
    }
}
static int def_pct(int n)   /* armour / resistance value -> percent, same steps as Unit::GetArmor 0x415B50 */
{
    static const struct { short lim, f; } st[] = { { 60, 500 }, { 90, 444 }, { 150, 333 }, { 300, 200 }, { 450, 156 }, { 600, 133 }, { 900, 100 }, { 1500, 67 } }; int i;
    if (n <= 0) return 0;
    for (i = 0; i < 8; i++) if (n < st[i].lim) return (n * st[i].f + 500) / 1000;
    return 100;
}
static int lair_makes(BYTE *lb, int k, const char **nm)   /* k-th product of a lair: number, 0 = none (+0x18 count, +0x24 array of pointers to { GString name; int number }) */
{
    BYTE *p; if (!rd(lb, 0x28) || k >= (int)P32(lb, 0x18) || !(p = (BYTE *)P32(lb, 0x24)) || !rd(p + k * 4, 4) || !(p = (BYTE *)P32(p, k * 4)) || !rd(p, 12)) return 0;
    *nm = (const char *)P32(p, 0); return *nm && rd(*nm, 2) ? (int)P32(p, 8) : 0;
}
static void lex_goto(int type)   /* v0.14: select the entry of this unit type */
{
    int c, q, per = 24; const char *nm = type_name(type);
    for (c = 0; c < 3; c++) for (q = 0; q < g_bn[c]; q++) if (!lstrcmpiA(type_name(g_bl[c][q]), nm)) { g_bc = c; g_bs[c] = q; g_bp[c] = q / per; return; }
}
static void tab_lex(int x, int y, int w, int h)
{
    static const char *const cn[2][3] = { { "MONSTER", "MENSCHEN", "LAIRS" }, { "MONSTERS", "HUMANS", "LAIRS" } };
    char l[128], nm[48]; int s = g_s, lh = 10 * s, k, i, per = 24, lw = 25 * 6 * s, dx, dw, y0, c, id; BYTE *t, *v, *a, *g;
    if (!g_app || !type_num()) { text(x, y, TR("NOCH KEINE SPIELDATEN GELADEN", "NO GAME DATA LOADED YET"), 0xFF909090); return; }
    bst_build();
    {   /* v0.14: which enemy was that? */
        int bw = 44 * 6 * s, n;
        if (g_tntype >= 0 && type_get(g_tntype)) { type_label(nm, 26, type_name(g_tntype)); wsprintfA(l, TR("ZULETZT GESEHEN: %s", "LAST SEEN: %s"), nm); if (button(x, y, bw, lh, l, 1)) lex_goto(g_tntype); }
        else button(x, y, bw, lh, TR("ZULETZT GESEHEN: -", "LAST SEEN: -"), 0);
        n = toggle(x + bw + 4 * s, y, w - bw - 4 * s, TR("NAMEN IM SPIEL", "NAMES IN GAME"), cfg.tname); if (n != cfg.tname) { cfg.tname = n; g_tn.e = 0; ini_set("Bestiary", "EnemyNames", n); }
        y += lh + 4 * s;
    }
    for (k = 0; k < 3; k++) { int bw = (w - 4 * s) / 3; wsprintfA(l, "%s (%d)", cn[g_en][k], g_bn[k]); if (button(x + k * (bw + 2 * s), y, bw, lh + 2 * s, l, g_bc != k)) g_bc = k; }
    y += lh + 6 * s; y0 = y; c = g_bc; if (g_bp[c] * per >= g_bn[c]) g_bp[c] = 0;
    for (i = 0; i < per && g_bp[c] * per + i < g_bn[c]; i++) {
        int q = g_bp[c] * per + i, yy = y + i * lh;
        if (hit(x, yy, lw, lh)) { rect((float)x, (float)yy, (float)lw, (float)lh, 0x40FFD060); if (g_click) g_bs[c] = q; }
        if (q == g_bs[c]) rect((float)x, (float)yy, (float)lw, (float)lh, 0x50E0A040);
        type_label(nm, 25, type_name(g_bl[c][q])); text(x + s, yy + 2 * s, nm, q == g_bs[c] ? 0xFFFFFFFF : 0xFFC0C0C0);
    }
    if (g_bn[c] > per) {
        int yy = y + per * lh + 2 * s; if (button(x, yy, 4 * 6 * s, lh, "<", g_bp[c] > 0)) g_bp[c]--;
        wsprintfA(l, "%d / %d", g_bp[c] + 1, (g_bn[c] + per - 1) / per); text(x + (lw - slen(l) * 6 * s) / 2, yy + 2 * s, l, 0xFFC0C0C0);
        if (button(x + lw - 4 * 6 * s, yy, 4 * 6 * s, lh, ">", (g_bp[c] + 1) * per < g_bn[c])) g_bp[c]++;
    }
    dx = x + lw + 6 * s; dw = w - lw - 6 * s; y = y0;
    if (g_bs[c] < 0) { wrap_text(dx, &y, dw, TR("LINKS EINEN EINTRAG ANKLICKEN. DIE WERTE KOMMEN DIREKT AUS DEN SPIELDATEN.", "CLICK AN ENTRY ON THE LEFT. THE VALUES COME DIRECTLY FROM THE GAME DATA."), 4, 0xFF909090); return; }
    id = g_bl[c][g_bs[c]]; t = type_get(id); if (!t || !(v = (BYTE *)P32(t, 0x20)) || !rd(v, 12)) return;
    type_label(nm, 40, type_name(id)); sect(dx, &y, dw, nm);
#define LROW(...) { wsprintfA(l, __VA_ARGS__); text(dx, y, l, 0xFFE0E0E0); y += lh + s; }
    LROW(TR("LEBENSPUNKTE: %d", "HIT POINTS: %d"), (int)PF(v, 0))
    if (c < 2) { text(dx, y, TR("JE STERN +50 % LEBENSPUNKTE UND XP X STUFE", "EACH STAR +50 % HIT POINTS, XP X LEVEL"), 0xFF909090); y += lh + s; }
    if (c < 2 && cfg.dhp != DIF1) LROW(TR("MIT DEINER SCHWIERIGKEIT: %d", "WITH YOUR DIFFICULTY: %d"), (int)(PF(v, 0) * dif_f[cfg.dhp] / 100))
    if (PF(v, 4) > 0) LROW(TR("REGENERATION: %d.%02d PRO SEKUNDE", "REGENERATION: %d.%02d PER SECOND"), (int)PF(v, 4), (int)(PF(v, 4) * 100) % 100)
    LROW("XP: %d", (int)PF(v, 8))
    g = (BYTE *)P32(g_app, 0x44); a = 0;
    if (c < 2 && g && rd(g + 0x28, 4) && P32(g, 0x28)) a = ((BYTE *(__thiscall *)(void*, void*))0x42D750)((void *)P32(g, 0x28), t + 0x54);   /* values of the AI description, only with a game loaded */
    if (a && rd(a, 0x100)) {
        BYTE *m; int n, wp, o; float sp = 0;
        y += 2 * s;
        LROW(TR("RUESTUNG: %d (%d%%)  RESISTENZ: %d (%d%%)", "ARMOR: %d (%d%%)  RESISTANCE: %d (%d%%)"), (int)P32(a, 0xE0), def_pct((int)P32(a, 0xE0)), (int)P32(a, 0xF4), def_pct((int)P32(a, 0xF4)))
        LROW(TR("KRAFT: %d", "POWER: %d"), (int)P32(a, 0xD4))
        n = (int)P32(a, 0x74); m = (BYTE *)P32(a, 0x6C);
        if (n > 0 && n <= 64 && m && rd(m, n * 0x10)) for (i = 0; i < n; i++) if (PF(m, i * 0x10) > sp && PF(m, i * 0x10) < 1000) sp = PF(m, i * 0x10);
        if (sp > 0) LROW(TR("TEMPO: BIS %d.%d", "SPEED: UP TO %d.%d"), (int)sp, (int)(sp * 10) % 10)
        LROW(TR("SICHT: %d   GEHOER: %d", "SIGHT: %d   HEARING: %d"), (int)PF(a, 0x38), (int)PF(a, 0x3C))
        for (wp = 0, o = 0x78; o <= 0x80; o += 8) {   /* +0x78 magic / +0x80 real weapons: force index array, count behind it */
            BYTE *fl = (BYTE *)P32(a, o), *fo; n = (int)P32(a, o + 4);
            if (n <= 0 || n > 32 || !fl || !rd(fl, n * 4)) continue;
            for (i = 0; i < n && wp < 6; i++) if ((fo = force_get((int)P32(fl, i * 4)))) {
                float dm = ((float (__thiscall *)(void*, int, float))0x431650)((void *)P32(g_app, 0x58), (int)P32(fl, i * 4), PF(fo, 0x2C)) * (1.0f + 0.04f * (float)(int)P32(a, 0xD4)); char fn[24];
                if (!wp) { y += 3 * s; sect(dx, &y, dw, TR("ANGRIFFE (SCHADEN GESCHAETZT)", "ATTACKS (DAMAGE ESTIMATED)")); }
                type_label(fn, 21, force_name((int)P32(fl, i * 4))); wp++;
                if (dm > 0 && dm < 100000) LROW(TR("%s: %d, WEITE %d", "%s: %d, RANGE %d"), fn, (int)(dm + 0.5f), (int)PF(fo, 0x20)) else LROW(TR("%s: WEITE %d", "%s: RANGE %d"), fn, (int)PF(fo, 0x20))
            }
        }
    } else if (c < 2) { y += 2 * s; wrap_text(dx, &y, dw, TR("WEITERE WERTE NUR MIT GELADENEM SPIEL.", "MORE VALUES ONLY WITH A GAME LOADED."), 2, 0xFF909090); }
    if (c == 2 && P32(t, 0x80)) {
        const char *pn; int n; y += 3 * s; sect(dx, &y, dw, TR("ERZEUGT", "PRODUCES"));
        for (k = 0; k < 12 && (n = lair_makes((BYTE *)P32(t, 0x80), k, &pn)) > 0; k++) { type_label(nm, 40, pn); LROW("%d X %s", n, nm) }
        if (!k) { text(dx, y, "-", 0xFF909090); y += lh; }
    } else if (c < 2) {
        int cnt = 0; const char *pn, *me = type_name(id); char fl[128]; fl[0] = 0;
        for (i = 0; i < g_bn[2]; i++) { BYTE *lt = type_get(g_bl[2][i]); int q; if (!lt || !P32(lt, 0x80)) continue;
            for (q = 0; q < 12 && lair_makes((BYTE *)P32(lt, 0x80), q, &pn) > 0; q++) if (!lstrcmpiA(pn, me)) { type_label(nm, 24, type_name(g_bl[2][i])); if (slen(fl) < 96) { if (cnt) scat(fl, ", "); scat(fl, nm); } cnt++; break; } }
        if (cnt) { y += 3 * s; sect(dx, &y, dw, TR("KOMMT AUS", "COMES FROM")); wrap_text(dx, &y, dw, fl, 4, 0xFFE0E0E0); }
    }
#undef LROW
}
static void tab_debug(int x, int y, int w)
{
    char l[96]; int s = g_s, lh = 10 * s, n, k;
    static const char *const hn[HK_N] = { "AUTO-ZIEL 0x42BDC5", "SCHADEN 0x43CA9D", "KILL-XP 0x4463F8", "LAIR-SPERRE 0x518DE6",
                                          "SEELEN 0x41619C", "KILLS 0x61D2D4/0x446737", "KEYMAPPER (DINPUT8)" };
    sect(x, &y, w, TR("DEBUG (STANDARD: AUS)", "DEBUG (DEFAULT: OFF)"));
    n = toggle(x, y, w, TR("DETAIL-LOG IN SCALEUP.LOG", "DETAILED LOG IN SCALEUP.LOG"), g_dbglog); if (n != g_dbglog) { g_dbglog = n; ini_set("Debug", "Log", n); } y += lh + 6 * s;
    sect(x, &y, w, TR("HOOKS", "HOOKS"));
    for (k = 0; k < HK_N; k++) { wsprintfA(l, "%s: %s", hn[k], g_hk[k] ? TR("AKTIV", "ACTIVE") : TR("AUS", "OFF")); text(x, y, l, g_hk[k] ? 0xFF80FF80 : 0xFF909090); y += lh; }
    y += 4 * s;
    text(x, y, TR("IMMER GELOGGT: VERSION, HOOKS, FEHLER", "ALWAYS LOGGED: VERSION, HOOKS, ERRORS"), 0xFF909090); y += lh;
    text(x, y, TR("DBG IM KOPF ERNEUT: ZURUECK ZU DEN REITERN", "DBG IN HEADER AGAIN: BACK TO TABS"), 0xFF909090);
}

#define NTABS 11
#define TAB_KEYS 3
#define TAB_SPELLS 9   /* v0.13 */
/* The menu is an EmberSight panel: EmberSight draws frame, header (title, DBG, DE/EN, ZOOM), tabs, footer and cursor
   and owns the overlay mouse. Without embersight.dll there is no menu (settings from scaleup.ini stay active). */
static void ui(void)
{
    ES_UI *u = g_esui;
    int s = g_s, lh = 10 * s, cw = u->w, yc, ch, xa = u->x, t, ingame;
    static int prevtab;
    static const char *const tabl[2][NTABS] = { { "DRACHE", "ZIEL", "SCHWIERIG", "TASTEN", "BUFFS", "MISSION", "EXTRA", "BOUNTY", "KOMPASS", "ZAUBER", "LEXIKON" },
                                                { "DRAGON", "TARGET", "DIFFICULTY", "KEYS", "BUFFS", "MISSION", "EXTRA", "BOUNTY", "COMPASS", "SPELLS", "BESTIARY" } };
    g_click = u->click && !g_drag;
    ingame = g_U != 0;
    ch = 32 * lh;                                   /* content height (fixed, same for all tabs) */

    if (u->hbutton(u, "DBG", cfg.tab == NTABS)) {
        if (cfg.tab == NTABS) cfg.tab = prevtab; else { prevtab = cfg.tab; cfg.tab = NTABS; g_capture = -1; }
        ini_set("Overlay", "Tab", cfg.tab); }
    if (cfg.tab < 0 || cfg.tab > NTABS) cfg.tab = 0;
    u->y = u->top;
    t = u->tabs(u, tabl[g_en], 0, NTABS, cfg.tab == NTABS ? -1 : cfg.tab);
    if (t >= 0 && t < NTABS && t != cfg.tab) { cfg.tab = t; ini_set("Overlay", "Tab", t); g_capture = -1; }
    yc = u->y + s;

    switch (cfg.tab) {
    case 0: tab_dragon(xa, yc, cw, ingame); break;
    case 1: tab_target(xa, yc, cw); break;
    case 2: tab_diff(xa, yc, cw); break;
    case 3: tab_keys(xa, yc, cw, ch); break;
    case 4: tab_buffs(xa, yc, cw); break;
    case 5: tab_world(xa, yc, cw, ch, ingame); break;
    case 6: tab_extra(xa, yc, cw); break;
    case 7: tab_bounty(xa, yc, cw); break;
    case 8: tab_compass(xa, yc, cw); break;
    case TAB_SPELLS: tab_spells(xa, yc, cw, ch, ingame && g_E != 0); break;
    case 10: tab_lex(xa, yc, cw, ch); break;
    case NTABS: tab_debug(xa, yc, cw); break;
    }
    u->y = yc + ch;

    if (g_msgt > 0) { g_msgt--; u->footer(u, g_msg, 0xFF80FF80); }
    else if (g_netlock && cfg.tab == 2) u->footer(u, TR("NETZSPIEL: GEGNER-WERTE, INVASION, LAIRS, ELITE GESPERRT", "NETWORK GAME: ENEMY VALUES, INVASION, LAIRS, ELITE LOCKED"), 0xFFFFC040);
    else u->footer(u, TR("X: SCHLIESSEN  -  KOPF ZIEHEN: VERSCHIEBEN", "X: CLOSE  -  DRAG HEADER: MOVE"), 0xFF707070);

    if (!g_btn && g_drag) {
        if (g_save & DIF_BITS) diff_save();
        if (g_save & 1073741824) ini_set("Difficulty", "LairSpeed", cfg.lairsp);
        if (g_save & 256) ini_set("AutoTarget", "Range", cfg.aimrng);
        if (g_save & 512) ini_set("AutoTarget", "NearRadius", cfg.aimnear);
        if (g_save & 1024) ini_set("AutoTarget", "Angle", cfg.aimang);
        if (g_save & 2048) ini_set("AutoTarget", "MinDistance", cfg.aimmin);
        if (g_save & 4096) ini_set("Buffs", "Size", cfg.bufsz);
        if (g_save & 8192) ini_set("Bounty", "Size", bty.sz);
        /* v0.13 */
        if (g_save & 16384) ini_set("Elite", "EliteChance", cfg.elch);
        if (g_save & 32768) ini_set("Elite", "EliteStrength", cfg.elst);
        if (g_save & 65536) { ini_set("Autosave", "AutosaveInterval", cfg.asint); g_as_ms = 0; }
        if (g_save & 131072) ini_set("Autosave", "AutosaveSlots", cfg.asslots);
        if (g_save & 262144) ini_set("Compass", "CompassSize", cfg.cmpsz);
        if (g_save & (524288 | 1048576)) { ini_set("Compass", "X", g_cfx); ini_set("Compass", "Y", g_cfy); }   /* v0.15 */
        g_save = 0; g_drag = 0;
    }
}

/* --- EmberSight ---------------------------------------------------------- */
static ES_REGISTER g_es_reg; static ES_GETSTATE g_es_get; static ES_SHOW g_es_show; static int g_es_tried, g_es_single, g_es_seen;
static int __stdcall su_panel(ES_UI *u, void *user);
static const ES_PANEL g_es_panel = { sizeof(ES_PANEL), "scaleup", "SCALEUP", SU_VER, su_panel, 0, ESF_HUB, 72, 0, 0, 125 };
static void es_poll(void)   /* once per frame: register the menu, language of EmberSight */
{
    if (!g_es_tried) {
        HMODULE m = GetModuleHandleA("embersight.dll");
        g_es_tried = 1;
        if (m) { g_es_reg = (ES_REGISTER)GetProcAddress(m, "ES_Register"); g_es_get = (ES_GETSTATE)GetProcAddress(m, "ES_GetState"); g_es_show = (ES_SHOW)GetProcAddress(m, "ES_Show"); }
        if (g_es_reg && g_es_get) { char b[64]; wsprintfA(b, "EmberSight: Menue angemeldet (api %d)", g_es_reg(&g_es_panel)); logw(b); }
        else { g_es_reg = 0; g_es_get = 0; logw("EmberSight (embersight.dll) nicht geladen: kein Menue (Mod Patcher: EmberSight einschalten)"); }
    }
    if (g_es_get) { ES_STATE st; memset(&st, 0, sizeof st); st.size = sizeof st; g_es_get(&st); g_en = st.en;
        g_opress = st.mouse && st.btn && !g_olast; g_olast = st.mouse && st.btn;
        g_eshud = st.hudoff; g_om = st.mouse; g_omx = st.mx; g_omy = st.my; g_obtn = st.btn; g_oover = st.over; g_orw = st.rw; g_orh = st.rh;
        if (cfg.visible && !g_es_seen) { g_capture = -1; g_bpv = 0; }   /* window closed: stop key capture and buff example */
        cfg.visible = g_es_seen; g_es_seen = 0;
        g_es_single = g_es_show && !st.hubmode; }
}
static int __stdcall su_panel(ES_UI *u, void *user)
{
    int ss = g_s;
    g_es_seen = 1;
    g_esui = u; g_s = u->s; g_en = u->en;
    g_mousemode = u->mx != -32768; g_ux = u->mx; g_uy = u->my; g_btn = u->btn; g_drag = u->drag;
    ui();
    u->drag = g_drag; g_esui = 0; g_s = ss; g_mousemode = 0;
    return ESP_SHOW | ESP_MOUSE;
}

/* --- buff display with saved render states -------------------------------- */
static const DWORD rs_ids[] = { 7, 8, 14, 15, 19, 20, 22, 27, 28, 29, 52, 136, 137, 168, 171, 151 };
#define NRS (sizeof(rs_ids) / sizeof(rs_ids[0]))
static const DWORD rs_val[NRS] = { 0, 3, 0, 0, 5, 6, 1, 1, 0, 0, 0, 1, 0, 0xF, 1, 0 };
static const DWORD ts_ids[] = { 1, 2, 4, 5 };
static const DWORD ts_val[] = { 2, 0, 2, 0 };
/* v0.10: game HUD hidden by dragon_gfx (HUD key, photo mode) -> hide own displays too (export DG_HudHidden, v1.25+) */
static int gfx_hud_hidden(void)
{
    static int (__stdcall *f)(void); static int tried;
    if (!tried) { HMODULE m = GetModuleHandleA("dragon_gfx.dll"); tried = 1; if (m && !(f = (int (__stdcall *)(void))GetProcAddress(m, "DG_HudHidden"))) f = (int (__stdcall *)(void))GetProcAddress(m, "_DG_HudHidden@0"); }   /* v0.14: up to gfx v1.27 only the decorated name was exported */
    return f ? f() : 0;
}
static void draw_overlay(void *dev)
{
    DWORD rs_old[NRS], ts_old[4], ts1c, ts1a, vs, ps = 0, vpo[6], vpf[6]; void *tex = 0; unsigned i; int vpok;
    ES_DRAWPASS dp = 0; HMODULE m = GetModuleHandleA("embersight.dll");
    g_dev = dev;
    if (m) dp = (ES_DRAWPASS)GetProcAddress(m, "ES_DrawPass");   /* own display: not hidden as game HUD while the hub is open */
    if (((PFN_v)VT(dev)[D_BeginScene])(dev) < 0) return;
    vpok = ((PFN_vp)VT(dev)[D_GetViewport])(dev, vpo) >= 0;
    vpf[0] = vpf[1] = 0; vpf[2] = g_gw; vpf[3] = g_gh; ((float *)vpf)[4] = 0; ((float *)vpf)[5] = 1;
    ((PFN_vp)VT(dev)[D_SetViewport])(dev, vpf);
    for (i = 0; i < NRS; i++) ((PFN_up)VT(dev)[D_GetRenderState])(dev, rs_ids[i], &rs_old[i]);
    for (i = 0; i < 4; i++) ((PFN_uup)VT(dev)[D_GetTSS])(dev, 0, ts_ids[i], &ts_old[i]);
    ((PFN_uup)VT(dev)[D_GetTSS])(dev, 1, 1, &ts1c); ((PFN_uup)VT(dev)[D_GetTSS])(dev, 1, 4, &ts1a);
    ((PFN_upp)VT(dev)[D_GetTexture])(dev, 0, &tex);
    ((PFN_p)VT(dev)[D_GetVertexShader])(dev, &vs);
    ((PFN_p)VT(dev)[D_GetPixelShader])(dev, &ps);

    for (i = 0; i < NRS; i++) ((PFN_uu)VT(dev)[D_SetRenderState])(dev, rs_ids[i], rs_val[i]);
    for (i = 0; i < 4; i++) ((PFN_uuu)VT(dev)[D_SetTSS])(dev, 0, ts_ids[i], ts_val[i]);
    ((PFN_uuu)VT(dev)[D_SetTSS])(dev, 1, 1, 1); ((PFN_uuu)VT(dev)[D_SetTSS])(dev, 1, 4, 1);
    ((PFN_upv)VT(dev)[D_SetTexture])(dev, 0, 0);
    ((PFN_u)VT(dev)[D_SetPixelShader])(dev, 0);
    ((PFN_u)VT(dev)[D_SetVertexShader])(dev, 0x44 /*XYZRHW|DIFFUSE*/);

    if (dp) dp(1);
    g_s = (g_gh + 240) / 480; if (g_s < 1) g_s = 1;
    g_k = buf_pct[cfg.bufsz] / 100.0f; g_uw = (int)(g_gw / g_k); g_uh = (int)(g_gh / g_k);
    if (cfg.buff || buff_pv()) buff_hud();
    if (bty_hud_on()) { g_k = bty_pct[bty.sz] / 100.0f; g_uw = (int)(g_gw / g_k); g_uh = (int)(g_gh / g_k); bty_hud(); }
    if (!gfx_hud_hidden()) {   /* v0.13 */
        int hub = g_eshud && !(cfg.visible && cfg.tab == 8);   /* v0.14: EmberSight "HUD OFF", except while the compass is being set up */
        if (cmp_on() && !hub) { g_k = buf_pct[cfg.cmpsz] / 100.0f; g_uw = (int)(g_gw / g_k); g_uh = (int)(g_gh / g_k); cmp_hud(); }
        g_k = 1; g_uw = g_gw; g_uh = g_gh;
        if (g_nel && cfg.elmark && !g_eshud && in_world()) el_hud();
        if (tn_on() && !g_eshud) tn_hud();
        if (hmsg_on()) hmsg_hud();
    }
    flush();
    if (dp) dp(0);

    for (i = 0; i < NRS; i++) ((PFN_uu)VT(dev)[D_SetRenderState])(dev, rs_ids[i], rs_old[i]);
    for (i = 0; i < 4; i++) ((PFN_uuu)VT(dev)[D_SetTSS])(dev, 0, ts_ids[i], ts_old[i]);
    ((PFN_uuu)VT(dev)[D_SetTSS])(dev, 1, 1, ts1c); ((PFN_uuu)VT(dev)[D_SetTSS])(dev, 1, 4, ts1a);
    ((PFN_upv)VT(dev)[D_SetTexture])(dev, 0, tex);
    if (tex) ((PFN_v)VT(tex)[D_Release])(tex);
    ((PFN_u)VT(dev)[D_SetPixelShader])(dev, ps);
    ((PFN_u)VT(dev)[D_SetVertexShader])(dev, vs);
    if (vpok) ((PFN_vp)VT(dev)[D_SetViewport])(dev, vpo);
    ((PFN_v)VT(dev)[D_EndScene])(dev);
}
static void game_size(void)   /* logical game resolution from the renderer */
{
    BYTE *r;
    if (!g_app || !rd(g_app + 8, 4) || !(r = (BYTE *)P32(g_app, 8)) || !rd(r + 0x514, 8)) return;
    if ((int)P32(r, 0x514) >= 320 && (int)P32(r, 0x518) >= 200) { g_gw = (int)P32(r, 0x514); g_gh = (int)P32(r, 0x518); }
}
static void poll_keys(void)
{
    int d;
    if (!fg_game()) { g_kd = 0; return; }
    d = (GetAsyncKeyState(cfg.key) & 0x8000) != 0;
    if (d && !g_kd) {
        if (g_es_single) g_es_show("scaleup", -1);   /* single mode: the menu key opens/closes the window */
        else if (!g_es_reg) logw("Menue-Taste: embersight.dll fehlt, kein Menue");
    }
    g_kd = d;
    {   /* v0.13: spell set keys */
        static BYTE kd[NSET]; int k;
        for (k = 0; k < NSET; k++) {
            int dn = g_setkey[k] > 0 && (GetAsyncKeyState(g_setkey[k]) & 0x8000) != 0;
            if (dn && !kd[k] && g_U && !cfg.visible && !g_om && g_capture < 0 && !g_capblock) g_req_set = k + 1;
            kd[k] = (BYTE)dn;
        }
    }
}
static void do_requests(void)   /* call game functions outside of Begin/EndScene */
{
    DWORD now = GetTickCount(); static DWORD vt;
    bty_pay();
    /* v0.13 */
    if (!in_world()) { g_nct = 0; g_nel = 0; g_ctt = 0; g_tn.e = 0; g_lh.e = 0; }
    else {
        static DWORD tt; if (cfg.tname && now - tt >= 150) { tt = now; tn_tick(); }   /* v0.14 */
        if ((cmp_on() || (cfg.visible && cfg.tab == 8)) && (!g_ctt || now - g_ctt >= 1000)) { g_ctt = now ? now : 1; cmp_scan(); }
        if (g_nel && now - vt >= 250) { vt = now; el_vis(); }
    }
    as_tick();
    set_tick();
    if (g_req_spt) sp_text();
    if (g_req_inv && g_netlock) { g_req_inv = 0; scpy(g_msg, TR("IM NETZSPIEL GESPERRT", "LOCKED IN A NETWORK GAME")); g_msgt = 180; }
    if (g_req_inv) {
        int k = g_req_inv - 1, r = (find_player(), inv_start(k)); static const char *const iz[2][3] = { { "KLEINE", "MITTLERE", "GROSSE" }, { "SMALL", "MEDIUM", "BIG" } };
        g_req_inv = 0;
        if (r < 0) scpy(g_msg, TR("INVASION NICHT MOEGLICH", "INVASION NOT POSSIBLE"));
        else if (r) wsprintfA(g_msg, TR("%s INVASION GESTARTET", "%s INVASION STARTED"), iz[g_en][k]);
        else wsprintfA(g_msg, TR("%s INVASION (NACHBARN OHNE LAIRS?)", "%s INVASION (NEIGHBOURS WITHOUT LAIRS?)"), iz[g_en][k]);
        g_msgt = 180;
    }
}

/* ======================================================================= */
/* D3D chain                                                                 */
/* ======================================================================= */
typedef HRESULT (WINAPI *PFN_Present)(void*, const void*, const void*, HWND, const void*);
typedef HRESULT (WINAPI *PFN_CreateDevice)(void*, UINT, DWORD, HWND, DWORD, void*, void**);
typedef void *(WINAPI *PFN_Create8)(UINT);
static PFN_Present o_Present; static void **g_devvt;
static PFN_CreateDevice o_CreateDevice; static void **g_d3dvt;
static PFN_Create8 o_Create8;

static HRESULT WINAPI hk_Present(void *dev, const void *a, const void *b, HWND w, const void *r)
{
    static int first = 1;
    if (first) { first = 0; logw("Present-Hook aktiv"); }
    find_player();
    net_tick();
    tick();
    game_size();
    poll_keys();
    km_capture_poll(); if (g_capblock > 0) g_capblock--;
    es_poll();
    if (g_U && (buff_pv() || (!gfx_hud_hidden() && ((cfg.buff && buff_active()) || bty_hud_on() || cmp_on() || (g_nel && cfg.elmark) || tn_on() || hmsg_on())))) draw_overlay(dev);
    do_requests();
    return o_Present(dev, a, b, w, r);
}
static HRESULT WINAPI hk_CreateDevice(void *d3d, UINT ad, DWORD type, HWND wnd, DWORD flags, void *pp, void **out)
{
    HRESULT hr; char buf[96];
    /* remove our own Present hook first so that a predecessor does not chain onto us */
    if (g_devvt && g_devvt[15] == (void *)hk_Present && o_Present) set_slot(&g_devvt[15], (void *)o_Present);
    hr = o_CreateDevice(d3d, ad, type, wnd, flags, pp, out);
    if (hr >= 0 && out && *out) {
        void *old;
        g_devvt = VT(*out);
        if ((old = hook_slot(g_devvt, 15, (void *)hk_Present))) o_Present = (PFN_Present)old;
    }
    wsprintfA(buf, "CreateDevice hr=0x%08X", hr); logw(buf);
    return hr;
}
static void *WINAPI my_Create8(UINT sdk)
{
    void *d3d, *old;
    if (g_d3dvt && g_d3dvt[15] == (void *)hk_CreateDevice && o_CreateDevice) set_slot(&g_d3dvt[15], (void *)o_CreateDevice);
    d3d = o_Create8(sdk);
    if (d3d) {
        g_d3dvt = VT(d3d);
        if ((old = hook_slot(g_d3dvt, 15, (void *)hk_CreateDevice))) { o_CreateDevice = (PFN_CreateDevice)old; logw("CreateDevice-Hook aktiv"); }
    }
    return d3d;
}
#define IAT_D3DCREATE8 0x61B334
static void hook_iat(void)
{
    void **slot = (void **)IAT_D3DCREATE8; char buf[96];
    if (!rd(slot, 4)) { logw("FEHLER: IAT nicht lesbar"); return; }
    wsprintfA(buf, "IAT Direct3DCreate8 = 0x%08X", (DWORD)*slot); logw(buf);
    if ((DWORD)*slot < 0x00300000) { logw("FEHLER: IAT noch nicht aufgeloest"); return; }
    o_Create8 = (PFN_Create8)*slot;
    set_slot(slot, (void *)my_Create8);
}

static void install(void)
{
    BYTE *p = (BYTE *)0x518DE6;
    hook_iat();
    if (GetModuleHandleA("roar.dll")) logw("roar.dll geladen: gemeinsame Stellen 0x41619C/0x43CA9D werden verkettet (ab Trainer v0.79)");   /* v0.03: no passive mode any more */
    g_hk[HK_KEYS] = hook_iat_di();
    g_hk[HK_SOUL] = patch_call(0x41619C, 0x513350, (void *)hk_addenergy, &g_soul_next, "Seelen-Statistik");
    g_hk[HK_AIM] = patch_call(0x42BDC5, 0x42BAA0, (void *)hk_pick, 0, "Auto-Ziel-Hook");
    g_hk[HK_DMG] = patch_call(0x43CA9D, 0x4221F0, (void *)hk_udmg, &g_udmg_next, "Schaden-Hook");
    g_hk[HK_XP] = patch_call(0x4463F8, 0x43D000, (void *)hk_killxp, 0, "XP-Hook");
    g_hk[HK_KILL] = patch_kills();
    g_hk[HK_LAIR] = p[0] == 0x74 && p[1] == 0x1C;   /* switched in lair_tick (74 <-> EB) */
    logw(g_hk[HK_LAIR] ? "Lair-Stadtsperre 0x518DE6 bereit" : "Lair-Stadtsperre 0x518DE6: Byte passt nicht - Funktion aus");
}

BOOL WINAPI DllMain(HMODULE h, DWORD reason, void *r)
{
    (void)r;
    if (reason == 1) { g_self = h; init_paths(); install(); }
    return 1;
}
