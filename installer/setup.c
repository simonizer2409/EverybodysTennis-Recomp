// Setup for Everybody's Tennis Recomp (German / English).
//
// The release contains no game code or data. This program takes the user's own disc image, decrypts the
// game program from it, translates it to C with tools/recomp.py (bundled Python) and compiles it on this PC
// with the bundled clang, then links it against the prebuilt runtime. Without a payload (Uninstall.exe =
// the bare setup program) it removes an installation.
//
// Command line:
//   Setup.exe [/lang=de|en] [/S /iso=<image> [/target=windows|android|both] [/dir=<folder>] [/apkdir=<folder>]
//             [/ps2iso=<image>] [/nodesktop] [/nostartmenu] [/importsave]]
//   Uninstall.exe [/S] [/keepsaves]
//
// For Android the translated code is compiled for arm64 and put into the app (base.apk, without game code)
// together with the memory image; the app is signed with a key that belongs to this user.
//
// Optional: with an image of the user's own PS2 disc of Everybody's Tennis (SCES-54535) tools/ps2 makes
// the data for Jun as an additional character (folder ps2 next to the program, assets/ps2 in the Android app).
#define COBJMACROS
#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include "disc.h"
#include "payload.h"

#if __has_include("version.h")  // written by tools\release.ps1
#include "version.h"
#define VERSION VERSION_STR
#else
#define VERSION "dev"
#endif
#define APP_NAME L"Everybody's Tennis Recomp"
#define APP_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\EverybodysTennisRecomp"
#define GAME_EXE L"EverybodysTennisRecomp.exe"
#define APK_NAME L"EverybodysTennis.apk"
#define DISC_ID "UCES01420"
// SHA-256 of the decrypted program of the European disc (the only version the recompilation fits)
#define ELF_SHA256 "c244d795c877bbe3090eac5dbd7904b57ecf1a4fe010f75493c74af0965c5fe6"

// ---------------------------------------------------------------- texts

enum {
    S_APP, S_BACK, S_NEXT, S_CANCEL, S_INSTALL, S_FINISH, S_CLOSE,
    S_WELCOME_T, S_WELCOME, S_LANG, S_DISCLAIMER,
    S_TARGET_T, S_TARGET, S_WIN, S_WIN_D, S_ANDROID, S_ANDROID_D,
    S_ISO_T, S_ISO, S_BROWSE, S_ISO_OK, S_CHD_OK, S_ISO_BAD_OPEN, S_ISO_BAD_ID, S_ISO_BAD_EBOOT, S_ISO_BAD_HASH, S_FILTER,
    S_PS2, S_PS2_OK, S_PS2_CHD, S_PS2_BAD, S_PS2_HAVE, S_PS2_FILTER, S_ST_PS2, S_ERR_PS2, S_ERR_PS2_ID,
    S_DIR_T, S_DIR, S_FREE, S_DESKTOP, S_STARTMENU, S_IMPORT, S_UPDATE, S_PICKDIR,
    S_APK_T, S_APK, S_APK_NOTE,
    S_PROG_T, S_PROG, S_ST_EXTRACT, S_ST_CHD, S_ST_DECRYPT, S_ST_RECOMP, S_ST_COMPILE, S_ST_LINK, S_ST_COPY, S_ST_FINISH, S_ST_APK_COMPILE, S_ST_APK,
    S_DONE_T, S_DONE, S_DONE_APK, S_PLAY, S_OPEN, S_FAIL_T, S_FAIL, S_CANCELLED, S_CONFIRM_CANCEL,
    S_ERR_SPACE, S_ERR_DIR, S_ERR_PAYLOAD, S_ERR_PROC, S_ERR_RUNNING, S_ERR_WRITE, S_ERR_ISO,
    S_UN_ASK, S_UN_KEEP, S_UN_DONE, S_UN_KEPT, S_UN_NOTFOUND,
    S_COUNT
};

static const wchar_t *g_text[S_COUNT][2] = {
    { L"Everybody's Tennis Recomp – Setup", L"Everybody's Tennis Recomp – Setup" },
    { L"< Zurück", L"< Back" },
    { L"Weiter >", L"Next >" },
    { L"Abbrechen", L"Cancel" },
    { L"Installieren", L"Install" },
    { L"Fertigstellen", L"Finish" },
    { L"Schließen", L"Close" },
    { L"Willkommen", L"Welcome" },
    { L"Dieses Setup richtet Everybody's Tennis (PSP) als eigenständiges Windows-Programm ein und erstellt auf Wunsch eine "
      L"Android-App – mit höherer Auflösung, Breitbild-Formaten, Controller-Unterstützung und einem Zwei-Spieler-Modus.\n\n"
      L"Du brauchst dafür ein Abbild deiner eigenen UMD (europäische Fassung, UCES01420) als .iso- oder .chd-Datei.\n\n"
      L"Das Setup enthält keine Spieldaten: Es entschlüsselt das Programm aus deinem Abbild und übersetzt es auf diesem PC. "
      L"Das dauert einige Minuten.",
      L"This setup turns Everybody's Tennis (PSP) into a standalone Windows program and, if you like, builds an Android app – "
      L"with higher resolutions, widescreen formats, controller support and a two-player mode.\n\n"
      L"You need an image of your own UMD (European version, UCES01420) as an .iso or .chd file.\n\n"
      L"The setup contains no game data: it decrypts the program from your image and translates it on this PC. "
      L"This takes a few minutes." },
    { L"Sprache / Language:", L"Sprache / Language:" },
    { L"Inoffizielles Fanprojekt, nicht mit Sony Interactive Entertainment verbunden. „Everybody's Tennis“ ist eine Marke von Sony Interactive Entertainment.",
      L"Unofficial fan project, not affiliated with Sony Interactive Entertainment. \"Everybody's Tennis\" is a trademark of Sony Interactive Entertainment." },
    { L"Windows oder Android?", L"Windows or Android?" },
    { L"Wofür soll das Spiel eingerichtet werden? Du kannst auch beides auswählen.", L"What should the game be set up for? You can also choose both." },
    { L"Windows – auf diesem PC installieren", L"Windows – install on this PC" },
    { L"Eigenständiges Programm für Windows 10 und 11.", L"Standalone program for Windows 10 and 11." },
    { L"Android – App (APK) für Handy oder Tablet erstellen", L"Android – build an app (APK) for a phone or tablet" },
    { L"Für Android 10 oder neuer, 64 Bit. Die fertige App und dein Spielabbild kopierst du danach auf das Gerät.",
      L"For Android 10 or newer, 64 bit. Afterwards you copy the finished app and your game image to the device." },
    { L"Dein Spiel", L"Your game" },
    { L"Wähle das Abbild deiner Everybody's Tennis-UMD (europäische Fassung, UCES01420). Unterstützt werden .iso- und .chd-Dateien.",
      L"Select the image of your Everybody's Tennis UMD (European version, UCES01420). Both .iso and .chd files work." },
    { L"Durchsuchen …", L"Browse …" },
    { L"✔ Everybody's Tennis (UCES01420) erkannt – das Spielprogramm ist in Ordnung.",
      L"✔ Everybody's Tennis (UCES01420) found – the game program checks out." },
    { L"✔ CHD-Abbild – es wird während der Installation entpackt und dann geprüft.",
      L"✔ CHD image – it is unpacked during the installation and checked then." },
    { L"✖ Die Datei lässt sich nicht als Spielabbild lesen.", L"✖ This file cannot be read as a game image." },
    { L"✖ Anderes Spiel oder andere Fassung (%hs). Benötigt wird Everybody's Tennis, europäische Fassung (UCES01420).",
      L"✖ A different game or version (%hs). This needs Everybody's Tennis, European version (UCES01420)." },
    { L"✖ Das Spielprogramm ließ sich nicht entschlüsseln (Fehler %d). Ist das Abbild vollständig?",
      L"✖ The game program could not be decrypted (error %d). Is the image complete?" },
    { L"✖ Das Spielprogramm weicht von der bekannten Fassung ab (verändertes oder beschädigtes Abbild).",
      L"✖ The game program differs from the known version (modified or damaged image)." },
    { L"Spielabbild (*.iso; *.chd)", L"Game image (*.iso; *.chd)" },
    { L"Optional: Jun aus der PS2-Fassung als zusätzlicher Charakter. Dafür brauchst du ein Abbild (.iso oder .chd) "
      L"deiner eigenen PS2-Disc von Everybody's Tennis (europäische Fassung, SCES-54535). Sonst leer lassen.",
      L"Optional: Jun from the PS2 version as an additional character. This needs an image (.iso or .chd) of your own "
      L"PS2 disc of Everybody's Tennis (European version, SCES-54535). Otherwise leave this empty." },
    { L"✔ PS2-Disc erkannt. Jun findest du in der Charakterauswahl mit L2 / R2 (Tastatur: Bild auf / Bild ab).",
      L"✔ PS2 disc found. In the character select, L2 / R2 (keyboard: Page Up / Page Down) lead to Jun." },
    { L"✔ CHD-Abbild – es wird während der Installation geprüft.", L"✔ CHD image – it is checked during the installation." },
    { L"✖ Das ist kein passendes PS2-Abbild (SCES-54535). Wähle ein anderes oder leere das Feld.",
      L"✖ This is not a matching PS2 image (SCES-54535). Choose another one or empty the field." },
    { L"Jun ist schon eingerichtet und bleibt erhalten.", L"Jun is already set up and is kept." },
    { L"PS2-Abbild (*.iso; *.chd)", L"PS2 image (*.iso; *.chd)" },
    { L"Bereite Jun aus der PS2-Fassung vor …", L"Preparing Jun from the PS2 version …" },
    { L"Jun ließ sich nicht aus dem PS2-Abbild erstellen. Ist das Abbild vollständig? Ohne PS2-Abbild lässt sich das Spiel trotzdem installieren.",
      L"Jun could not be made from the PS2 image. Is the image complete? The game can still be installed without it." },
    { L"Das PS2-Abbild ist ein anderes Spiel oder eine andere Fassung. Benötigt wird Everybody's Tennis, europäische Fassung (SCES-54535). Ohne PS2-Abbild lässt sich das Spiel trotzdem installieren.",
      L"The PS2 image is a different game or version. This needs Everybody's Tennis, European version (SCES-54535). The game can still be installed without it." },
    { L"Installationsort", L"Install location" },
    { L"Wohin soll das Spiel installiert werden? Benötigt werden etwa 1,7 GB (davon 1,4 GB für die Kopie deines Abbilds), "
      L"während der Installation vorübergehend etwa 0,6 GB mehr.",
      L"Where should the game be installed? It needs about 1.7 GB (1.4 GB of that for the copy of your image), "
      L"plus about 0.6 GB temporarily during the installation." },
    { L"Frei auf diesem Laufwerk: %.1f GB", L"Free on this drive: %.1f GB" },
    { L"Verknüpfung auf dem Desktop", L"Desktop shortcut" },
    { L"Eintrag im Startmenü", L"Start menu entry" },
    { L"Spielstand aus PPSSPP übernehmen (gefunden)", L"Import the save from PPSSPP (found)" },
    { L"Die vorhandene Installation wird aktualisiert. Spielstände und Einstellungen bleiben erhalten.",
      L"The existing installation will be updated. Saves and settings are kept." },
    { L"Installationsordner wählen", L"Choose the install folder" },
    { L"Ordner für die Android-App", L"Folder for the Android app" },
    { L"In welchem Ordner soll die fertige App (" APK_NAME L") gespeichert werden?", L"Which folder should the finished app (" APK_NAME L") be saved to?" },
    { L"Die fertige App enthält Teile deines Spiels – gib sie deshalb nicht weiter. "
      L"Dein Spielabbild (.iso oder .chd) kopierst du selbst auf das Handy.",
      L"The finished app contains parts of your game – so do not share it. "
      L"Copy your disc image (.iso or .chd) to the phone yourself." },
    { L"Installation läuft", L"Installing" },
    { L"Das Spiel wird jetzt auf diesem PC übersetzt. Je nach Rechner dauert das zwei bis zehn Minuten.",
      L"The game is now being translated on this PC. Depending on the computer this takes two to ten minutes." },
    { L"Entpacke die Werkzeuge …", L"Unpacking the tools …" },
    { L"Entpacke das CHD-Abbild (das kann einige Minuten dauern) …", L"Unpacking the CHD image (this can take a few minutes) …" },
    { L"Entschlüssele das Spielprogramm …", L"Decrypting the game program …" },
    { L"Übersetze den PSP-Code nach C …", L"Translating the PSP code to C …" },
    { L"Kompiliere – Teil %d von %d …", L"Compiling – part %d of %d …" },
    { L"Erstelle das Programm …", L"Linking the program …" },
    { L"Kopiere dein Spielabbild …", L"Copying your game image …" },
    { L"Richte Verknüpfungen ein …", L"Creating shortcuts …" },
    { L"Kompiliere für Android – Teil %d von %d …", L"Compiling for Android – part %d of %d …" },
    { L"Erstelle und signiere die Android-App …", L"Packing and signing the Android app …" },
    { L"Fertig", L"Done" },
    { L"Everybody's Tennis wurde installiert.\n\nIm Spiel öffnen Esc oder F1 die Einstellungen (Controller: Select + Start) – "
      L"dort findest du Auflösung, Bildformat, Sprache, Tastenbelegung und den Zwei-Spieler-Modus.",
      L"Everybody's Tennis has been installed.\n\nIn the game, Esc or F1 opens the settings (controller: Select + Start) – "
      L"with resolution, picture format, language, key bindings and the two-player mode." },
    { L"Die Android-App ist fertig: " APK_NAME L"\n"
      L"1. Kopiere die App und dein Spielabbild (.iso oder .chd) auf das Handy.\n"
      L"2. Tippe die App auf dem Handy in „Dateien“ an und erlaube die Installation.\n"
      L"3. Öffne die App und wähle dort dein Spielabbild.\n"
      L"Spätere Versionen von diesem PC lassen sich einfach darüber installieren.",
      L"The Android app is ready: " APK_NAME L"\n"
      L"1. Copy the app and your game image (.iso or .chd) to the phone.\n"
      L"2. Tap the app in \"Files\" on the phone and allow the installation.\n"
      L"3. Open the app and choose your game image there.\n"
      L"Later versions built on this PC simply install over it." },
    { L"Jetzt spielen", L"Play now" },
    { L"Ordner der Android-App öffnen", L"Open the folder of the Android app" },
    { L"Installation fehlgeschlagen", L"Installation failed" },
    { L"Fehler bei: %ls\n\n%ls\n\nEinzelheiten stehen im Protokoll:\n%ls", L"Failed at: %ls\n\n%ls\n\nDetails are in the log:\n%ls" },
    { L"Die Installation wurde abgebrochen.", L"The installation was cancelled." },
    { L"Installation abbrechen?", L"Cancel the installation?" },
    { L"Auf dem Ziellaufwerk ist nicht genug Platz frei (benötigt etwa %.1f GB).", L"There is not enough free space on the target drive (about %.1f GB needed)." },
    { L"Der Ordner kann nicht angelegt werden.", L"The folder cannot be created." },
    { L"Die Setup-Datei ist unvollständig. Bitte lade sie erneut herunter.", L"The setup file is incomplete. Please download it again." },
    { L"Ein Werkzeug ist fehlgeschlagen (Rückgabewert %d).", L"A tool failed (exit code %d)." },
    { L"Das Spiel läuft noch. Bitte beende es zuerst.", L"The game is still running. Please close it first." },
    { L"Eine Datei konnte nicht geschrieben werden.", L"A file could not be written." },
    { L"Das Spielabbild passt nicht.", L"The game image does not fit." },
    { L"Everybody's Tennis Recomp von diesem PC entfernen?", L"Remove Everybody's Tennis Recomp from this PC?" },
    { L"Spielstände und Einstellungen behalten?\n\nJa – behalten (für eine spätere Neuinstallation)\nNein – ebenfalls löschen",
      L"Keep saves and settings?\n\nYes – keep them (for a later reinstallation)\nNo – delete them too" },
    { L"Everybody's Tennis Recomp wurde entfernt.", L"Everybody's Tennis Recomp has been removed." },
    { L"\n\nDeine Spielstände und Einstellungen liegen weiterhin in:\n%ls", L"\n\nYour saves and settings are still in:\n%ls" },
    { L"Keine Installation gefunden.", L"No installation found." },
};

