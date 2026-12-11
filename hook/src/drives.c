// The game keeps its data on F: and G: (the cabinet's data partitions). On Windows Arcade GDX maps
// them with subst; when a letter is already taken on the PC, it passes the folder in the environment
// (MKDX_DRIVE_F / MKDX_DRIVE_G) and the loader sends the game's paths on that letter to the folder,
// for the game only. The PC's own drive is never touched.
#include "hook.h"
#include <string.h>
#include <wchar.h>

static char dir_a[2][MAX_PATH];        // [0] = F:, [1] = G:  (no trailing backslash)
static wchar_t dir_w[2][MAX_PATH];
static char vol_a[2][MAX_PATH];        // volume root of each folder (for root-only APIs)
static wchar_t vol_w[2][MAX_PATH];
static int active;

static int slot_a(const char *p) {
    if (!active || !p) return -1;
    if (!strncmp(p, "\\\\?\\", 4) || !strncmp(p, "\\\\.\\", 4)) p += 4;
    int s = (p[0] == 'F' || p[0] == 'f') ? 0 : (p[0] == 'G' || p[0] == 'g') ? 1 : -1;
    if (s < 0 || p[1] != ':' || !dir_a[s][0]) return -1;
    return s;
}
static int slot_w(const wchar_t *p) {
    if (!active || !p) return -1;
    if (!wcsncmp(p, L"\\\\?\\", 4) || !wcsncmp(p, L"\\\\.\\", 4)) p += 4;
    int s = (p[0] == L'F' || p[0] == L'f') ? 0 : (p[0] == L'G' || p[0] == L'g') ? 1 : -1;
    if (s < 0 || p[1] != L':' || !dir_w[s][0]) return -1;
    return s;
}
// "F:\system\a.dat" -> "<folder>\system\a.dat"; "F:" and "F:\" -> "<folder>\". Other paths unchanged.
const char *drive_path_a(const char *p, char *buf, size_t n) {
    int s = slot_a(p);
    if (s < 0) return p;
    const char *rest = strchr(p, ':') + 1;
    snprintf(buf, n, "%s%s%s", dir_a[s], (*rest == '\\' || *rest == '/') ? "" : "\\", rest);
    return buf;
}
const wchar_t *drive_path_w(const wchar_t *p, wchar_t *buf, size_t n) {
    int s = slot_w(p);
    if (s < 0) return p;
    const wchar_t *rest = wcschr(p, L':') + 1;
    _snwprintf(buf, n, L"%ls%ls%ls", dir_w[s], (*rest == L'\\' || *rest == L'/') ? L"" : L"\\", rest);
    buf[n - 1] = 0;
    return buf;
}

#define PA(x) char b_##x[MAX_PATH * 2]; x = drive_path_a(x, b_##x, sizeof b_##x)
#define PW(x) wchar_t b_##x[MAX_PATH * 2]; x = drive_path_w(x, b_##x, MAX_PATH * 2)
// one path argument first
static HANDLE (WINAPI *o_CreateFileA)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static HANDLE WINAPI h_CreateFileA(LPCSTR a, DWORD b, DWORD c, LPSECURITY_ATTRIBUTES d, DWORD e, DWORD f, HANDLE g) {
    PA(a); return o_CreateFileA(a, b, c, d, e, f, g); }
static HANDLE (WINAPI *o_CreateFileW)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static HANDLE WINAPI h_CreateFileW(LPCWSTR a, DWORD b, DWORD c, LPSECURITY_ATTRIBUTES d, DWORD e, DWORD f, HANDLE g) {
    PW(a); return o_CreateFileW(a, b, c, d, e, f, g); }
