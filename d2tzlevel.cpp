// d2tzlevel - poziom potworow w Terror Zone jak w D2R: poziom postaci + 2 (max 96), nigdy ponizej poziomu lokacji.
// Nic w kodzie gry ani w qol.dll nie jest lataane. DLL tylko co ~0,5 s ustawia trzy liczby w pamieci qol.dll,
// ktore qol.dll wczytal z qol.ini (level_bonus, hell_min_level, hell_max_level).
// Wzor w qol.dll:  poziom = max(baza + bonus, min) ograniczony do max, nie nizej niz baza.
// Tu: bonus = 0, min = min(poziom_postaci + 2, 96), max = 96.
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

static const DWORD OFF_GETPLAYER = 0x613C0;  // D2Client: UnitAny* __stdcall GetPlayer(void)
static const DWORD OFF_INGAME    = 0xF79E0;  // D2Client: DWORD, 1 = w grze
static const WORD  ORD_GETSTAT   = 10518;    // D2Common: int __stdcall GetUnitStat(UnitAny*, int stat, int layer)
static const int   STAT_LEVEL    = 12;
// qol.dll (ImageBase 0x10000000): zmienne ustawiane z qol.ini
static const DWORD QOL_RVA_BONUS = 0x58018;  // level_bonus
static const DWORD QOL_RVA_MIN   = 0x5801C;  // hell_min_level
static const DWORD QOL_RVA_MAX   = 0x58020;  // hell_max_level
static const DWORD QOL_RVA_CHECK = 0x6426;   // tu w qol.dll jest: 8B 35 <adres QOL_RVA_BONUS>

typedef void* (__stdcall *GetPlayerFn)(void);
typedef int   (__stdcall *GetStatFn)(void*, int, int);

static FILE* g_log;
static void Log(const char* fmt, ...) {
    if (!g_log) return;
    va_list a; va_start(a, fmt); vfprintf(g_log, fmt, a); va_end(a);
    fputc('\n', g_log); fflush(g_log);
}

static HMODULE g_self;
static char g_dir[MAX_PATH];

static DWORD WINAPI Worker(LPVOID) {
    char ini[MAX_PATH]; wsprintfA(ini, "%sd2tzlevel.ini", g_dir);
    int enabled = GetPrivateProfileIntA("tzlevel", "enabled", 1, ini);
    int offs    = GetPrivateProfileIntA("tzlevel", "level_offset", 2, ini);   // D2R: +2
    int cap     = GetPrivateProfileIntA("tzlevel", "level_cap", 96, ini);     // D2R: 96 w Hell
    int logging = GetPrivateProfileIntA("tzlevel", "logging", 0, ini);
    if (logging) { char lp[MAX_PATH]; wsprintfA(lp, "%sd2tzlevel.log", g_dir); g_log = fopen(lp, "w"); }
    Log("d2tzlevel start: enabled=%d offset=%d cap=%d", enabled, offs, cap);
    if (!enabled) return 0;
    if (cap < 1) cap = 1; if (cap > 110) cap = 110;

    HMODULE client = 0, common = 0, qol = 0;
    for (int i = 0; i < 1200 && !(client = GetModuleHandleA("D2Client.dll")); i++) Sleep(100);
    for (int i = 0; i < 1200 && !(common = GetModuleHandleA("D2Common.dll")); i++) Sleep(100);
    for (int i = 0; i < 1200 && !(qol = GetModuleHandleA("qol.dll")); i++) Sleep(100);
    if (!client || !common || !qol) { Log("brak modulu: client=%p common=%p qol=%p", client, common, qol); return 0; }

    BYTE* q = (BYTE*)qol;
    // sprawdz, ze to ta wersja qol.dll (adres zmiennej wpisany w instrukcji musi sie zgadzac)
    bool ok = false;
    __try {
        ok = q[QOL_RVA_CHECK] == 0x8B && q[QOL_RVA_CHECK + 1] == 0x35 &&
             *(DWORD*)(q + QOL_RVA_CHECK + 2) == (DWORD)(q + QOL_RVA_BONUS);
    } __except (EXCEPTION_EXECUTE_HANDLER) { ok = false; }
    if (!ok) { Log("qol.dll to nie ta wersja - nic nie robie"); return 0; }

    GetPlayerFn getPlayer = (GetPlayerFn)((BYTE*)client + OFF_GETPLAYER);
    GetStatFn getStat = (GetStatFn)GetProcAddress(common, (LPCSTR)(ULONG_PTR)ORD_GETSTAT);
    if (!getStat) { Log("brak D2Common #%d", ORD_GETSTAT); return 0; }
    volatile int* pBonus = (volatile int*)(q + QOL_RVA_BONUS);
    volatile int* pMin   = (volatile int*)(q + QOL_RVA_MIN);
    volatile int* pMax   = (volatile int*)(q + QOL_RVA_MAX);
    Log("qol.dll=%p, domyslnie z ini: bonus=%d min=%d max=%d", q, *pBonus, *pMin, *pMax);

    int lastLvl = -1;
    for (;;) {
        Sleep(500);
        int lvl = 0;
        __try {
            if (*(DWORD*)((BYTE*)client + OFF_INGAME) == 1) {
                void* me = getPlayer();
                if (me) lvl = getStat(me, STAT_LEVEL, 0);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) { lvl = 0; }
        if (lvl < 1 || lvl > 99) continue;
        if (lvl == lastLvl && *pBonus == 0 && *pMax == cap) continue;
        int target = lvl + offs; if (target > cap) target = cap;
        *pBonus = 0; *pMin = target; *pMax = cap;
        if (lvl != lastLvl) Log("poziom postaci %d -> TZ min=%d max=%d bonus=0", lvl, target, cap);
        lastLvl = lvl;
    }
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = h; DisableThreadLibraryCalls(h);
        GetModuleFileNameA(h, g_dir, MAX_PATH);
        char* s = strrchr(g_dir, '\\'); if (s) s[1] = 0;
        CreateThread(0, 0, Worker, 0, 0, 0);
    }
    return TRUE;
}