static int g_en;  // 0 German, 1 English
#define T(id) (g_text[id][g_en])

// ---------------------------------------------------------------- state

static wchar_t g_self[MAX_PATH], g_iso[MAX_PATH], g_dir[MAX_PATH], g_work[MAX_PATH], g_logpath[MAX_PATH];
static wchar_t g_ppsspp_save[MAX_PATH], g_ppsspp_fonts[MAX_PATH];
static wchar_t g_apkdir[MAX_PATH];
static int g_win = 1, g_android;  // what to make
static int g_desktop = 1, g_startmenu = 1, g_import = 0, g_silent, g_update;
static int g_iso_state;  // 0 nothing/bad, 1 valid ISO, 2 CHD (checked after unpacking)
static wchar_t g_ps2[MAX_PATH];  // image of the PS2 disc (optional: Jun)
static int g_ps2_ok;  // as check_ps2
static Pak g_pak;
static volatile LONG g_cancel;
static HWND g_wnd;
static HANDLE g_log = INVALID_HANDLE_VALUE;

static void logw(const wchar_t *fmt, ...) {
    wchar_t w[2048];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(w, 2047, fmt, ap);
    va_end(ap);
    w[2047] = 0;
    char u[4096];
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, u, sizeof(u) - 2, NULL, NULL);
    if (n <= 0) return;
    u[n - 1] = '\r'; u[n] = '\n';
    DWORD put;
    if (g_log != INVALID_HANDLE_VALUE) WriteFile(g_log, u, (DWORD)n + 1, &put, NULL);
}

static void open_log(void) {
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    swprintf(g_logpath, MAX_PATH, L"%lsEverybodysTennisRecomp-setup.log", tmp);
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };  // inherited by the tools so their output lands here too
    g_log = CreateFileW(g_logpath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    logw(L"Everybody's Tennis Recomp setup %hs", VERSION);
}