static BOOL (WINAPI *o_CreateDirectoryA)(LPCSTR, LPSECURITY_ATTRIBUTES);
static BOOL WINAPI h_CreateDirectoryA(LPCSTR a, LPSECURITY_ATTRIBUTES b) { PA(a); return o_CreateDirectoryA(a, b); }
static BOOL (WINAPI *o_CreateDirectoryW)(LPCWSTR, LPSECURITY_ATTRIBUTES);
static BOOL WINAPI h_CreateDirectoryW(LPCWSTR a, LPSECURITY_ATTRIBUTES b) { PW(a); return o_CreateDirectoryW(a, b); }
static BOOL (WINAPI *o_RemoveDirectoryA)(LPCSTR);
static BOOL WINAPI h_RemoveDirectoryA(LPCSTR a) { PA(a); return o_RemoveDirectoryA(a); }
static BOOL (WINAPI *o_RemoveDirectoryW)(LPCWSTR);
static BOOL WINAPI h_RemoveDirectoryW(LPCWSTR a) { PW(a); return o_RemoveDirectoryW(a); }
static BOOL (WINAPI *o_DeleteFileA)(LPCSTR);
static BOOL WINAPI h_DeleteFileA(LPCSTR a) { PA(a); return o_DeleteFileA(a); }
static BOOL (WINAPI *o_DeleteFileW)(LPCWSTR);
static BOOL WINAPI h_DeleteFileW(LPCWSTR a) { PW(a); return o_DeleteFileW(a); }
static DWORD (WINAPI *o_GetFileAttributesA)(LPCSTR);
static DWORD WINAPI h_GetFileAttributesA(LPCSTR a) { PA(a); return o_GetFileAttributesA(a); }
static DWORD (WINAPI *o_GetFileAttributesW)(LPCWSTR);
static DWORD WINAPI h_GetFileAttributesW(LPCWSTR a) { PW(a); return o_GetFileAttributesW(a); }
static BOOL (WINAPI *o_GetFileAttributesExA)(LPCSTR, GET_FILEEX_INFO_LEVELS, LPVOID);
static BOOL WINAPI h_GetFileAttributesExA(LPCSTR a, GET_FILEEX_INFO_LEVELS b, LPVOID c) { PA(a); return o_GetFileAttributesExA(a, b, c); }
static BOOL (WINAPI *o_GetFileAttributesExW)(LPCWSTR, GET_FILEEX_INFO_LEVELS, LPVOID);
static BOOL WINAPI h_GetFileAttributesExW(LPCWSTR a, GET_FILEEX_INFO_LEVELS b, LPVOID c) { PW(a); return o_GetFileAttributesExW(a, b, c); }
static BOOL (WINAPI *o_SetFileAttributesA)(LPCSTR, DWORD);
static BOOL WINAPI h_SetFileAttributesA(LPCSTR a, DWORD b) { PA(a); return o_SetFileAttributesA(a, b); }
static BOOL (WINAPI *o_SetFileAttributesW)(LPCWSTR, DWORD);
static BOOL WINAPI h_SetFileAttributesW(LPCWSTR a, DWORD b) { PW(a); return o_SetFileAttributesW(a, b); }
static HANDLE (WINAPI *o_FindFirstFileA)(LPCSTR, LPWIN32_FIND_DATAA);
static HANDLE WINAPI h_FindFirstFileA(LPCSTR a, LPWIN32_FIND_DATAA b) { PA(a); return o_FindFirstFileA(a, b); }
static HANDLE (WINAPI *o_FindFirstFileW)(LPCWSTR, LPWIN32_FIND_DATAW);
static HANDLE WINAPI h_FindFirstFileW(LPCWSTR a, LPWIN32_FIND_DATAW b) { PW(a); return o_FindFirstFileW(a, b); }
static HANDLE (WINAPI *o_FindFirstFileExA)(LPCSTR, FINDEX_INFO_LEVELS, LPVOID, FINDEX_SEARCH_OPS, LPVOID, DWORD);
static HANDLE WINAPI h_FindFirstFileExA(LPCSTR a, FINDEX_INFO_LEVELS b, LPVOID c, FINDEX_SEARCH_OPS d, LPVOID e, DWORD f) {
    PA(a); return o_FindFirstFileExA(a, b, c, d, e, f); }
static HANDLE (WINAPI *o_FindFirstFileExW)(LPCWSTR, FINDEX_INFO_LEVELS, LPVOID, FINDEX_SEARCH_OPS, LPVOID, DWORD);
static HANDLE WINAPI h_FindFirstFileExW(LPCWSTR a, FINDEX_INFO_LEVELS b, LPVOID c, FINDEX_SEARCH_OPS d, LPVOID e, DWORD f) {
    PW(a); return o_FindFirstFileExW(a, b, c, d, e, f); }
