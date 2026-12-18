// d2tzwp - fioletowe waypointy aktywnej Terror Zone (jak w D2R).
// Dziala tak: podmienia w D2Client.dll wpis importu D2Win#10076 (DrawText). Gdy gra rysuje tekst rowny nazwie
// waypointu nalezacego do aktywnej grupy TZ, rysuje go na fioletowo (ÿc;). Stan strefy czyta z qol.dll.
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <wchar.h>

static const DWORD OFF_INGAME = 0xF79E0;
static const DWORD OFF_GETNAME = 0x18250;   // D2Client: wchar_t* (esi = id lokacji) -> nazwa lokacji
static const WORD  ORD_DRAWTEXT = 10076;
static const DWORD Q_CHECK = 0x6426, Q_BONUS = 0x58018;
static const DWORD Q_ZONE = 0x58004, Q_AREAS = 0x580DC, Q_IDS = 0x580E0, Q_INV = 0x58360;
static const DWORD Q_START = 0x58600, Q_ANNOUNCED = 0x58050;
static const DWORD Q_PAIRS = 0x4D152;       // 84 par (short lokacja, short waypoint)

typedef void (__fastcall *DrawTextFn)(const wchar_t*, int, int, DWORD, DWORD);

static FILE* g_log; static int g_logging;
static void Log(const char* fmt, ...) {
    if (!g_log) return;
    va_list a; va_start(a, fmt); vfprintf(g_log, fmt, a); va_end(a);
    fputc('\n', g_log); fflush(g_log);
}
static char g_dir[MAX_PATH];
static BYTE *g_client, *g_qol;
static DrawTextFn g_orig;
static volatile LONG g_dead;
static int g_nearest = 1;                // 1 = tylko dla grup bez wlasnego waypointu: najblizszy waypoint
static int g_color = 11;                 // 11 = fioletowy
static const int WP[] = {1,3,4,5,6,27,29,32,35,40,42,48,57,43,44,52,74,46,75,76,77,78,79,80,81,83,101,103,106,107,109,111,112,113,115,123,117,118,129};
static bool IsWp(int a) { for (int i = 0; i < (int)(sizeof WP / sizeof WP[0]); i++) if (WP[i] == a) return true; return false; }

// aktualny zestaw nazw do podswietlenia
static wchar_t g_names[16][64]; static int g_nn; static int g_cacheZone = -2;