static int file_exists(const wchar_t *p) { DWORD a = GetFileAttributesW(p); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
static int dir_exists(const wchar_t *p) { DWORD a = GetFileAttributesW(p); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }

static void make_dirs(const wchar_t *dir) {
    wchar_t p[MAX_PATH];
    wcsncpy(p, dir, MAX_PATH - 1);
    p[MAX_PATH - 1] = 0;
    for (wchar_t *s = p + 3; *s; s++)
        if (*s == L'\\') { *s = 0; CreateDirectoryW(p, NULL); *s = L'\\'; }
    CreateDirectoryW(p, NULL);
}

static void delete_tree(const wchar_t *dir) {
    wchar_t from[MAX_PATH + 2] = { 0 };
    wcsncpy(from, dir, MAX_PATH - 1);
    SHFILEOPSTRUCTW op = { 0 };
    op.wFunc = FO_DELETE;
    op.pFrom = from;  // double zero terminated
    op.fFlags = FOF_NO_UI;
    SHFileOperationW(&op);
}

static int write_file(const wchar_t *path, const void *data, size_t n) {
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD put = 0;
    int ok = WriteFile(f, data, (DWORD)n, &put, NULL) && put == n;
    CloseHandle(f);
    return ok;
}

static void default_language(void) { g_en = PRIMARYLANGID(GetUserDefaultUILanguage()) != LANG_GERMAN; }

// ---------------------------------------------------------------- the disc image

static int has_ext(const wchar_t *p, const wchar_t *ext) {
    size_t n = wcslen(p), e = wcslen(ext);
    return n > e && !_wcsicmp(p + n - e, ext);
}

// checks the selected image; returns 1 valid ISO, 2 CHD (unverified), 0 bad (message in msg)
static int check_iso(const wchar_t *path, wchar_t *msg, int n, uint8_t **elf_out, uint32_t *elf_size) {
    msg[0] = 0;
    if (has_ext(path, L".chd")) {
        FILE *f = _wfopen(path, L"rb");
        char m[8] = { 0 };
        if (f) { fread(m, 1, 8, f); fclose(f); }
        if (memcmp(m, "MComprHD", 8)) { wcsncpy(msg, T(S_ISO_BAD_OPEN), n); return 0; }
        wcsncpy(msg, T(S_CHD_OK), n);
        return 2;
    }
    uint32_t sz = 0;
    uint8_t *sfo = iso_read_file(path, "PSP_GAME/PARAM.SFO", &sz);
    if (!sfo) { wcsncpy(msg, T(S_ISO_BAD_OPEN), n); return 0; }
    char id[32] = "?";
    sfo_disc_id(sfo, sz, id, sizeof(id));
    free(sfo);
    if (strcmp(id, DISC_ID)) { swprintf(msg, n, T(S_ISO_BAD_ID), id); return 0; }
    uint8_t *eb = iso_read_file(path, "PSP_GAME/SYSDIR/EBOOT.BIN", &sz);
    if (!eb) { wcsncpy(msg, T(S_ISO_BAD_OPEN), n); return 0; }
    int err = 0;
    uint32_t es = 0;
    uint8_t *elf = eboot_decrypt(eb, sz, &es, &err);
    free(eb);
    if (!elf) { swprintf(msg, n, T(S_ISO_BAD_EBOOT), err); return 0; }
    char h[65];
    sha256_hex(elf, es, h);
    if (strcmp(h, ELF_SHA256)) { logw(L"program sha256 %hs", h); free(elf); wcsncpy(msg, T(S_ISO_BAD_HASH), n); return 0; }
    if (elf_out) { *elf_out = elf; *elf_size = es; } else free(elf);
    wcsncpy(msg, T(S_ISO_OK), n);
    return 1;
}

// the European PS2 disc of Everybody's Tennis: SYSTEM.CNF names its program; 1 yes, 2 a CHD (jun_setup.py checks it), 0 no
static int check_ps2(const wchar_t *path) {
    if (has_ext(path, L".chd")) {
        FILE *f = _wfopen(path, L"rb");
        char m[8] = { 0 };
        if (f) { fread(m, 1, 8, f); fclose(f); }
        return memcmp(m, "MComprHD", 8) ? 0 : 2;
    }
    uint32_t n = 0;
    uint8_t *cnf = iso_read_file(path, "SYSTEM.CNF", &n);
    int ok = 0;
    for (uint32_t i = 0; cnf && i + 11 <= n && !ok; i++) ok = !memcmp(cnf + i, "SCES_545.35", 11);
    free(cnf);
    return ok;
}

// ---------------------------------------------------------------- icon and manifest of the game

static const char g_game_manifest[] =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
    "<assembly xmlns=\"urn:schemas-microsoft-com:asm.v1\" manifestVersion=\"1.0\">\n"
    "  <assemblyIdentity type=\"win32\" name=\"EverybodysTennisRecomp\" version=\"1.0.0.0\"/>\n"
    "  <trustInfo xmlns=\"urn:schemas-microsoft-com:asm.v3\"><security><requestedPrivileges>\n"
    "    <requestedExecutionLevel level=\"asInvoker\" uiAccess=\"false\"/>\n"
    "  </requestedPrivileges></security></trustInfo>\n"
    "  <application xmlns=\"urn:schemas-microsoft-com:asm.v3\"><windowsSettings>\n"
    "    <activeCodePage xmlns=\"http://schemas.microsoft.com/SMI/2019/WindowsSettings\">UTF-8</activeCodePage>\n"
    "  </windowsSettings></application>\n"
    "</assembly>\n";

// copies an icon picture of the setup; the group (a list of pictures) keeps its ids
static const void *own_resource(const wchar_t *type, int id, DWORD *n) {
    HRSRC r = FindResourceW(NULL, MAKEINTRESOURCEW(id), type);
    HGLOBAL g = r ? LoadResource(NULL, r) : NULL;
    *n = r ? SizeofResource(NULL, r) : 0;
    return g ? LockResource(g) : NULL;
}
// gives the compiled program the setup's icon and a manifest (UTF-8 paths)
static void add_resources(const wchar_t *exe) {
    HANDLE u = BeginUpdateResourceW(exe, FALSE);
    if (!u) { logw(L"BeginUpdateResource failed (%lu)", GetLastError()); return; }
    const WORD lang = MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL);
    UpdateResourceW(u, RT_MANIFEST, MAKEINTRESOURCEW(1), lang, (void *)g_game_manifest, sizeof(g_game_manifest) - 1);
    DWORD n, pn;
    const uint8_t *grp = own_resource((const wchar_t *)RT_GROUP_ICON, 1, &n);
    for (int i = 0; grp && i < grp[4] && 6 + i * 14 + 14 <= (int)n; i++) {
        int id = grp[6 + i * 14 + 12] | grp[6 + i * 14 + 13] << 8;
        const void *pic = own_resource((const wchar_t *)RT_ICON, id, &pn);
        if (pic) UpdateResourceW(u, RT_ICON, MAKEINTRESOURCEW(id), lang, (void *)pic, pn);
    }
    if (grp) UpdateResourceW(u, RT_GROUP_ICON, MAKEINTRESOURCEW(1), lang, (void *)grp, n);
    else logw(L"no icon");
    if (!EndUpdateResourceW(u, FALSE)) logw(L"EndUpdateResource failed (%lu)", GetLastError());
}

// ---------------------------------------------------------------- running the tools

static HANDLE g_child[64];

static HANDLE start_tool(const wchar_t *cmd, const wchar_t *cwd) {
    STARTUPINFOW si = { sizeof(si) };
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = si.hStdError = g_log;
    si.hStdInput = NULL;
    PROCESS_INFORMATION pi;
    wchar_t *c = _wcsdup(cmd);
    logw(L"> %ls", cmd);
    BOOL ok = CreateProcessW(NULL, c, NULL, NULL, TRUE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, NULL, cwd, &si, &pi);
    free(c);
    if (!ok) { logw(L"cannot start (%lu)", GetLastError()); return NULL; }
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

static int run_tool(const wchar_t *cmd, const wchar_t *cwd) {  // exit code, -1 if it could not start or was cancelled
    HANDLE p = start_tool(cmd, cwd);
    if (!p) return -1;
    g_child[0] = p;
    while (WaitForSingleObject(p, 200) == WAIT_TIMEOUT)
        if (g_cancel) { TerminateProcess(p, 1); WaitForSingleObject(p, 5000); CloseHandle(p); g_child[0] = NULL; return -1; }
    DWORD code = 1;
    GetExitCodeProcess(p, &code);
    CloseHandle(p);
    g_child[0] = NULL;
    if (code) logw(L"exit code %lu", code);
    return (int)code;
}

// ---------------------------------------------------------------- progress reporting

#define WM_PROGRESS (WM_APP + 1)
#define WM_STATUS (WM_APP + 2)
#define WM_DONE (WM_APP + 3)

static void progress(int pct) {
    if (g_wnd) PostMessageW(g_wnd, WM_PROGRESS, (WPARAM)pct, 0);
}
static void status(const wchar_t *fmt, ...) {
    wchar_t *s = malloc(512 * sizeof(wchar_t));
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(s, 511, fmt, ap);
    va_end(ap);
    s[511] = 0;
    logw(L"== %ls", s);
    if (g_silent) {
        DWORD put;
        char u[1024];
        int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, u, sizeof(u) - 2, NULL, NULL);
        if (n > 0) { u[n - 1] = '\n'; WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), u, (DWORD)n, &put, NULL); }
    }
    if (g_wnd) PostMessageW(g_wnd, WM_STATUS, 0, (LPARAM)s); else free(s);
}

static DWORD CALLBACK copy_progress(LARGE_INTEGER total, LARGE_INTEGER done, LARGE_INTEGER a, LARGE_INTEGER b, DWORD c, DWORD d,
                                    HANDLE e, HANDLE f, LPVOID g) {
    (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g;
    if (total.QuadPart) progress(93 + (int)(done.QuadPart * 5 / total.QuadPart));
    return g_cancel ? PROGRESS_CANCEL : PROGRESS_CONTINUE;
}

// ---------------------------------------------------------------- shortcuts and registry

static void make_shortcut(const wchar_t *lnk, const wchar_t *target, const wchar_t *dir) {
    IShellLinkW *sl = NULL;
    IPersistFile *pf = NULL;
    if (FAILED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&sl))) return;
    IShellLinkW_SetPath(sl, target);
    IShellLinkW_SetWorkingDirectory(sl, dir);
    IShellLinkW_SetIconLocation(sl, target, 0);
    IShellLinkW_SetDescription(sl, APP_NAME);
    if (SUCCEEDED(IShellLinkW_QueryInterface(sl, &IID_IPersistFile, (void **)&pf))) {
        if (FAILED(IPersistFile_Save(pf, lnk, TRUE))) logw(L"shortcut failed: %ls", lnk);
        IPersistFile_Release(pf);
    }
    IShellLinkW_Release(sl);
}

static void shortcut_path(const KNOWNFOLDERID *id, wchar_t *out) {
    PWSTR p = NULL;
    out[0] = 0;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, NULL, &p))) { swprintf(out, MAX_PATH, L"%ls\\%ls.lnk", p, APP_NAME); CoTaskMemFree(p); }
}

static void reg_str(HKEY k, const wchar_t *name, const wchar_t *v) {
    RegSetValueExW(k, name, 0, REG_SZ, (const BYTE *)v, (DWORD)((wcslen(v) + 1) * sizeof(wchar_t)));
}
static void reg_dword(HKEY k, const wchar_t *name, DWORD v) { RegSetValueExW(k, name, 0, REG_DWORD, (const BYTE *)&v, 4); }

static int installed_dir(wchar_t *out) {
    HKEY k;
    out[0] = 0;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, APP_KEY, 0, KEY_READ, &k)) return 0;
    DWORD n = MAX_PATH * sizeof(wchar_t), type;
    LONG r = RegQueryValueExW(k, L"InstallLocation", NULL, &type, (BYTE *)out, &n);
    RegCloseKey(k);
    return !r && out[0];
}

// ---------------------------------------------------------------- PPSSPP (optional: save import, firmware fonts)

static void find_ppsspp(void) {
    PWSTR docs = NULL;
    g_ppsspp_save[0] = g_ppsspp_fonts[0] = 0;
    if (SUCCEEDED(SHGetKnownFolderPath(&FOLDERID_Documents, 0, NULL, &docs))) {
        wchar_t pat[MAX_PATH];
        swprintf(pat, MAX_PATH, L"%ls\\PPSSPP\\PSP\\SAVEDATA\\" L"UCES01420*", docs);
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW(pat, &fd);
        if (h != INVALID_HANDLE_VALUE) { swprintf(g_ppsspp_save, MAX_PATH, L"%ls\\PPSSPP\\PSP\\SAVEDATA", docs); FindClose(h); }
        CoTaskMemFree(docs);
    }
    const wchar_t *fonts[] = { L"%ProgramFiles%\\PPSSPP\\assets\\flash0\\font", L"%ProgramFiles(x86)%\\PPSSPP\\assets\\flash0\\font",
                               L"%LOCALAPPDATA%\\Programs\\PPSSPP\\assets\\flash0\\font" };
    for (int i = 0; i < 3; i++) {
        wchar_t p[MAX_PATH], f[MAX_PATH];
        ExpandEnvironmentStringsW(fonts[i], p, MAX_PATH);
        swprintf(f, MAX_PATH, L"%ls\\ltn8.pgf", p);
        if (file_exists(f)) { wcsncpy(g_ppsspp_fonts, p, MAX_PATH); break; }
    }
}