// two paths
static BOOL (WINAPI *o_MoveFileA)(LPCSTR, LPCSTR);
static BOOL WINAPI h_MoveFileA(LPCSTR a, LPCSTR b) { PA(a); PA(b); return o_MoveFileA(a, b); }
static BOOL (WINAPI *o_MoveFileW)(LPCWSTR, LPCWSTR);
static BOOL WINAPI h_MoveFileW(LPCWSTR a, LPCWSTR b) { PW(a); PW(b); return o_MoveFileW(a, b); }
static BOOL (WINAPI *o_MoveFileExA)(LPCSTR, LPCSTR, DWORD);
static BOOL WINAPI h_MoveFileExA(LPCSTR a, LPCSTR b, DWORD c) { PA(a); PA(b); return o_MoveFileExA(a, b, c); }
static BOOL (WINAPI *o_MoveFileExW)(LPCWSTR, LPCWSTR, DWORD);
static BOOL WINAPI h_MoveFileExW(LPCWSTR a, LPCWSTR b, DWORD c) { PW(a); PW(b); return o_MoveFileExW(a, b, c); }
static BOOL (WINAPI *o_CopyFileA)(LPCSTR, LPCSTR, BOOL);
static BOOL WINAPI h_CopyFileA(LPCSTR a, LPCSTR b, BOOL c) { PA(a); PA(b); return o_CopyFileA(a, b, c); }
static BOOL (WINAPI *o_CopyFileW)(LPCWSTR, LPCWSTR, BOOL);
static BOOL WINAPI h_CopyFileW(LPCWSTR a, LPCWSTR b, BOOL c) { PW(a); PW(b); return o_CopyFileW(a, b, c); }
static BOOL (WINAPI *o_ReplaceFileA)(LPCSTR, LPCSTR, LPCSTR, DWORD, LPVOID, LPVOID);
static BOOL WINAPI h_ReplaceFileA(LPCSTR a, LPCSTR b, LPCSTR c, DWORD d, LPVOID e, LPVOID f) {
    PA(a); PA(b); PA(c); return o_ReplaceFileA(a, b, c, d, e, f); }
static BOOL (WINAPI *o_ReplaceFileW)(LPCWSTR, LPCWSTR, LPCWSTR, DWORD, LPVOID, LPVOID);
static BOOL WINAPI h_ReplaceFileW(LPCWSTR a, LPCWSTR b, LPCWSTR c, DWORD d, LPVOID e, LPVOID f) {
    PW(a); PW(b); PW(c); return o_ReplaceFileW(a, b, c, d, e, f); }
// disk-level questions about the letter: answered for the folder's own disk
static BOOL (WINAPI *o_GetDiskFreeSpaceExA)(LPCSTR, PULARGE_INTEGER, PULARGE_INTEGER, PULARGE_INTEGER);
static BOOL WINAPI h_GetDiskFreeSpaceExA(LPCSTR a, PULARGE_INTEGER b, PULARGE_INTEGER c, PULARGE_INTEGER d) {
    PA(a); return o_GetDiskFreeSpaceExA(a, b, c, d); }
static BOOL (WINAPI *o_GetDiskFreeSpaceExW)(LPCWSTR, PULARGE_INTEGER, PULARGE_INTEGER, PULARGE_INTEGER);
static BOOL WINAPI h_GetDiskFreeSpaceExW(LPCWSTR a, PULARGE_INTEGER b, PULARGE_INTEGER c, PULARGE_INTEGER d) {
    PW(a); return o_GetDiskFreeSpaceExW(a, b, c, d); }
static BOOL (WINAPI *o_GetDiskFreeSpaceA)(LPCSTR, LPDWORD, LPDWORD, LPDWORD, LPDWORD);
static BOOL WINAPI h_GetDiskFreeSpaceA(LPCSTR a, LPDWORD b, LPDWORD c, LPDWORD d, LPDWORD e) {
    int s = slot_a(a); return o_GetDiskFreeSpaceA(s < 0 ? a : vol_a[s], b, c, d, e); }
static BOOL (WINAPI *o_GetDiskFreeSpaceW)(LPCWSTR, LPDWORD, LPDWORD, LPDWORD, LPDWORD);
static BOOL WINAPI h_GetDiskFreeSpaceW(LPCWSTR a, LPDWORD b, LPDWORD c, LPDWORD d, LPDWORD e) {
    int s = slot_w(a); return o_GetDiskFreeSpaceW(s < 0 ? a : vol_w[s], b, c, d, e); }