static const wchar_t* GetAreaName(int id) {
    const wchar_t* r = 0;
    BYTE* fn = g_client + OFF_GETNAME;
    __try {
        __asm {
            push esi
            mov esi, id
            call fn
            pop esi
            mov r, eax
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { r = 0; }
    return r;
}

static void AddWp(int wp) {
    if (g_nn >= 16) return;
    const wchar_t* n = GetAreaName(wp);
    if (!n || !n[0]) { Log("  waypoint %d: brak nazwy", wp); return; }
    for (int i = 0; i < g_nn; i++) if (!wcscmp(g_names[i], n)) return;
    int k = 0;
    for (; n[k] && k < 63; k++) g_names[g_nn][k] = n[k];
    g_names[g_nn][k] = 0;
    Log("  podswietlam waypoint %d \"%ls\"", wp, g_names[g_nn]);
    g_nn++;
}

static void Rebuild(int zone) {
    g_nn = 0; g_cacheZone = zone;
    if (zone < 0) { Log("brak strefy"); return; }
    int count = *(int*)(g_qol + Q_AREAS);
    int* ids = (int*)(g_qol + Q_IDS); int* inv = (int*)(g_qol + Q_INV);
    short* pairs = (short*)(g_qol + Q_PAIRS);
    Log("strefa: indeks %d, grupa %d", zone, inv[zone]);
    // 1) waypointy bedace lokacjami tej grupy; 2) opcjonalnie (nearest_waypoint=1) najblizszy waypoint gdy grupa zadnego nie ma
    bool any = false;
    for (int a = 0; a < count; a++) {
        if (inv[a] != inv[zone]) continue;
        int id = ids[a];
        Log(" lokacja grupy: %d", id);
        if (IsWp(id)) { AddWp(id); any = true; }
    }
    if (!any && g_nearest) {
        // grupa nie ma zadnego waypointu: najblizszy waypoint z tabeli qol (lancuch lokacja -> lokacja -> waypoint), + 2 reczne wpisy
        for (int a = 0; a < count; a++) {
            if (inv[a] != inv[zone]) continue;
            int cur = ids[a];
            for (int step = 0; step < 5; step++) {
                if (IsWp(cur)) { AddWp(cur); break; }
                int nxt = -1;
                // reczne wpisy (maja pierwszenstwo): Blood Moor, Den of Evil, Moo Moo Farm -> Rogue Encampment; Outer Steppes i Plains of Despair -> Pandemonium Fortress;
                // Chaos Sanctuary -> River of Flame; Arreat Summit -> Ancients' Way
                static const short OVR[][2] = {{2,1},{8,1},{39,1},{104,103},{105,103},{108,107},{120,118}};
                for (int o = 0; o < 7; o++) if (OVR[o][0] == cur) { nxt = OVR[o][1]; break; }
                if (nxt < 0) for (int p = 0; p < 84; p++) if (pairs[p * 2] == cur) { nxt = pairs[p * 2 + 1]; break; }
                if (nxt < 0 || nxt == cur) break;
                cur = nxt;
            }
        }
    }
}

static bool Active() {
    if (*(DWORD*)(g_client + OFF_INGAME) != 1) return false;
    int zone = *(int*)(g_qol + Q_ZONE), count = *(int*)(g_qol + Q_AREAS);
    DWORD sLo = *(DWORD*)(g_qol + Q_START), sHi = *(DWORD*)(g_qol + Q_START + 4);
    DWORD aLo = *(DWORD*)(g_qol + Q_ANNOUNCED), aHi = *(DWORD*)(g_qol + Q_ANNOUNCED + 4);
    if (!(zone >= 0 && zone < count && count <= 160 && sLo == aLo && sHi == aHi)) { g_cacheZone = -2; g_nn = 0; return false; }
    if (zone != g_cacheZone) Rebuild(zone);
    return g_nn > 0;
}

static void __fastcall Hook(const wchar_t* t, int x, int y, DWORD color, DWORD unk) {
    if (!g_dead && t) {
        __try {
            if (Active()) {
                const wchar_t* p = t;
                while (p[0] == 0xFF && p[1] == L'c' && p[2]) p += 3;     // pomin kody koloru ÿcX
                for (int i = 0; i < g_nn; i++) {
                    if (!wcscmp(p, g_names[i])) {
                        wchar_t buf[80]; buf[0] = 0xFF; buf[1] = L'c'; buf[2] = L';';
                        int k = 0; for (; p[k] && k < 70; k++) buf[3 + k] = p[k];
                        buf[3 + k] = 0;
                        static int n; if (n++ < 40) Log("fiolet: \"%ls\" kolor=%lu x=%d y=%d", p, (unsigned long)color, x, y);
                        g_orig(buf, x, y, (DWORD)g_color, unk);
                        return;
                    }
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) { g_dead = 1; }
    }
    g_orig(t, x, y, color, unk);
}

static DWORD* FindImportSlot(BYTE* mod, const char* dll, WORD ordinal) {
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)mod;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(mod + dos->e_lfanew);
    DWORD rva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!rva) return 0;
    for (IMAGE_IMPORT_DESCRIPTOR* d = (IMAGE_IMPORT_DESCRIPTOR*)(mod + rva); d->Name; d++) {
        if (_stricmp((const char*)(mod + d->Name), dll) != 0) continue;
        DWORD* oft = (DWORD*)(mod + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        DWORD* ft  = (DWORD*)(mod + d->FirstThunk);
        for (int k = 0; oft[k]; k++)
            if ((oft[k] & 0x80000000u) && (oft[k] & 0xFFFF) == ordinal) return &ft[k];
    }
    return 0;
}

static DWORD WINAPI Worker(LPVOID) {
    char ini[MAX_PATH]; wsprintfA(ini, "%sd2tzwp.ini", g_dir);
    int enabled = GetPrivateProfileIntA("waypoints", "enabled", 1, ini);
    g_logging = GetPrivateProfileIntA("waypoints", "logging", 1, ini);
    g_nearest = GetPrivateProfileIntA("waypoints", "nearest_waypoint", 1, ini);
    g_color = GetPrivateProfileIntA("waypoints", "color", 11, ini);
    if (g_logging) { char lp[MAX_PATH]; wsprintfA(lp, "%sd2tzwp.log", g_dir); g_log = fopen(lp, "w"); }
    Log("d2tzwp start enabled=%d color=%d", enabled, g_color);
    if (!enabled) return 0;
    HMODULE client = 0, win = 0, qol = 0;
    for (int i = 0; i < 1200 && !(client = GetModuleHandleA("D2Client.dll")); i++) Sleep(100);
    for (int i = 0; i < 1200 && !(win = GetModuleHandleA("D2Win.dll")); i++) Sleep(100);
    for (int i = 0; i < 1200 && !(qol = GetModuleHandleA("qol.dll")); i++) Sleep(100);
    if (!client || !win || !qol) { Log("brak modulu"); return 0; }
    g_client = (BYTE*)client; g_qol = (BYTE*)qol;
    bool ok = false;
    __try {
        IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)g_client;
        IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(g_client + dos->e_lfanew);
        ok = nt->FileHeader.TimeDateStamp == 0x4E9DE60A;
    } __except (EXCEPTION_EXECUTE_HANDLER) { ok = false; }
    if (!ok) { Log("D2Client to nie 1.13d"); return 0; }
    ok = false;
    __try {
        ok = g_qol[Q_CHECK] == 0x8B && g_qol[Q_CHECK + 1] == 0x35 &&
             *(DWORD*)(g_qol + Q_CHECK + 2) == (DWORD)(g_qol + Q_BONUS);
    } __except (EXCEPTION_EXECUTE_HANDLER) { ok = false; }
    if (!ok) { Log("qol.dll to nie ta wersja"); return 0; }
    Log("wersje OK; czekam na wejscie do gry");
    for (;;) {
        DWORD ig = 0;
        __try { ig = *(DWORD*)(g_client + OFF_INGAME); } __except (EXCEPTION_EXECUTE_HANDLER) { ig = 0; }
        if (ig == 1) break;
        Sleep(500);
    }
    DWORD* slot = FindImportSlot(g_client, "D2Win.dll", ORD_DRAWTEXT);
    if (!slot) { Log("nie znaleziono importu D2Win#%d", ORD_DRAWTEXT); return 0; }
    DWORD oldProt;
    if (!VirtualProtect(slot, 4, PAGE_READWRITE, &oldProt)) { Log("VirtualProtect fail"); return 0; }
    g_orig = (DrawTextFn)(ULONG_PTR)*slot;
    *slot = (DWORD)(ULONG_PTR)&Hook;
    VirtualProtect(slot, 4, oldProt, &oldProt);
    Log("hak zalozony: slot %p, oryginal %p", slot, g_orig);
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        GetModuleFileNameA(h, g_dir, MAX_PATH);
        char* s = strrchr(g_dir, '\\'); if (s) s[1] = 0;
        CreateThread(0, 0, Worker, 0, 0, 0);
    }
    return TRUE;
}