static int g_copy_failed;
static void copy_matching(const wchar_t *from, const wchar_t *pattern, const wchar_t *to, int dirs, int overwrite) {
    wchar_t pat[MAX_PATH];
    swprintf(pat, MAX_PATH, L"%ls\\%ls", from, pattern);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    make_dirs(to);
    do {
        if (fd.cFileName[0] == L'.') continue;
        wchar_t s[MAX_PATH], d[MAX_PATH];
        swprintf(s, MAX_PATH, L"%ls\\%ls", from, fd.cFileName);
        swprintf(d, MAX_PATH, L"%ls\\%ls", to, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!dirs) continue;
            if (dir_exists(d) && !overwrite) { logw(L"kept existing %ls", d); continue; }
            copy_matching(s, L"*", d, 1, 1);
        } else if (!CopyFileW(s, d, !overwrite) && overwrite) { logw(L"cannot write %ls (%lu)", d, GetLastError()); g_copy_failed = 1; }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

// ---------------------------------------------------------------- the installation

static const wchar_t *g_fail_step;
static wchar_t g_fail_msg[512];

static int fail(const wchar_t *step, const wchar_t *msg) {
    g_fail_step = step;
    wcsncpy(g_fail_msg, msg, 511);
    logw(L"FAILED: %ls: %ls", step, msg);
    return 0;
}

// the tables of the game get other names: the runtime in libtennis.so looks them up in libgame.so
#define R_(n) L" -Dg_" L##n L"=game_" L##n
#define ANDROID_RENAME R_("imports") R_("num_imports") R_("functable") R_("functable_count") R_("mod_base") R_("mod_size") \
    R_("mod_entry") R_("mod_gp") R_("mod_text_start") R_("mod_text_end")

static int compile_all(int android, int from, int to) {
    wchar_t pat[MAX_PATH], objdir[MAX_PATH];
    swprintf(pat, MAX_PATH, L"%ls\\gen\\*.c", g_work);
    swprintf(objdir, MAX_PATH, L"%ls\\%ls", g_work, android ? L"aobj" : L"obj");
    CreateDirectoryW(objdir, NULL);
    wchar_t (*files)[64] = malloc(256 * sizeof(*files));
    int nf = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do if (nf < 256) wcsncpy(files[nf++], fd.cFileName, 63); while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (!nf) { free(files); return fail(T(S_ST_RECOMP), T(S_ERR_WRITE)); }
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    int jobs = (int)si.dwNumberOfProcessors;
    if (jobs < 1) jobs = 1;
    if (jobs > 32) jobs = 32;
    // each job needs up to ~1 GB for the big files: limit by memory
    MEMORYSTATUSEX ms = { sizeof(ms) };
    if (GlobalMemoryStatusEx(&ms)) {
        int bymem = (int)(ms.ullAvailPhys / (900ull << 20));
        if (bymem < 1) bymem = 1;
        if (jobs > bymem) jobs = bymem;
    }
    logw(L"compiling %d files with %d jobs", nf, jobs);
    int next = 0, done = 0, running = 0, ok = 1;
    HANDLE procs[32];
    while (ok && done < nf) {
        while (running < jobs && next < nf) {
            wchar_t cmd[2048], base[64];
            wcsncpy(base, files[next], 63);
            base[wcslen(base) - 2] = 0;
            if (android)
                swprintf(cmd, 2048,
                         L"\"%ls\\toolchain\\bin\\clang.exe\" --target=aarch64-linux-android29 --sysroot=android\\sysroot -c -O2 -std=gnu11 "
                         L"-fno-strict-aliasing -fPIC -ffunction-sections -w %ls -Isdk\\include -Igen gen\\%ls -o aobj\\%ls.o",
                         g_work, ANDROID_RENAME, files[next], base);
            else swprintf(cmd, 2048,
                     L"\"%ls\\toolchain\\bin\\clang.exe\" -c -O2 -std=c11 -fno-strict-aliasing -w -D_CRT_SECURE_NO_WARNINGS "
                     L"-D_USE_MATH_DEFINES -DWIN32_LEAN_AND_MEAN -I\"%ls\\sdk\\include\" -I\"%ls\\gen\" \"%ls\\gen\\%ls\" -o \"%ls\\%ls.o\"",
                     g_work, g_work, g_work, g_work, files[next], objdir, base);
            HANDLE p = start_tool(cmd, g_work);
            if (!p) { ok = 0; break; }
            procs[running++] = p;
            next++;
        }
        if (!ok || !running) break;
        DWORD r = WaitForMultipleObjects((DWORD)running, procs, FALSE, 250);
        if (g_cancel) { ok = 0; break; }
        if (r == WAIT_TIMEOUT) continue;
        int i = (int)(r - WAIT_OBJECT_0);
        if (i < 0 || i >= running) { ok = 0; break; }
        DWORD code = 1;
        GetExitCodeProcess(procs[i], &code);
        CloseHandle(procs[i]);
        procs[i] = procs[--running];
        if (code) {
            wchar_t m[128];
            swprintf(m, 128, T(S_ERR_PROC), (int)code);
            fail(T(S_ST_COMPILE), m);
            ok = 0;
            break;
        }
        done++;
        status(T(android ? S_ST_APK_COMPILE : S_ST_COMPILE), done < nf ? done + 1 : nf, nf);
        progress(from + done * (to - from) / nf);
    }
    for (int i = 0; i < running; i++) { TerminateProcess(procs[i], 1); WaitForSingleObject(procs[i], 5000); CloseHandle(procs[i]); }
    free(files);
    if (!ok && !g_fail_step) fail(T(S_ST_COMPILE), T(S_CANCELLED));
    return ok;
}

static int link_program(int android, const wchar_t *out) {
    size_t cap = 65536;
    wchar_t *cmd = malloc(cap * sizeof(wchar_t));
    int n;
    if (android)
        n = swprintf(cmd, cap, L"\"%ls\\toolchain\\bin\\ld.lld.exe\" -shared -m aarch64linux --eh-frame-hdr --hash-style=gnu -z max-page-size=16384 "
                     L"-z now -z relro -Bsymbolic -s --gc-sections -o \"%ls\" android\\lib\\crtbegin_so.o", g_work, out);
    else n = swprintf(cmd, cap, L"\"%ls\\toolchain\\bin\\clang.exe\" -mwindows -o \"%ls\"", g_work, out);
    wchar_t pat[MAX_PATH];
    swprintf(pat, MAX_PATH, L"%ls\\%ls\\*.o", g_work, android ? L"aobj" : L"obj");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do n += android ? swprintf(cmd + n, cap - (size_t)n, L" aobj\\%ls", fd.cFileName)
                           : swprintf(cmd + n, cap - (size_t)n, L" \"%ls\\obj\\%ls\"", g_work, fd.cFileName); while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (android)
        swprintf(cmd + n, cap - (size_t)n, L" android\\lib\\libtennis.so android\\lib\\libm.so android\\lib\\libdl.so android\\lib\\libc.so "
                 L"android\\lib\\libclang_rt.builtins-aarch64-android.a android\\lib\\crtend_so.o");
    else swprintf(cmd + n, cap - (size_t)n,
             L" \"%ls\\sdk\\lib\\libtennisrt.a\" -luser32 -lgdi32 -lwinmm -lmsimg32 -ldxguid -lsetupapi -lhid -lbcrypt -lgdiplus -lcomdlg32 "
             L"-Wl,--stack,16777216",
             g_work);
    int r = run_tool(cmd, g_work);
    free(cmd);
    if (r) {
        wchar_t m[128];
        swprintf(m, 128, T(S_ERR_PROC), r);
        return fail(T(S_ST_LINK), g_cancel ? T(S_CANCELLED) : m);
    }
    return 1;
}

// the Android app: base.apk + libgame.so + image.bin, signed with a key that belongs to this user
static int make_apk(const wchar_t *py) {
    wchar_t cmd[4096], keydir[MAX_PATH], out[MAX_PATH * 2], tmp[MAX_PATH * 2];
    ExpandEnvironmentStringsW(L"%LOCALAPPDATA%\\EverybodysTennisRecomp", keydir, MAX_PATH);
    make_dirs(keydir);
    swprintf(tmp, MAX_PATH * 2, L"%ls\\out.apk", g_work);
    swprintf(cmd, 4096, L"\"%ls\" -I \"%ls\\tools\\apk.py\" android\\base.apk out.apk \"%ls\\android-key.txt\" "
             L"lib/arm64-v8a/libgame.so=libgame.so assets/image.bin=gen\\image.bin", py, g_work, keydir);
    // Jun: made just now, else the ones of the Windows installation
    wchar_t ps2[MAX_PATH + 32], have[MAX_PATH + 64];
    swprintf(ps2, MAX_PATH + 32, L"%ls\\ps2", g_ps2[0] ? g_work : g_dir);
    swprintf(have, MAX_PATH + 64, L"%ls\\jun_c00.ps2c", ps2);
    if (file_exists(have)) swprintf(cmd + wcslen(cmd), 4096 - wcslen(cmd), L" \"assets/ps2=%ls\"", ps2);
    int r = run_tool(cmd, g_work);
    if (r) {
        wchar_t m[128];
        swprintf(m, 128, T(S_ERR_PROC), r);
        return fail(T(S_ST_APK), g_cancel ? T(S_CANCELLED) : m);
    }
    swprintf(out, MAX_PATH * 2, L"%ls\\" APK_NAME, g_apkdir);
    if (!CopyFileW(tmp, out, FALSE)) return fail(T(S_ST_APK), T(S_ERR_WRITE));
    return 1;
}

static int do_install(void) {
    wchar_t p[MAX_PATH * 2], q[MAX_PATH * 2], cmd[4096];
    g_fail_step = NULL;
    if (g_win && FindWindowW(L"EverybodysTennisRecomp", NULL)) return fail(T(S_INSTALL), T(S_ERR_RUNNING));
    // space: the image copy (unless already there) plus about 0.3 GB
    swprintf(p, MAX_PATH, L"%ls\\data\\disc.iso", g_dir);
    double need_win = g_win ? 0.3 + (file_exists(p) && !_wcsicmp(p, g_iso) ? 0 : 1.5) : 0, need_apk = g_android ? 0.1 : 0;
    for (int i = 0; i < 2; i++) {
        const wchar_t *d = i ? g_apkdir : g_dir;
        double need = i ? need_apk : need_win;
        if (!(i ? g_android : g_win)) continue;
        make_dirs(d);
        if (!dir_exists(d)) return fail(T(S_INSTALL), T(S_ERR_DIR));
        if (g_win && g_android && !_wcsnicmp(g_dir, g_apkdir, 2)) need = need_win + need_apk;  // the same drive
        ULARGE_INTEGER freeb;
        if (GetDiskFreeSpaceExW(d, &freeb, NULL, NULL) && freeb.QuadPart / 1073741824.0 < need) {
            wchar_t m[256];
            swprintf(m, 256, T(S_ERR_SPACE), need);
            return fail(T(S_INSTALL), m);
        }
    }
    // work folder in %TEMP%
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    swprintf(g_work, MAX_PATH, L"%lsEverybodysTennisRecomp-build-%lu", tmp, GetCurrentProcessId());
    delete_tree(g_work);
    make_dirs(g_work);
    logw(L"windows: %ls, android: %ls, work %ls, image %ls", g_win ? g_dir : L"-", g_android ? g_apkdir : L"-", g_work, g_iso);

    // 1. the tools (and the game's runtime files, which go straight to the install folder)
    status(T(S_ST_EXTRACT));
    for (uint32_t i = 0; i < g_pak.count; i++) {
        if (g_cancel) return fail(T(S_ST_EXTRACT), T(S_CANCELLED));
        const PakEntry *e = &g_pak.e[i];
        int game = !strncmp(e->path, "game\\", 5);
        if (game && !g_win) continue;
        if (!g_android && (!strncmp(e->path, "android\\", 8) || !strncmp(e->path, "licenses\\", 9))) continue;
        if (game) {
            PakEntry g = *e;
            memmove(g.path, g.path + 5, strlen(g.path + 5) + 1);
            if (!pak_extract(&g_pak, &g, g_dir)) return fail(T(S_ST_EXTRACT), T(S_ERR_WRITE));
        } else if (!pak_extract(&g_pak, e, !strncmp(e->path, "licenses\\", 9) ? g_apkdir : g_work)) return fail(T(S_ST_EXTRACT), T(S_ERR_WRITE));
        progress(1 + (int)(i * 9 / (g_pak.count ? g_pak.count : 1)));
    }
    swprintf(q, MAX_PATH, L"%ls\\python\\python.exe", g_work);
    wchar_t py[MAX_PATH];
    wcsncpy(py, q, MAX_PATH);

    // 2. a CHD is unpacked to an ISO first
    wchar_t iso[MAX_PATH];
    wcsncpy(iso, g_iso, MAX_PATH);
    if (has_ext(g_iso, L".chd")) {
        status(T(S_ST_CHD));
        progress(10);
        swprintf(iso, MAX_PATH, L"%ls\\disc.iso", g_work);
        swprintf(cmd, 4096, L"\"%ls\" -I \"%ls\\tools\\chd.py\" \"%ls\" iso \"%ls\"", py, g_work, g_iso, iso);
        if (run_tool(cmd, g_work)) return fail(T(S_ST_CHD), g_cancel ? T(S_CANCELLED) : T(S_ERR_ISO));
    }

    // 3. decrypt and check the program
    status(T(S_ST_DECRYPT));
    progress(14);
    uint8_t *elf = NULL;
    uint32_t elf_size = 0;
    wchar_t msg[512];
    if (check_iso(iso, msg, 512, &elf, &elf_size) != 1) return fail(T(S_ST_DECRYPT), msg);
    swprintf(p, MAX_PATH, L"%ls\\eboot.elf", g_work);
    int okw = write_file(p, elf, elf_size);
    free(elf);
    if (!okw) return fail(T(S_ST_DECRYPT), T(S_ERR_WRITE));

    // 3b. optional: Jun's data from the PS2 disc (kept in the work folder until the program is ready)
    if (g_ps2[0]) {
        status(T(S_ST_PS2));
        progress(15);
        swprintf(cmd, 4096, L"\"%ls\" -I -B \"%ls\\tools\\ps2\\jun_setup.py\" \"%ls\" \"%ls\" \"%ls\\eboot.elf\" \"%ls\\ps2\"", py, g_work, g_ps2, iso, g_work, g_work);
        int e = run_tool(cmd, g_work);
        if (e) return fail(T(S_ST_PS2), g_cancel ? T(S_CANCELLED) : T(e == 3 ? S_ERR_PS2_ID : S_ERR_PS2));
    }

    // 4. translate to C
    status(T(S_ST_RECOMP));
    progress(16);
    swprintf(cmd, 4096, L"\"%ls\" -I \"%ls\\tools\\recomp.py\" \"%ls\\eboot.elf\" - \"%ls\\gen\"", py, g_work, g_work, g_work);
    int r = run_tool(cmd, g_work);
    if (r) {
        wchar_t m[128];
        swprintf(m, 128, T(S_ERR_PROC), r);
        return fail(T(S_ST_RECOMP), g_cancel ? T(S_CANCELLED) : m);
    }
    progress(30);

    // 5. the Android app
    int mid = g_win && g_android ? 59 : 30;
    if (g_android) {
        if (!compile_all(1, 30, g_win ? 57 : 88)) return 0;
        status(T(S_ST_APK));
        if (!link_program(1, L"libgame.so")) return 0;
        if (!make_apk(py)) return 0;
    }
    if (!g_win) { progress(100); logw(L"done"); return 1; }

    // 6. the Windows program: compile and link
    if (!compile_all(0, mid, 88)) return 0;
    status(T(S_ST_LINK));
    progress(89);
    swprintf(q, MAX_PATH, L"%ls\\" GAME_EXE L".new", g_dir);
    if (!link_program(0, q)) return 0;
    add_resources(q);
    swprintf(p, MAX_PATH, L"%ls\\" GAME_EXE, g_dir);
    if (!MoveFileExW(q, p, MOVEFILE_REPLACE_EXISTING)) return fail(T(S_ST_LINK), T(S_ERR_WRITE));
    progress(92);

    // 7. data: the memory image and the disc image
    swprintf(p, MAX_PATH, L"%ls\\data", g_dir);
    make_dirs(p);
    swprintf(p, MAX_PATH, L"%ls\\gen\\image.bin", g_work);
    swprintf(q, MAX_PATH, L"%ls\\data\\image.bin", g_dir);
    if (!CopyFileW(p, q, FALSE)) return fail(T(S_ST_COPY), T(S_ERR_WRITE));
    swprintf(q, MAX_PATH, L"%ls\\data\\disc.iso", g_dir);
    if (_wcsicmp(iso, q)) {
        status(T(S_ST_COPY));
        DeleteFileW(q);
        if (has_ext(g_iso, L".chd")) {
            if (!MoveFileExW(iso, q, MOVEFILE_COPY_ALLOWED | MOVEFILE_REPLACE_EXISTING)) return fail(T(S_ST_COPY), T(S_ERR_WRITE));
        } else if (!CreateHardLinkW(q, iso, NULL)) {  // same drive: no second copy needed
            BOOL cancel = FALSE;
            if (!CopyFileExW(iso, q, copy_progress, NULL, &cancel, 0))
                return fail(T(S_ST_COPY), g_cancel ? T(S_CANCELLED) : T(S_ERR_WRITE));
        }
    }
    if (g_ps2[0]) {  // the chosen costume (ps2\costume.txt) stays
        swprintf(p, MAX_PATH, L"%ls\\ps2", g_work);
        swprintf(q, MAX_PATH, L"%ls\\ps2", g_dir);
        g_copy_failed = 0;
        copy_matching(p, L"*", q, 1, 1);
        if (g_copy_failed) return fail(T(S_ST_PS2), T(S_ERR_WRITE));
    }
    progress(98);

    // 8. optional: firmware fonts and the save from PPSSPP; settings
    status(T(S_ST_FINISH));
    if (g_ppsspp_fonts[0]) {
        swprintf(q, MAX_PATH, L"%ls\\data\\font", g_dir);
        copy_matching(g_ppsspp_fonts, L"*.pgf", q, 0, 0);
    }
    if (g_import && g_ppsspp_save[0]) {
        swprintf(q, MAX_PATH, L"%ls\\memstick\\PSP\\SAVEDATA", g_dir);
        copy_matching(g_ppsspp_save, L"UCES01420*", q, 1, 0);  // never replaces a save already there
    }
    swprintf(q, MAX_PATH, L"%ls\\tennis.ini", g_dir);
    wchar_t cur[16];
    if (!GetPrivateProfileStringW(L"general", L"ui_language", L"", cur, 16, q))
        WritePrivateProfileStringW(L"general", L"ui_language", g_en ? L"en" : L"de", q);
    if (!GetPrivateProfileStringW(L"general", L"game_language", L"", cur, 16, q))
        WritePrivateProfileStringW(L"general", L"game_language", g_en ? L"en" : L"de", q);

    // 9. uninstaller (the bare setup program), shortcuts, "Apps & features" entry
    swprintf(q, MAX_PATH, L"%ls\\Uninstall.exe", g_dir);
    {
        HANDLE in = CreateFileW(g_self, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        uint8_t *b = malloc((size_t)g_pak.start);
        DWORD got = 0;
        int ok = in != INVALID_HANDLE_VALUE && b && ReadFile(in, b, (DWORD)g_pak.start, &got, NULL) && got == g_pak.start &&
                 write_file(q, b, (size_t)g_pak.start);
        if (in != INVALID_HANDLE_VALUE) CloseHandle(in);
        free(b);
        if (!ok) logw(L"could not write the uninstaller");
    }
    swprintf(p, MAX_PATH, L"%ls\\" GAME_EXE, g_dir);
    wchar_t lnk[MAX_PATH];
    shortcut_path(&FOLDERID_Desktop, lnk);
    if (g_desktop && lnk[0]) make_shortcut(lnk, p, g_dir);
    shortcut_path(&FOLDERID_Programs, lnk);
    if (g_startmenu && lnk[0]) make_shortcut(lnk, p, g_dir);
    SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW, p, NULL);  // an older version had another icon: Windows reads it anew
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    HKEY k;
    if (!RegCreateKeyExW(HKEY_CURRENT_USER, APP_KEY, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL)) {
        wchar_t v[MAX_PATH + 16];
        reg_str(k, L"DisplayName", APP_NAME);
        wchar_t ver[32];
        MultiByteToWideChar(CP_UTF8, 0, VERSION, -1, ver, 32);
        reg_str(k, L"DisplayVersion", ver);
        reg_str(k, L"Publisher", L"Everybody's Tennis Recomp contributors");
        reg_str(k, L"InstallLocation", g_dir);
        swprintf(v, MAX_PATH + 16, L"\"%ls\\Uninstall.exe\"", g_dir);
        reg_str(k, L"UninstallString", v);
        swprintf(v, MAX_PATH + 16, L"%ls,0", p);
        reg_str(k, L"DisplayIcon", v);
        reg_dword(k, L"NoModify", 1);
        reg_dword(k, L"NoRepair", 1);
        reg_dword(k, L"EstimatedSize", 1700 * 1024);
        RegCloseKey(k);
    }
    progress(100);
    logw(L"installed");
    return 1;
}

static DWORD WINAPI install_thread(void *arg) {
    (void)arg;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    int ok = do_install();
    if (g_work[0]) delete_tree(g_work);
    CoUninitialize();
    if (g_wnd) PostMessageW(g_wnd, WM_DONE, (WPARAM)ok, 0);
    return (DWORD)ok;
}

// ---------------------------------------------------------------- uninstall

static int uninstall(int keep, int silent) {
    wchar_t dir[MAX_PATH], p[MAX_PATH], lnk[MAX_PATH];
    // the uninstaller sits in the install folder; fall back to the registry
    wcsncpy(dir, g_self, MAX_PATH);
    wchar_t *s = wcsrchr(dir, L'\\');
    if (s) *s = 0;
    swprintf(p, MAX_PATH, L"%ls\\" GAME_EXE, dir);
    if (!file_exists(p) && !installed_dir(dir)) {
        if (!silent) MessageBoxW(NULL, T(S_UN_NOTFOUND), APP_NAME, MB_ICONINFORMATION);
        return 1;
    }
    if (FindWindowW(L"EverybodysTennisRecomp", NULL)) {
        if (!silent) MessageBoxW(NULL, T(S_ERR_RUNNING), APP_NAME, MB_ICONWARNING);
        return 1;
    }
    shortcut_path(&FOLDERID_Desktop, lnk);
    if (lnk[0]) DeleteFileW(lnk);
    shortcut_path(&FOLDERID_Programs, lnk);
    if (lnk[0]) DeleteFileW(lnk);
    RegDeleteKeyW(HKEY_CURRENT_USER, APP_KEY);
    // the program files; saves (memstick) and tennis.ini only when asked
    const wchar_t *files[] = { GAME_EXE, L"tennis.log", L"shaders.cache", L"README.md", L"README.de.md", L"LICENSE.txt", L"THIRD-PARTY-NOTICES.md",
                               L"avcodec-62.dll", L"avutil-60.dll", L"swresample-6.dll", L"ktx.dll", NULL };
    for (int i = 0; files[i]; i++) { swprintf(p, MAX_PATH, L"%ls\\%ls", dir, files[i]); DeleteFileW(p); }
    const wchar_t *dirs[] = { L"data", L"licenses", L"shots", L"ps2", NULL };
    for (int i = 0; dirs[i]; i++) { swprintf(p, MAX_PATH, L"%ls\\%ls", dir, dirs[i]); if (dir_exists(p)) delete_tree(p); }
    if (!keep) {
        swprintf(p, MAX_PATH, L"%ls\\memstick", dir);
        if (dir_exists(p)) delete_tree(p);
        swprintf(p, MAX_PATH, L"%ls\\tennis.ini", dir);
        DeleteFileW(p);
    }
    // the uninstaller itself: deleted by a helper once this process has ended
    wchar_t cmd[MAX_PATH * 3];
    swprintf(cmd, MAX_PATH * 3, L"cmd.exe /c ping -n 3 127.0.0.1 >nul & del /f /q \"%ls\" & rmdir \"%ls\"", g_self, dir);
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi;
    if (CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    if (!silent) {
        wchar_t m[1024];
        wcsncpy(m, T(S_UN_DONE), 1024);
        if (keep) { size_t l = wcslen(m); swprintf(m + l, 1024 - l, T(S_UN_KEPT), dir); }
        MessageBoxW(NULL, m, APP_NAME, MB_ICONINFORMATION);
    }
    return 0;
}

// ---------------------------------------------------------------- the wizard window

enum { P_WELCOME, P_TARGET, P_ISO, P_DIR, P_APK, P_PROGRESS, P_DONE, P_COUNT };
enum {
    ID_BACK = 100, ID_NEXT, ID_CANCEL, ID_TITLE, ID_TEXT, ID_LANGL, ID_LANG, ID_DISCL, ID_ISO, ID_ISOBROWSE, ID_ISOSTATE,
    ID_DIR, ID_DIRBROWSE, ID_FREE, ID_DESKTOP, ID_STARTMENU, ID_IMPORT, ID_UPDATE, ID_BAR, ID_STATUS, ID_PLAY,
    ID_WIN, ID_WIND, ID_ANDROID, ID_ANDROIDD, ID_APKDIR, ID_APKBROWSE, ID_APKNOTE, ID_OPEN,
    ID_PS2L, ID_PS2, ID_PS2BROWSE, ID_PS2STATE
};

static int g_page, g_dpi = 96, g_installing, g_ok;
static HFONT g_font, g_font_title, g_font_small;
static HBRUSH g_white, g_gray;

static int S(int v) { return MulDiv(v, g_dpi, 96); }
static HWND ctl(int id) { return GetDlgItem(g_wnd, id); }

typedef struct { int id, page; } PageCtl;
static const PageCtl g_pagectl[] = {
    { ID_LANGL, P_WELCOME }, { ID_LANG, P_WELCOME }, { ID_DISCL, P_WELCOME },
    { ID_ISO, P_ISO }, { ID_ISOBROWSE, P_ISO }, { ID_ISOSTATE, P_ISO },
    { ID_PS2L, P_ISO }, { ID_PS2, P_ISO }, { ID_PS2BROWSE, P_ISO }, { ID_PS2STATE, P_ISO },
    { ID_DIR, P_DIR }, { ID_DIRBROWSE, P_DIR }, { ID_FREE, P_DIR }, { ID_DESKTOP, P_DIR }, { ID_STARTMENU, P_DIR },
    { ID_IMPORT, P_DIR }, { ID_UPDATE, P_DIR },
    { ID_BAR, P_PROGRESS }, { ID_STATUS, P_PROGRESS },
    { ID_PLAY, P_DONE }, { ID_OPEN, P_DONE },
    { ID_WIN, P_TARGET }, { ID_WIND, P_TARGET }, { ID_ANDROID, P_TARGET }, { ID_ANDROIDD, P_TARGET },
    { ID_APKDIR, P_APK }, { ID_APKBROWSE, P_APK }, { ID_APKNOTE, P_APK },
};

static void update_free(void) {
    wchar_t d[MAX_PATH], m[128];
    GetWindowTextW(ctl(ID_DIR), d, MAX_PATH);
    // the nearest existing parent folder
    ULARGE_INTEGER f;
    wchar_t *s;
    while (d[0] && !GetDiskFreeSpaceExW(d, &f, NULL, NULL)) { if ((s = wcsrchr(d, L'\\'))) *s = 0; else d[0] = 0; }
    m[0] = 0;
    if (d[0]) swprintf(m, 128, T(S_FREE), f.QuadPart / 1073741824.0);
    SetWindowTextW(ctl(ID_FREE), m);
}

static int iso_page_ok(void) { return g_iso_state && (g_ps2_ok || !g_ps2[0]); }
static void set_ps2(const wchar_t *path) {
    wchar_t have[MAX_PATH + 32];
    if (path != g_ps2) wcsncpy(g_ps2, path, MAX_PATH - 1);
    SetWindowTextW(ctl(ID_PS2), g_ps2);
    g_ps2_ok = g_ps2[0] ? check_ps2(g_ps2) : 0;
    swprintf(have, MAX_PATH + 32, L"%ls\\ps2\\jun_c00.ps2c", g_dir);
    SetWindowTextW(ctl(ID_PS2STATE), g_ps2[0] ? T(g_ps2_ok == 1 ? S_PS2_OK : g_ps2_ok ? S_PS2_CHD : S_PS2_BAD) : file_exists(have) ? T(S_PS2_HAVE) : L"");
    InvalidateRect(ctl(ID_PS2STATE), NULL, TRUE);
    EnableWindow(ctl(ID_NEXT), iso_page_ok());
}

static void set_iso(const wchar_t *path) {
    wchar_t msg[512];
    wcsncpy(g_iso, path, MAX_PATH - 1);
    SetWindowTextW(ctl(ID_ISO), path);
    HCURSOR old = SetCursor(LoadCursor(NULL, IDC_WAIT));
    g_iso_state = path[0] ? check_iso(path, msg, 512, NULL, NULL) : 0;
    if (!path[0]) msg[0] = 0;
    SetCursor(old);
    SetWindowTextW(ctl(ID_ISOSTATE), msg);
    InvalidateRect(ctl(ID_ISOSTATE), NULL, TRUE);
    EnableWindow(ctl(ID_NEXT), iso_page_ok());
}

static void apply_texts(void) {
    static const int titles[P_COUNT] = { S_WELCOME_T, S_TARGET_T, S_ISO_T, S_DIR_T, S_APK_T, S_PROG_T, S_DONE_T };
    static const int texts[P_COUNT] = { S_WELCOME, S_TARGET, S_ISO, S_DIR, S_APK, S_PROG, S_DONE };
    SetWindowTextW(g_wnd, T(S_APP));
    if (g_page == P_DONE && !g_ok) {
        wchar_t m[2048];
        swprintf(m, 2048, T(S_FAIL), g_fail_step ? g_fail_step : L"", g_fail_msg, g_logpath);
        SetWindowTextW(ctl(ID_TITLE), g_cancel ? T(S_CANCELLED) : T(S_FAIL_T));
        SetWindowTextW(ctl(ID_TEXT), g_cancel ? L"" : m);
    } else {
        SetWindowTextW(ctl(ID_TITLE), T(titles[g_page]));
        SetWindowTextW(ctl(ID_TEXT), T(texts[g_page]));
        if (g_page == P_DONE && g_android) {
            wchar_t m[2048];
            swprintf(m, 2048, L"%ls%ls%ls", g_win ? T(S_DONE) : L"", g_win ? L"\n\n" : L"", T(S_DONE_APK));
            SetWindowTextW(ctl(ID_TEXT), m);
        }
    }
    SetWindowTextW(ctl(ID_LANGL), T(S_LANG));
    SetWindowTextW(ctl(ID_DISCL), T(S_DISCLAIMER));
    SetWindowTextW(ctl(ID_ISOBROWSE), T(S_BROWSE));
    SetWindowTextW(ctl(ID_DIRBROWSE), T(S_BROWSE));
    SetWindowTextW(ctl(ID_PS2L), T(S_PS2));
    SetWindowTextW(ctl(ID_PS2BROWSE), T(S_BROWSE));
    SetWindowTextW(ctl(ID_DESKTOP), T(S_DESKTOP));
    SetWindowTextW(ctl(ID_STARTMENU), T(S_STARTMENU));
    SetWindowTextW(ctl(ID_IMPORT), T(S_IMPORT));
    SetWindowTextW(ctl(ID_UPDATE), g_update ? T(S_UPDATE) : L"");
    SetWindowTextW(ctl(ID_PLAY), T(S_PLAY));
    SetWindowTextW(ctl(ID_OPEN), T(S_OPEN));
    SetWindowTextW(ctl(ID_WIN), T(S_WIN));
    SetWindowTextW(ctl(ID_WIND), T(S_WIN_D));
    SetWindowTextW(ctl(ID_ANDROID), T(S_ANDROID));
    SetWindowTextW(ctl(ID_ANDROIDD), T(S_ANDROID_D));
    SetWindowTextW(ctl(ID_APKBROWSE), T(S_BROWSE));
    SetWindowTextW(ctl(ID_APKNOTE), T(S_APK_NOTE));
    SetWindowTextW(ctl(ID_BACK), T(S_BACK));
    SetWindowTextW(ctl(ID_NEXT), g_page == P_APK || (g_page == P_DIR && !g_android) ? T(S_INSTALL) : g_page == P_DONE ? (g_ok ? T(S_FINISH) : T(S_CLOSE)) : T(S_NEXT));
    SetWindowTextW(ctl(ID_CANCEL), T(S_CANCEL));
    if (g_page == P_ISO && g_iso[0]) set_iso(g_iso);
    if (g_page == P_ISO) set_ps2(g_ps2);
    if (g_page == P_DIR) update_free();
}

static void show_page(int page) {
    g_page = page;
    for (size_t i = 0; i < sizeof(g_pagectl) / sizeof(g_pagectl[0]); i++) {
        int vis = g_pagectl[i].page == page;
        if (g_pagectl[i].id == ID_IMPORT && !g_ppsspp_save[0]) vis = 0;
        if (g_pagectl[i].id == ID_PLAY && !(g_ok && g_win)) vis = 0;
        if (g_pagectl[i].id == ID_OPEN && !(g_ok && g_android)) vis = 0;
        ShowWindow(ctl(g_pagectl[i].id), vis ? SW_SHOW : SW_HIDE);
    }
    ShowWindow(ctl(ID_BACK), page >= P_TARGET && page <= P_APK ? SW_SHOW : SW_HIDE);
    ShowWindow(ctl(ID_CANCEL), page == P_DONE ? SW_HIDE : SW_SHOW);
    EnableWindow(ctl(ID_NEXT), page != P_PROGRESS && (page != P_ISO || iso_page_ok()) && (page != P_TARGET || g_win || g_android));
    // the last page has more text
    SetWindowPos(ctl(ID_TEXT), NULL, 0, 0, S(552), S(page == P_DONE ? 220 : page == P_WELCOME ? 170 : 62), SWP_NOMOVE | SWP_NOZORDER);
    ShowWindow(ctl(ID_NEXT), page == P_PROGRESS ? SW_HIDE : SW_SHOW);
    apply_texts();
    InvalidateRect(g_wnd, NULL, TRUE);
}

static void browse_iso(int ps2) {
    wchar_t file[MAX_PATH] = { 0 }, filter[128];
    if (ps2) swprintf(filter, 128, L"%ls%lc*.iso;*.chd%lc%lc", T(S_PS2_FILTER), 0, 0, 0);
    else swprintf(filter, 128, L"%ls%lc*.iso;*.chd%lc%lc", T(S_FILTER), 0, 0, 0);
    OPENFILENAMEW of = { sizeof(of) };
    of.hwndOwner = g_wnd;
    of.lpstrFilter = filter;
    of.lpstrFile = file;
    of.nMaxFile = MAX_PATH;
    of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (GetOpenFileNameW(&of)) { if (ps2) set_ps2(file); else set_iso(file); }
}

static void browse_dir(int apk) {
    IFileOpenDialog *d = NULL;
    if (FAILED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void **)&d))) return;
    DWORD o = 0;
    IFileOpenDialog_GetOptions(d, &o);
    IFileOpenDialog_SetOptions(d, o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    IFileOpenDialog_SetTitle(d, T(S_PICKDIR));
    if (SUCCEEDED(IFileOpenDialog_Show(d, g_wnd))) {
        IShellItem *it = NULL;
        if (SUCCEEDED(IFileOpenDialog_GetResult(d, &it))) {
            PWSTR p = NULL;
            if (SUCCEEDED(IShellItem_GetDisplayName(it, SIGDN_FILESYSPATH, &p))) {
                wchar_t d2[MAX_PATH];
                // a new subfolder unless the chosen one is already ours or empty
                swprintf(d2, MAX_PATH, L"%ls\\" GAME_EXE, p);
                if (apk || file_exists(d2)) wcsncpy(d2, p, MAX_PATH);
                else swprintf(d2, MAX_PATH, L"%ls%ls" L"EverybodysTennisRecomp", p, p[wcslen(p) - 1] == L'\\' ? L"" : L"\\");
                SetWindowTextW(ctl(apk ? ID_APKDIR : ID_DIR), d2);
                CoTaskMemFree(p);
            }
            IShellItem_Release(it);
        }
    }
    IFileOpenDialog_Release(d);
    update_free();
}