static UINT (WINAPI *o_GetDriveTypeA)(LPCSTR);
static UINT WINAPI h_GetDriveTypeA(LPCSTR a) { return slot_a(a) >= 0 ? DRIVE_FIXED : o_GetDriveTypeA(a); }
static UINT (WINAPI *o_GetDriveTypeW)(LPCWSTR);
static UINT WINAPI h_GetDriveTypeW(LPCWSTR a) { return slot_w(a) >= 0 ? DRIVE_FIXED : o_GetDriveTypeW(a); }
static BOOL (WINAPI *o_GetVolumeInformationA)(LPCSTR, LPSTR, DWORD, LPDWORD, LPDWORD, LPDWORD, LPSTR, DWORD);
static BOOL WINAPI h_GetVolumeInformationA(LPCSTR a, LPSTR b, DWORD c, LPDWORD d, LPDWORD e, LPDWORD f, LPSTR g, DWORD h) {
    int s = slot_a(a); return o_GetVolumeInformationA(s < 0 ? a : vol_a[s], b, c, d, e, f, g, h); }
static BOOL (WINAPI *o_GetVolumeInformationW)(LPCWSTR, LPWSTR, DWORD, LPDWORD, LPDWORD, LPDWORD, LPWSTR, DWORD);
static BOOL WINAPI h_GetVolumeInformationW(LPCWSTR a, LPWSTR b, DWORD c, LPDWORD d, LPDWORD e, LPDWORD f, LPWSTR g, DWORD h) {
    int s = slot_w(a); return o_GetVolumeInformationW(s < 0 ? a : vol_w[s], b, c, d, e, f, g, h); }
static DWORD (WINAPI *o_GetLogicalDrives)(void);
static DWORD WINAPI h_GetLogicalDrives(void) {
    DWORD m = o_GetLogicalDrives();
    if (dir_a[0][0]) m |= 1u << 5;
    if (dir_a[1][0]) m |= 1u << 6;
    return m;
}

// Hooks one module's imports (the exe and the C/C++ runtime it uses for fopen and friends).
// The exe's CreateFileA already goes through hook.c (serial ports), which calls drive_path_a.
static void hook_module(HMODULE m, int is_exe) {
#define D(fn) iat_hook_quiet(m, "KERNEL32.dll", #fn, (void*)h_##fn, (void**)&o_##fn)
    if (!is_exe) D(CreateFileA);
    D(CreateFileW); D(CreateDirectoryA); D(CreateDirectoryW); D(RemoveDirectoryA); D(RemoveDirectoryW);
    D(DeleteFileA); D(DeleteFileW); D(GetFileAttributesA); D(GetFileAttributesW);
    D(GetFileAttributesExA); D(GetFileAttributesExW); D(SetFileAttributesA); D(SetFileAttributesW);
    D(FindFirstFileA); D(FindFirstFileW); D(FindFirstFileExA); D(FindFirstFileExW);
    D(MoveFileA); D(MoveFileW); D(MoveFileExA); D(MoveFileExW); D(CopyFileA); D(CopyFileW);
    D(ReplaceFileA); D(ReplaceFileW);
    D(GetDiskFreeSpaceExA); D(GetDiskFreeSpaceExW); D(GetDiskFreeSpaceA); D(GetDiskFreeSpaceW);
    D(GetDriveTypeA); D(GetDriveTypeW); D(GetVolumeInformationA); D(GetVolumeInformationW);
    D(GetLogicalDrives);
#undef D
}

void drive_hooks(HMODULE exe) {
    static const char *env[2] = { "MKDX_DRIVE_F", "MKDX_DRIVE_G" };
    for (int s = 0; s < 2; s++) {
        char v[MAX_PATH];
        DWORD n = GetEnvironmentVariableA(env[s], v, sizeof v);
        if (!n || n >= sizeof v) continue;
        while (n > 3 && (v[n - 1] == '\\' || v[n - 1] == '/')) v[--n] = 0;
        CreateDirectoryA(v, NULL);
        strcpy(dir_a[s], v);
        MultiByteToWideChar(CP_ACP, 0, v, -1, dir_w[s], MAX_PATH);
        if (!GetVolumePathNameA(v, vol_a[s], MAX_PATH)) snprintf(vol_a[s], MAX_PATH, "%.3s", v);
        MultiByteToWideChar(CP_ACP, 0, vol_a[s], -1, vol_w[s], MAX_PATH);
        active = 1;
        hlog("unidade %c: do jogo -> %s", "FG"[s], v);
    }
    if (!active) return;
    hook_module(exe, 1);
    static const char *dlls[] = { "MSVCR100.dll", "MSVCP100.dll" };
    for (int i = 0; i < 2; i++) { HMODULE m = GetModuleHandleA(dlls[i]); if (m) hook_module(m, 0); }
}
