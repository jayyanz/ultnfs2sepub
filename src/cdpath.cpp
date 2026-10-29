// Data folders read from the game folder instead of the CD (with the CD check removal; replaces
// editing INSTALL.WIN by hand).
//
// INSTALL.WIN lists the game's data folders, ".\GameData\..." for a folder installed in the game
// folder or "D:\GameData\..." (the CD drive) for one left on the disc. After the game reads the
// file (into a table of line pointers at INST_TABLE; lines 2 onwards are folder paths), folder
// paths on a drive ("X:\...") are changed in memory to
// ".\...", the form the game already uses for installed folders, when the user has copied that folder
// from the disc into the game folder (rules at ult_cd_fix_paths). INSTALL.WIN itself is not changed.
// A folder not copied keeps its CD path, so a normal install with the disc in is unchanged.
#include "common.h"
#include "game.h"

#define INST_TABLE 0x511234u
#define INST_LINES 40

// Files Windows (or another system) may create in any folder by itself; they never make a folder
// count as copied. Thumbs.db: thumbnail cache (Windows 98 with thumbnail view onwards, XP and
// later); desktop.ini: folder settings; .DS_Store: macOS, when the files were copied from a Mac.
// Hidden or system files are not counted either (Windows creates its own with those attributes).
static int ignored_file(const WIN32_FIND_DATAA &fd)
{
    if (fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) return 1;
    return !lstrcmpiA(fd.cFileName, "thumbs.db") || !lstrcmpiA(fd.cFileName, "desktop.ini") ||
           !lstrcmpiA(fd.cFileName, ".DS_Store");
}

static int folder_has_file(const char *dir)
{
    char pat[MAX_PATH];
    WIN32_FIND_DATAA fd;
    int n = lstrlenA(dir);
    if (n + 4 >= MAX_PATH) return 0;
    lstrcpyA(pat, dir);
    if (n && pat[n - 1] != '\\') lstrcatA(pat, "\\");
    lstrcatA(pat, "*.*");
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int found = 0;
    do {
        if (!ignored_file(fd)) { found = 1; break; }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return found;
}

static int g_cd_done;

// Returns the number of folder paths changed. A folder left on the disc is read from the game folder
//  - when the game folder's copy has a game file in it, or
//  - when the disc's copy has no game file: the folder is empty on the disc (three are:
//    Sim\AiCarDt\Work, Tracks\Speeds\Work, FeData\pc\audio), or there is no disc in the drive.
//    Nothing can be read from the CD for it either way, so the path points at the game folder
//    (whether or not the folder exists there) rather than at an empty CD drive.
// Looking at the CD drive with no disc in it would make Windows 9x ask "There is no disk in the
// drive"; SetErrorMode turns that into a plain failure while we look.
extern "C" int ult_cd_fix_paths(void)
{
    char local[MAX_PATH];
    int changed = 0, i;
    if (g_cd_done) return 0;
    if (!GAME_U32(INST_TABLE)) return 0;             // INSTALL.WIN not read yet
    g_cd_done = 1;
    UINT old_mode = SetErrorMode(SEM_FAILCRITICALERRORS);
    for (i = 2; i < INST_LINES; i++) {
        char *p = (char *)GAME_U32(INST_TABLE + 4 * i);
        if (!p) continue;
        char c = p[0];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) || p[1] != ':' || p[2] != '\\') continue;
        int n = lstrlenA(p);
        if (n + 2 >= MAX_PATH) continue;
        local[0] = '.';
        lstrcpyA(local + 1, p + 2);                  // "D:\GameData\..." -> ".\GameData\..."
        const char *why;
        if (folder_has_file(local)) why = "copied";
        else if (!folder_has_file(p)) why = "nothing on the disc for it, or no disc";
        else {
            ult_log("data folder %s: read from %c:", local, c);
            continue;
        }
        ult_log("data folder %s: read from the game folder instead of %c: (%s)", local, c, why);
        lstrcpyA(p, local);                          // one character shorter: fits in place
        changed++;
    }
    SetErrorMode(old_mode);
    ult_log("data folders: %d moved from the CD to the game folder", changed);
    return changed;
}

// Replaces the call that reads INSTALL.WIN: the original call, then the fix.
volatile u32 g_fn_inst_read = 0x4627f0u;
__asm__(
    ".intel_syntax noprefix\n"
    ".globl _ult_inst_read_entry\n"
    "_ult_inst_read_entry:\n"
    "    call dword ptr [_g_fn_inst_read]\n"
    "    pushad\n"
    "    call _ult_cd_fix_paths\n"
    "    popad\n"
    "    ret\n"
    ".att_syntax\n");