static void get_dir(int id, wchar_t *out) {
    GetWindowTextW(ctl(id), out, MAX_PATH);
    size_t n = wcslen(out);
    while (n > 3 && out[n - 1] == L'\\') out[--n] = 0;
}

static void start_install(void) {
    get_dir(ID_DIR, g_dir);
    get_dir(ID_APKDIR, g_apkdir);
    g_desktop = IsDlgButtonChecked(g_wnd, ID_DESKTOP) == BST_CHECKED;
    g_startmenu = IsDlgButtonChecked(g_wnd, ID_STARTMENU) == BST_CHECKED;
    g_import = g_win && g_ppsspp_save[0] && IsDlgButtonChecked(g_wnd, ID_IMPORT) == BST_CHECKED;
    g_installing = 1;
    g_cancel = 0;
    SendMessageW(ctl(ID_BAR), PBM_SETPOS, 0, 0);
    show_page(P_PROGRESS);
    CloseHandle(CreateThread(NULL, 0, install_thread, NULL, 0, NULL));
}

static HWND mk(const wchar_t *cls, DWORD style, int id, int x, int y, int w, int h) {
    HWND c = CreateWindowExW(0, cls, L"", WS_CHILD | style, S(x), S(y), S(w), S(h), g_wnd, (HMENU)(INT_PTR)id, NULL, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)g_font, 0);
    return c;
}

static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        g_wnd = h;
        mk(L"STATIC", WS_VISIBLE, ID_TITLE, 24, 18, 552, 32);
        SendMessageW(ctl(ID_TITLE), WM_SETFONT, (WPARAM)g_font_title, 0);
        mk(L"STATIC", WS_VISIBLE, ID_TEXT, 24, 58, 552, 150);
        // welcome
        mk(L"STATIC", 0, ID_LANGL, 24, 238, 150, 22);
        HWND cb = mk(L"COMBOBOX", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, ID_LANG, 180, 234, 160, 200);
        SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)L"Deutsch");
        SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)L"English");
        SendMessageW(cb, CB_SETCURSEL, (WPARAM)g_en, 0);
        mk(L"STATIC", 0, ID_DISCL, 24, 290, 552, 44);
        SendMessageW(ctl(ID_DISCL), WM_SETFONT, (WPARAM)g_font_small, 0);
        // what to make
        mk(L"BUTTON", BS_AUTOCHECKBOX | WS_TABSTOP, ID_WIN, 24, 130, 552, 22);
        mk(L"STATIC", 0, ID_WIND, 42, 154, 534, 36);
        mk(L"BUTTON", BS_AUTOCHECKBOX | WS_TABSTOP, ID_ANDROID, 24, 206, 552, 22);
        mk(L"STATIC", 0, ID_ANDROIDD, 42, 230, 534, 40);
        CheckDlgButton(h, ID_WIN, g_win ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(h, ID_ANDROID, g_android ? BST_CHECKED : BST_UNCHECKED);
        // Android app
        mk(L"EDIT", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, ID_APKDIR, 24, 130, 430, 24);
        mk(L"BUTTON", BS_PUSHBUTTON | WS_TABSTOP, ID_APKBROWSE, 462, 129, 114, 26);
        mk(L"STATIC", 0, ID_APKNOTE, 24, 170, 552, 60);
        SetWindowTextW(ctl(ID_APKDIR), g_apkdir);
        // image
        mk(L"EDIT", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, ID_ISO, 24, 130, 430, 24);
        mk(L"BUTTON", BS_PUSHBUTTON | WS_TABSTOP, ID_ISOBROWSE, 462, 129, 114, 26);
        mk(L"STATIC", 0, ID_ISOSTATE, 24, 162, 552, 36);
        // the PS2 disc (optional)
        mk(L"STATIC", 0, ID_PS2L, 24, 212, 552, 52);
        mk(L"EDIT", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, ID_PS2, 24, 268, 430, 24);
        mk(L"BUTTON", BS_PUSHBUTTON | WS_TABSTOP, ID_PS2BROWSE, 462, 267, 114, 26);
        mk(L"STATIC", 0, ID_PS2STATE, 24, 300, 552, 36);
        // folder
        mk(L"EDIT", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, ID_DIR, 24, 130, 430, 24);
        mk(L"BUTTON", BS_PUSHBUTTON | WS_TABSTOP, ID_DIRBROWSE, 462, 129, 114, 26);
        mk(L"STATIC", 0, ID_FREE, 24, 160, 552, 20);
        mk(L"BUTTON", BS_AUTOCHECKBOX | WS_TABSTOP, ID_DESKTOP, 24, 194, 552, 22);
        mk(L"BUTTON", BS_AUTOCHECKBOX | WS_TABSTOP, ID_STARTMENU, 24, 220, 552, 22);
        mk(L"BUTTON", BS_AUTOCHECKBOX | WS_TABSTOP, ID_IMPORT, 24, 246, 552, 22);
        mk(L"STATIC", 0, ID_UPDATE, 24, 284, 552, 40);
        CheckDlgButton(h, ID_DESKTOP, BST_CHECKED);
        CheckDlgButton(h, ID_STARTMENU, BST_CHECKED);
        CheckDlgButton(h, ID_IMPORT, BST_CHECKED);
        SetWindowTextW(ctl(ID_DIR), g_dir);
        // progress
        mk(PROGRESS_CLASSW, 0, ID_BAR, 24, 150, 552, 20);
        SendMessageW(ctl(ID_BAR), PBM_SETRANGE32, 0, 100);
        mk(L"STATIC", SS_ENDELLIPSIS, ID_STATUS, 24, 180, 552, 22);
        // done
        mk(L"BUTTON", BS_AUTOCHECKBOX | WS_TABSTOP, ID_PLAY, 24, 290, 552, 22);
        mk(L"BUTTON", BS_AUTOCHECKBOX | WS_TABSTOP, ID_OPEN, 24, 316, 552, 22);
        CheckDlgButton(h, ID_OPEN, BST_CHECKED);
        CheckDlgButton(h, ID_PLAY, BST_CHECKED);
        // buttons
        mk(L"BUTTON", BS_PUSHBUTTON | WS_TABSTOP, ID_BACK, 270, 368, 96, 28);
        mk(L"BUTTON", BS_DEFPUSHBUTTON | WS_TABSTOP | WS_VISIBLE, ID_NEXT, 372, 368, 104, 28);
        mk(L"BUTTON", BS_PUSHBUTTON | WS_TABSTOP | WS_VISIBLE, ID_CANCEL, 484, 368, 96, 28);
        show_page(P_WELCOME);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT r;
        GetClientRect(h, &r);
        RECT bar = r;
        bar.top = r.bottom - S(56);
        FillRect(dc, &bar, g_gray);
        RECT line = bar;
        line.bottom = line.top + 1;
        HBRUSH lb = CreateSolidBrush(RGB(223, 223, 223));
        FillRect(dc, &line, lb);
        DeleteObject(lb);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND: {
        RECT r;
        GetClientRect(h, &r);
        r.bottom -= S(56);
        FillRect((HDC)w, &r, g_white);
        return 1;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)w;
        int id = GetDlgCtrlID((HWND)l);
        SetBkColor(dc, RGB(255, 255, 255));
        SetTextColor(dc, RGB(26, 26, 26));
        if (id == ID_ISOSTATE) SetTextColor(dc, g_iso_state ? RGB(16, 124, 16) : RGB(196, 43, 28));
        if (id == ID_PS2STATE) SetTextColor(dc, g_ps2[0] && !g_ps2_ok ? RGB(196, 43, 28) : RGB(16, 124, 16));
        if (id == ID_DISCL || id == ID_FREE || id == ID_WIND || id == ID_ANDROIDD || id == ID_APKNOTE) SetTextColor(dc, RGB(96, 96, 96));
        if (id == ID_TITLE) SetTextColor(dc, RGB(0, 84, 166));
        return (LRESULT)g_white;
    }
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case ID_LANG:
            if (HIWORD(w) == CBN_SELCHANGE) { g_en = (int)SendMessageW(ctl(ID_LANG), CB_GETCURSEL, 0, 0); apply_texts(); }
            break;
        case ID_ISOBROWSE: browse_iso(0); break;
        case ID_PS2BROWSE: browse_iso(1); break;
        case ID_DIRBROWSE: browse_dir(0); break;
        case ID_APKBROWSE: browse_dir(1); break;
        case ID_WIN: case ID_ANDROID:
            g_win = IsDlgButtonChecked(h, ID_WIN) == BST_CHECKED;
            g_android = IsDlgButtonChecked(h, ID_ANDROID) == BST_CHECKED;
            EnableWindow(ctl(ID_NEXT), g_win || g_android);
            break;
        case ID_ISO:
            if (HIWORD(w) == EN_KILLFOCUS) {
                wchar_t p[MAX_PATH];
                GetWindowTextW(ctl(ID_ISO), p, MAX_PATH);
                if (wcscmp(p, g_iso)) set_iso(p);
            }
            break;
        case ID_PS2:
            if (HIWORD(w) == EN_KILLFOCUS) {
                wchar_t p[MAX_PATH];
                GetWindowTextW(ctl(ID_PS2), p, MAX_PATH);
                if (wcscmp(p, g_ps2)) set_ps2(p);
            } else if (HIWORD(w) == EN_CHANGE && g_ps2[0] && !GetWindowTextLengthW(ctl(ID_PS2))) set_ps2(L"");  // emptied: Next works again at once
            break;
        case ID_DIR: if (HIWORD(w) == EN_CHANGE) update_free(); break;
        case ID_BACK:
            if (g_page == P_APK && !g_win) show_page(P_ISO);
            else if (g_page >= P_TARGET && g_page <= P_APK) show_page(g_page - 1);
            break;
        case ID_NEXT:
            if (g_page == P_WELCOME) show_page(P_TARGET);
            else if (g_page == P_TARGET) { if (g_win || g_android) show_page(P_ISO); }
            else if (g_page == P_ISO) {
                wchar_t p[MAX_PATH];
                GetWindowTextW(ctl(ID_ISO), p, MAX_PATH);
                if (wcscmp(p, g_iso)) set_iso(p);
                GetWindowTextW(ctl(ID_PS2), p, MAX_PATH);
                if (wcscmp(p, g_ps2)) set_ps2(p);
                if (iso_page_ok()) show_page(g_win ? P_DIR : P_APK);
            } else if (g_page == P_DIR && g_android) show_page(P_APK);
            else if (g_page == P_DIR || g_page == P_APK) start_install();
            else if (g_page == P_DONE) {
                if (g_ok && g_android && IsDlgButtonChecked(h, ID_OPEN) == BST_CHECKED) ShellExecuteW(NULL, L"open", g_apkdir, NULL, NULL, SW_SHOWNORMAL);
                if (g_ok && g_win && IsDlgButtonChecked(h, ID_PLAY) == BST_CHECKED) {
                    wchar_t exe[MAX_PATH];
                    swprintf(exe, MAX_PATH, L"%ls\\" GAME_EXE, g_dir);
                    ShellExecuteW(NULL, L"open", exe, NULL, g_dir, SW_SHOWNORMAL);
                }
                DestroyWindow(h);
            }
            break;
        case ID_CANCEL: SendMessageW(h, WM_CLOSE, 0, 0); break;
        }
        return 0;
    case WM_PROGRESS: SendMessageW(ctl(ID_BAR), PBM_SETPOS, w, 0); return 0;
    case WM_STATUS: SetWindowTextW(ctl(ID_STATUS), (wchar_t *)l); free((void *)l); return 0;
    case WM_DONE:
        g_installing = 0;
        g_ok = (int)w;
        show_page(P_DONE);
        return 0;
    case WM_CLOSE:
        if (g_installing) {
            if (MessageBoxW(h, T(S_CONFIRM_CANCEL), APP_NAME, MB_YESNO | MB_ICONQUESTION) == IDYES) InterlockedExchange(&g_cancel, 1);
            return 0;
        }
        DestroyWindow(h);
        return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

// ---------------------------------------------------------------- entry

static const wchar_t *arg_value(int argc, wchar_t **argv, const wchar_t *name) {
    size_t n = wcslen(name);
    for (int i = 1; i < argc; i++)
        if (!_wcsnicmp(argv[i], name, n)) return argv[i] + n;
    return NULL;
}
static int has_arg(int argc, wchar_t **argv, const wchar_t *name) {
    for (int i = 1; i < argc; i++) if (!_wcsicmp(argv[i], name)) return 1;
    return 0;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmdline, int show) {
    (void)prev; (void)cmdline; (void)show;
    int argc = 0;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    GetModuleFileNameW(NULL, g_self, MAX_PATH);
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    default_language();
    const wchar_t *lang = arg_value(argc, argv, L"/lang=");
    if (lang) g_en = _wcsicmp(lang, L"de") != 0;
    g_silent = has_arg(argc, argv, L"/S");
    if (g_silent) AttachConsole(ATTACH_PARENT_PROCESS);

    if (!pak_open(&g_pak, g_self)) {  // no payload: this is the uninstaller
        wchar_t ini[MAX_PATH], v[8];
        wcsncpy(ini, g_self, MAX_PATH);
        wchar_t *s = wcsrchr(ini, L'\\');
        if (s) { wcscpy(s, L"\\tennis.ini"); if (GetPrivateProfileStringW(L"general", L"ui_language", L"", v, 8, ini)) g_en = _wcsicmp(v, L"de") != 0; }
        if (g_silent) return uninstall(has_arg(argc, argv, L"/keepsaves"), 1);
        if (MessageBoxW(NULL, T(S_UN_ASK), APP_NAME, MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;
        int keep = MessageBoxW(NULL, T(S_UN_KEEP), APP_NAME, MB_YESNO | MB_ICONQUESTION) == IDYES;
        return uninstall(keep, 0);
    }

    open_log();
    find_ppsspp();
    // default folder: an existing installation, else %LOCALAPPDATA%\Programs\EverybodysTennisRecomp
    if (installed_dir(g_dir) && dir_exists(g_dir)) {
        g_update = 1;
        wchar_t iso[MAX_PATH];
        swprintf(iso, MAX_PATH, L"%ls\\data\\disc.iso", g_dir);
        if (file_exists(iso)) wcsncpy(g_iso, iso, MAX_PATH);
    } else {
        wchar_t base[MAX_PATH];
        ExpandEnvironmentStringsW(L"%LOCALAPPDATA%\\Programs\\EverybodysTennisRecomp", base, MAX_PATH);
        wcsncpy(g_dir, base, MAX_PATH);
    }

    PWSTR dl = NULL;
    if (SUCCEEDED(SHGetKnownFolderPath(&FOLDERID_Downloads, 0, NULL, &dl))) { swprintf(g_apkdir, MAX_PATH, L"%ls\\EverybodysTennis-Android", dl); CoTaskMemFree(dl); }

    if (g_silent) {
        const wchar_t *iso = arg_value(argc, argv, L"/iso="), *dir = arg_value(argc, argv, L"/dir=");
        if (iso) wcsncpy(g_iso, iso, MAX_PATH - 1);
        if (dir) wcsncpy(g_dir, dir, MAX_PATH - 1);
        const wchar_t *apk = arg_value(argc, argv, L"/apkdir="), *target = arg_value(argc, argv, L"/target=");
        if (apk) wcsncpy(g_apkdir, apk, MAX_PATH - 1);
        if (target) { g_android = !_wcsicmp(target, L"android") || !_wcsicmp(target, L"both"); g_win = _wcsicmp(target, L"android") != 0; }
        g_desktop = !has_arg(argc, argv, L"/nodesktop");
        g_startmenu = !has_arg(argc, argv, L"/nostartmenu");
        g_import = g_win && has_arg(argc, argv, L"/importsave");
        wchar_t msg[512];
        if (!g_iso[0] || !check_iso(g_iso, msg, 512, NULL, NULL)) {
            status(L"%ls", g_iso[0] ? msg : L"/iso= missing");
            return 2;
        }
        const wchar_t *ps2 = arg_value(argc, argv, L"/ps2iso=");
        if (ps2) wcsncpy(g_ps2, ps2, MAX_PATH - 1);
        if (g_ps2[0] && !check_ps2(g_ps2)) { status(L"%ls", T(S_PS2_BAD)); return 2; }
        int ok = (int)install_thread(NULL);
        status(ok ? L"OK" : L"FAILED: %ls: %ls", g_fail_step ? g_fail_step : L"", g_fail_msg);
        return ok ? 0 : 1;
    }

    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);
    g_dpi = (int)GetDpiForSystem();
    NONCLIENTMETRICSW ncm = { sizeof(ncm) };
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
    LOGFONTW lf = ncm.lfMessageFont;
    g_font = CreateFontIndirectW(&lf);
    lf.lfHeight = MulDiv(lf.lfHeight, 11, 12);
    g_font_small = CreateFontIndirectW(&lf);
    lf = ncm.lfMessageFont;
    lf.lfHeight = -S(22);
    lf.lfWeight = FW_SEMIBOLD;
    g_font_title = CreateFontIndirectW(&lf);
    g_white = CreateSolidBrush(RGB(255, 255, 255));
    g_gray = CreateSolidBrush(RGB(243, 243, 243));

    WNDCLASSW wc = { 0 };
    wc.lpfnWndProc = wndproc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.lpszClassName = L"EverybodysTennisRecompSetup";
    RegisterClassW(&wc);
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT r = { 0, 0, S(600), S(412) };
    AdjustWindowRect(&r, style, FALSE);
    int ww = r.right - r.left, wh = r.bottom - r.top;
    HWND wnd = CreateWindowExW(0, wc.lpszClassName, T(S_APP), style, (GetSystemMetrics(SM_CXSCREEN) - ww) / 2,
                               (GetSystemMetrics(SM_CYSCREEN) - wh) / 2, ww, wh, NULL, NULL, inst, NULL);
    ShowWindow(wnd, SW_SHOWNORMAL);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        if (IsDialogMessageW(wnd, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    pak_close(&g_pak);
    if (g_log != INVALID_HANDLE_VALUE) CloseHandle(g_log);
    return 0;
}
