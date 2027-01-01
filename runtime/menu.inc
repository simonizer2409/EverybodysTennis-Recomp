// The pause and settings menu (included by platform_win.c). Own design in tennis colours: court green,
// white lines, ball yellow; drawn with GDI+ shapes and Segoe UI, no artwork from the game.
// Page 0 is the pause page, pages 1.. are the tabs of the settings.

enum { PG_PAUSE, PG_VIDEO, PG_COLOR, PG_AUDIO, PG_CONTROLS, PG_SYSTEM, PG_COUNT };
static int g_ctl_player;  // controls tab: whose controls are shown
static int menu_player(void) { return g_ctl_player; }
enum { IT_KEY = 100 };  // IT_KEY + PSP button: key binding rows

static const int g_items_pause[] = { MI_RESUME, MI_SETTINGS, MI_KEYS, MI_RES, MI_ASPECT, MI_VERSUS, MI_QUIT, -1 };
static const int g_items_video[] = { MI_RES, MI_ASPECT, MI_FULL, MI_SIZE, MI_SCALING, MI_FILTER,
                                     MI_MSAA, MI_FXAA, MI_ANISO, MI_UP2D, MI_SHARP,
                                     MI_REMASTER, MI_RMLIGHT, MI_TEXPACK, MI_TEXDIR,
                                     MI_FRAMEGEN, MI_FGLIMIT, MI_FGDLL,
                                     MI_VSYNC, MI_LOWER, MI_FASTLOAD, MI_FPS, MI_RENDERER, -1 };
static const int g_items_color[] = { MI_BRIGHT, MI_CONTRAST, MI_SATUR, MI_BLOOM, MI_HDR, MI_HDRWHITE, MI_HDRGAMUT, MI_HDRBOOST, MI_COLRESET, -1 };
static const int g_items_audio[] = { MI_VOL, MI_MUSIC, MI_SFX, -1 };
static const int g_items_system[] = { MI_LANG, MI_GAMELANG, -1 };
#define KEY_ROWS IT_KEY + 0, IT_KEY + 1, IT_KEY + 2, IT_KEY + 3, IT_KEY + 4, IT_KEY + 5, IT_KEY + 6, IT_KEY + 7, IT_KEY + 8, IT_KEY + 9, IT_KEY + 10, IT_KEY + 11, IT_KEY + 12, IT_KEY + 13, MI_KEYRESET, -1
static const int g_items_p1[] = { MI_PLAYER, MI_DEV, KEY_ROWS };
static const int g_items_p2[] = { MI_PLAYER, MI_VERSUS, MI_DEV, KEY_ROWS };

static const int *page_items(void) {
    switch (g_menu_page) {
    case PG_VIDEO: return g_items_video;
    case PG_COLOR: return g_items_color;
    case PG_AUDIO: return g_items_audio;
    case PG_CONTROLS: return g_ctl_player ? g_items_p2 : g_items_p1;
    case PG_SYSTEM: return g_items_system;
    default: return g_items_pause;
    }
}
static int menu_count(void) { const int *p = page_items(); int n = 0; while (p[n] >= 0) n++; return n; }
static int menu_item(void) { return page_items()[g_menu_sel]; }

static const wchar_t *tab_name(int pg) {
    switch (pg) {
    case PG_VIDEO: return TR(L"Bild", L"Video");
    case PG_COLOR: return TR(L"Farbe", L"Colour");
    case PG_AUDIO: return TR(L"Ton", L"Audio");
    case PG_CONTROLS: return TR(L"Steuerung", L"Controls");
    default: return TR(L"Sprache", L"Language");
    }
}

// the heading above a row of the settings, or NULL
static const wchar_t *item_section(int it) {
    if (it == IT_KEY) return TR(L"Tasten und Knöpfe", L"Keys and buttons");
    switch (it) {
    case MI_RES: return TR(L"Bild", L"Picture");
    case MI_MSAA: return TR(L"Qualität", L"Quality");
    case MI_REMASTER: return TR(L"Aussehen", L"Look");
    case MI_FRAMEGEN: return TR(L"Zwischenbilder", L"Generated pictures");
    case MI_VSYNC: return TR(L"Takt und Laden", L"Timing and loading");
    case MI_FPS: return TR(L"System", L"System");
    case MI_BRIGHT: return TR(L"Farben", L"Colours");
    case MI_HDR: return L"HDR";
    case MI_COLRESET: case MI_KEYRESET: return TR(L"Zurücksetzen", L"Reset");
    case MI_VOL: return TR(L"Lautstärke", L"Volume");
    case MI_PLAYER: return TR(L"Spieler", L"Player");
    case MI_LANG: return TR(L"Sprache", L"Language");
    }
    return NULL;
}
// on/off rows are drawn as a switch
static int item_toggle(int it, int *on) {
    switch (it) {
    case MI_FULL: *on = g_fullscreen; return 1;
    case MI_FXAA: *on = g_cfg.fxaa; return 1;
    case MI_REMASTER: *on = g_cfg.remaster != 0; return 1;
    case MI_RMLIGHT: *on = g_cfg.remaster_light; return 1;
    case MI_UP2D: *on = g_cfg.up2d; return 1;
    case MI_SHARP: *on = g_cfg.sharp; return 1;
    case MI_TEXPACK: *on = g_cfg.texpack && gpu_texpack_state(0) == 1; return 1;
    case MI_VSYNC: *on = g_cfg.vsync; return 1;
    case MI_LOWER: *on = g_cfg.lower; return 1;
    case MI_FASTLOAD: *on = g_cfg.fastload; return 1;
    case MI_FPS: *on = g_cfg.show_fps; return 1;
    case MI_HDR: *on = g_cfg.hdr; return 1;
    }
    return 0;
}

// rows with a value that left/right changes
static int item_has_value(int it) {
    return it < IT_KEY && it != MI_RESUME && it != MI_SETTINGS && it != MI_KEYS && it != MI_KEYRESET && it != MI_FGDLL && it != MI_TEXDIR && it != MI_COLRESET && it != MI_QUIT;
}

static const wchar_t *item_help(int it) {
    if (it >= IT_KEY)
        return TR(L"Links steht die Taste der Tastatur, rechts der Knopf am Controller. Drücke Enter und dann die neue Taste oder den neuen Knopf. Esc bricht ab.",
                  L"The keyboard key is on the left, the controller button on the right. Press Enter, then the new key or button. Esc cancels.");
    switch (it) {
    case MI_RESUME: return TR(L"Zurück ins Spiel.", L"Back to the game.");
    case MI_SETTINGS: return TR(L"Bild, Ton, Steuerung und Sprache.", L"Video, audio, controls and language.");
    case MI_KEYS: return TR(L"Gerät und Tasten für jeden Spieler.", L"Device and buttons for each player.");
    case MI_QUIT: return TR(L"Beendet das Spiel. Nicht gespeicherter Fortschritt geht verloren.", L"Closes the game. Progress you have not saved is lost.");
    case MI_RES:
        return TR(L"Wie fein das Spiel gezeichnet wird. Höher ist schärfer, braucht aber mehr von der Grafikkarte. 4x entspricht etwa Full HD, 8x etwa 4K. Menübilder des Spiels werden dadurch nicht schärfer.",
                  L"How finely the game is drawn. Higher is sharper but needs more from the graphics card. 4x is about Full HD, 8x about 4K. The game's own menu pictures do not get sharper.");
    case MI_ASPECT:
        return TR(L"Das Seitenverhältnis des Bildes. 16:10, 3:2 und 4:3 zeigen oben und unten mehr vom Platz. Anzeigen und Menüs werden dabei etwas höher gezogen.",
                  L"The shape of the picture. 16:10, 3:2 and 4:3 show more of the court at the top and bottom. Menus and on-screen displays get slightly taller.");
    case MI_SCALING:
        return TR(L"Wie das Bild ins Fenster passt. Seitenrichtig: ohne Verzerrung. Ganzzahlig: nur ganze Vielfache. Gestreckt: füllt alles aus.",
                  L"How the picture fits the window. Keep aspect: no distortion. Integer steps: whole multiples only. Stretched: fills everything.");
    case MI_FILTER: return TR(L"Wie das Bild vergrößert wird. Scharf: einzelne Bildpunkte. Weich: geglättet. Upscaling mit Schärfung: geglättet und danach nachgeschärft, nur mit der Grafikkarte.",
                  L"How the picture is enlarged. Sharp: single pixels. Smooth: softened. Upscaling with sharpening: softened and then sharpened again, graphics card only.");
    case MI_FULL: return TR(L"Geht auch jederzeit mit F11 oder Alt+Enter.", L"Also works at any time with F11 or Alt+Enter.");
    case MI_SIZE: return TR(L"Größe des Fensters. Im Vollbild ohne Wirkung.", L"Size of the window. Has no effect in fullscreen.");
    case MI_FPS: return TR(L"Zeigt die Bilder pro Sekunde oben links. Das Spiel läuft mit 30.", L"Shows the frames per second at the top left. The game runs at 30.");
    case MI_RENDERER: return TR(L"Die Grafikkarte ist schneller. Software hilft nur bei Problemen. Gilt nach einem Neustart.", L"The graphics card is faster. Software only helps with problems. Takes effect after a restart.");
    case MI_VSYNC:
        return TR(L"Wartet bei jedem Bild auf den Bildschirm. Das verhindert zerrissene Bilder. Wirkt nur mit der Grafikkarte.",
                  L"Waits for the screen with every picture, which prevents tearing. Only works with the graphics card.");
    case MI_LOWER:
        return TR(L"An: Kommt der PC nicht mit, wird nur jedes zweite Bild gezeigt, damit das Spiel nicht langsamer wird. Aus: Jedes Bild wird gezeigt, das Spiel kann dann langsamer laufen.",
                  L"On: if the PC cannot keep up, only every second picture is shown so that the game does not slow down. Off: every picture is shown, and the game may run below full speed.");
    case MI_FASTLOAD:
        return TR(L"Lässt die Wartezeiten beim Laden weg, solange nichts zu hören ist. Nie bei Ton oder in Videos.",
                  L"Leaves out waiting times while the game loads and is silent. Never with sound or during movies.");
    case MI_SHARP:
        return TR(L"Zeichnet Texte des Spiels mit schärferen Kanten. Wirkt ab 2x Auflösung und nur mit der Grafikkarte. Texte, die als fertiges Bild auf der Disc liegen, ändern sich nicht.",
                  L"Draws the game's text with sharper edges. Works from 2x resolution and only with the graphics card. Text that is a finished picture on the disc does not change.");
    case MI_REMASTER:
        return TR(L"Sonne mit echten Schatten, plastische Oberflächen, rundere Formen, Pflanzen im Wind und Glitzern auf dem Wasser. Bisher nur auf dem Platz Laguna Beach, neue Anzeigen nur auf Deutsch. Gilt sofort. Braucht mehr Leistung. Nur mit der Grafikkarte.",
                  L"Sun with real shadows, surfaces with depth, rounder shapes, plants in the wind and glints on the water. So far only on the Laguna Beach court; new displays only in German. Takes effect at once. Needs more power. Graphics card only.");
    case MI_RMLIGHT:
        return TR(L"Für schwächere Grafikkarten: derselbe Neue Look mit etwas gröberen Schatten, Spiegelungen und Rundungen. Gilt sofort. Wirkt nur, wenn der Neue Look an ist.",
                  L"For weaker graphics cards: the same new look with slightly coarser shadows, reflections and curves. Takes effect at once. Only matters while the new look is on.");
    case MI_TEXPACK:
        return TR(L"Zeigt feinere Texturen aus dem Ordner, der darunter steht. Gilt sofort. Es ist kein Paket enthalten, du brauchst ein eigenes. Nur mit der Grafikkarte.",
                  L"Shows finer textures from the folder given below. Takes effect at once. No pack is included, you need your own. Graphics card only.");
    case MI_TEXDIR:
        return TR(L"Wähle den Ordner mit deinen Texturpaketen: ein Paket im PPSSPP-Format (UCES01420) oder den Ordner darüber mit mehreren Paketen, auch PSP\\TEXTURES von PPSSPP. Gilt sofort. Entf stellt „textures“ neben dem Spiel wieder ein.",
                  L"Choose the folder with your texture packs: a pack in the PPSSPP format (UCES01420) or the folder above it with several packs, also PPSSPP's PSP\\TEXTURES. Takes effect at once. Del goes back to “textures” next to the game.");
    case MI_VOL: return TR(L"Lautstärke für alles.", L"Volume of everything.");
    case MI_MUSIC: return TR(L"Lautstärke von Musik, Sprache und Videos.", L"Volume of music, voices and videos.");
    case MI_SFX: return TR(L"Lautstärke der Geräusche, zum Beispiel Ballschläge.", L"Volume of sound effects such as ball hits.");
    case MI_VERSUS:
        return TR(L"Ein zweiter Spieler spielt im Freien Spiel mit. Als Gegner: gegen Spieler 1. Doppel: als Partner: gemeinsam gegen zwei Computergegner. Der Story-Modus bleibt für einen Spieler.",
                  L"A second player joins in Free Play. As opponent: against player 1. Doubles: as partner: together against two computer players. Story mode stays single player.");
    case MI_LANG: return TR(L"Sprache dieses Menüs. Gilt sofort.", L"Language of this menu. Takes effect at once.");
    case MI_GAMELANG: return TR(L"Sprache des Spiels. Das Spiel liest sie nur beim Start, sie gilt also nach einem Neustart.", L"Language of the game. The game reads it only at start, so it takes effect after a restart.");
    case MI_KEYRESET: return TR(L"Setzt Tasten und Knöpfe dieses Spielers zurück.", L"Sets this player's keys and buttons back.");
    case MI_DEV:
        return TR(L"Womit dieser Spieler spielt. Automatisch: Spieler 1 nimmt Tastatur und ersten Controller, Spieler 2 den nächsten. Mit Tastatur für beide hat jeder eigene Tasten (Spieler 2: Ziffernblock).",
                  L"What this player plays with. Automatic: player 1 takes the keyboard and the first controller, player 2 the next one. With the keyboard for both, each has own keys (player 2: number pad).");
    case MI_MSAA:
        return TR(L"Glättet die Treppenstufen an den Kanten von Figuren und Platz. Höher braucht mehr Grafikspeicher. Ab 6x Auflösung höchstens 2x, auf Plätzen im neuen Look höchstens 4x. Nur mit der Grafikkarte.",
                  L"Smooths the jagged edges of players and court. Higher needs more video memory. At most 2x from 6x resolution, at most 4x on courts in the new look. Graphics card only.");
    case MI_FRAMEGEN:
        return TR(L"Berechnet zwischen zwei Bildern weitere (2x: eines, 4x: drei, 8x: sieben), dadurch wirkt die Bewegung flüssiger. Das Bild kommt etwas später an, und es kann kleine Bildfehler geben. Braucht deine eigene Lossless.dll (Programm Lossless Scaling).",
                  L"Computes more pictures between two pictures (2x: one, 4x: three, 8x: seven), so movement looks smoother. The picture arrives slightly later, and there can be small picture errors. Needs your own Lossless.dll (the program Lossless Scaling).");
    case MI_FGLIMIT:
        return TR(L"So viele Bilder pro Sekunde werden höchstens gezeigt. Mit VSync nie mehr, als der Bildschirm anzeigen kann.",
                  L"At most this many pictures per second are shown. With VSync never more than the screen can show.");
    case MI_FGDLL: return TR(L"Wähle die Lossless.dll aus dem Ordner deines gekauften Programms Lossless Scaling.", L"Choose the Lossless.dll from the folder of the Lossless Scaling program you bought.");
    case MI_UP2D:
        return TR(L"Zeichnet Menübilder und Symbole mit glatteren Kanten. Wirkt ab 2x Auflösung und nur mit der Grafikkarte.",
                  L"Draws menu pictures and symbols with smoother edges. Works from 2x resolution and only with the graphics card.");
    case MI_HDR:
        return TR(L"Zeigt helle Stellen wie Himmel und Ball heller. Das Spiel hat keine eigenen HDR-Farben, sie werden hochgerechnet. Braucht einen HDR-Bildschirm und HDR in den Windows-Einstellungen. Gilt nach einem Neustart.",
                  L"Shows bright areas such as sky and ball brighter. The game has no HDR colours of its own, they are computed. Needs an HDR screen and HDR switched on in Windows. Takes effect after a restart.");
    case MI_HDRWHITE: return TR(L"Wie hell normales Weiß mit HDR ist, zum Beispiel in Menüs. Höher macht das ganze Bild heller.", L"How bright normal white is with HDR, for example in menus. Higher makes the whole picture brighter.");
    case MI_HDRGAMUT:
        return TR(L"Nutzt die kräftigeren Farben, die HDR-Bildschirme zeigen können. 0 % zeigt die Farben wie ohne HDR-Ausgabe.",
                  L"Uses the stronger colours HDR screens can show. 0 % shows the colours as without HDR output.");
    case MI_HDRBOOST: return TR(L"Wie viel heller helle Stellen wie Himmel und Wolken werden. 0 % lässt sie wie ohne HDR.", L"How much brighter bright areas such as sky and clouds get. 0 % leaves them as without HDR.");
    case MI_BRIGHT: return TR(L"Macht das ganze Bild heller oder dunkler. Nur mit der Grafikkarte.", L"Makes the whole picture brighter or darker. Graphics card only.");
    case MI_CONTRAST: return TR(L"Unterschied zwischen hell und dunkel. Nur mit der Grafikkarte.", L"Difference between bright and dark. Graphics card only.");
    case MI_SATUR: return TR(L"Wie kräftig die Farben sind. 0 % ist schwarzweiß. Nur mit der Grafikkarte.", L"How strong the colours are. 0 % is black and white. Graphics card only.");
    case MI_BLOOM: return TR(L"Lässt helle Stellen weich leuchten. Nur mit der Grafikkarte.", L"Gives bright areas a soft glow. Graphics card only.");
    case MI_COLRESET: return TR(L"Setzt alle Farbregler zurück.", L"Sets all colour settings back.");
    case MI_FXAA:
        return TR(L"Glättet Kanten im fertigen Bild, auch dort, wo MSAA nicht wirkt, zum Beispiel im Netz und in Blättern. Macht das Bild und Schriften etwas weicher. Nur mit der Grafikkarte.",
                  L"Smooths edges in the finished picture, also where MSAA has no effect, such as the net and leaves. Makes the picture and text slightly softer. Graphics card only.");
    case MI_PLAYER: return TR(L"Wähle, wessen Gerät und Tasten du unten einstellst.", L"Choose whose device and buttons you set below.");
    case MI_ANISO:
        return TR(L"Hält schräg gesehene Flächen wie den Platz schärfer und ruhiger. Nur mit der Grafikkarte.",
                  L"Keeps surfaces seen at an angle, such as the court, sharper and steadier. Graphics card only.");
    }
    return L"";
}

static uint32_t g_disp_fb, g_disp_stride, g_disp_fmt;  // last displayed PSP framebuffer
static int g_force_present;
static void ensure_pixels(void) { if (!g_pixels) g_pixels = malloc((size_t)480 * 8 * 272 * 8 * 4); }  // up to 8x

static int g_pv_capture;
static void menu_open(void) {
    if (g_menu_open) return;
    g_menu_open = 1; g_menu_sel = 0; g_menu_page = PG_PAUSE; g_capture = -1;
    if (g_gpu && g_disp_fb) {  // the menu is drawn over a still of the GPU picture
        ensure_pixels();
        int n = gpu_read_display(g_disp_fb, (int)g_disp_stride, (int)g_disp_fmt, g_pixels);
        if (n) { g_pw = 480 * n; g_ph = 272 * n; }
    }
    g_pv_capture++;
    cursor_update();
    InvalidateRect(g_hwnd, NULL, FALSE);
}
static void menu_close(void) {
    g_menu_open = 0;
    g_capture = -1;
    g_input_block = 1;
    g_force_present = 1;
    cursor_update();
    settings_save();
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void menu_goto(int page) { g_menu_page = page; g_menu_sel = 0; g_capture = -1; }

static void choose_dll(void) {
    char file[260] = "";
    OPENFILENAMEA of = { sizeof(of) };
    of.hwndOwner = g_hwnd;
    of.lpstrFilter = "Lossless.dll\0*.dll\0";
    of.lpstrFile = file;
    of.nMaxFile = sizeof(file);
    of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameA(&of)) return;
    strcpy(g_cfg.fg_dll, file);
    if (!g_cfg.framegen) g_cfg.framegen = 1;
    timeBeginPeriod(1);
    if (g_gpu) fg_retry();
}

// the folder dialog of Windows; ole32 is loaded by hand, the setup links without it
static void choose_textures(void) {
    static const GUID cls = { 0xDC1C5A9C, 0xE88A, 0x4DDE, { 0xA5, 0xA1, 0x60, 0xF8, 0x2A, 0x20, 0xAE, 0xF7 } };  // FileOpenDialog
    static const GUID iid = { 0xD57C7288, 0xD4AD, 0x4768, { 0xBE, 0x02, 0x9D, 0x96, 0x95, 0x32, 0xD9, 0x60 } };  // IFileOpenDialog
    HMODULE ole = LoadLibraryA("ole32.dll");
    HRESULT (WINAPI *init)(void *, DWORD) = (void *)GetProcAddress(ole, "CoInitializeEx");
    HRESULT (WINAPI *make)(const GUID *, void *, DWORD, const GUID *, void **) = (void *)GetProcAddress(ole, "CoCreateInstance");
    void (WINAPI *mfree)(void *) = (void *)GetProcAddress(ole, "CoTaskMemFree");
    void (WINAPI *done)(void) = (void *)GetProcAddress(ole, "CoUninitialize");
    if (!init || !make || !mfree || !done) return;
    HRESULT in = init(NULL, COINIT_APARTMENTTHREADED);
    IFileOpenDialog *d = NULL;
    IShellItem *it = NULL;
    wchar_t *path = NULL;
    if (SUCCEEDED(make(&cls, NULL, CLSCTX_INPROC_SERVER, &iid, (void **)&d))) {
        DWORD o = 0;
        d->lpVtbl->GetOptions(d, &o);
        d->lpVtbl->SetOptions(d, o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR);
        d->lpVtbl->SetTitle(d, TR(L"Ordner mit Texturpaketen auswählen", L"Choose the folder with texture packs"));
        if (SUCCEEDED(d->lpVtbl->Show(d, g_hwnd)) && SUCCEEDED(d->lpVtbl->GetResult(d, &it))) {
            it->lpVtbl->GetDisplayName(it, SIGDN_FILESYSPATH, &path);
            it->lpVtbl->Release(it);
        }
        d->lpVtbl->Release(d);
    }
    if (path) {
        char p[260];
        BOOL lost = FALSE;
        int n = WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, path, -1, p, sizeof(p), NULL, &lost);
        if (n > 0 && !lost) {
            strcpy(g_cfg.tex_dir, p);
            g_cfg.texpack = 1;
            gpu_texpack_folder();
        } else MessageBoxW(g_hwnd, TR(L"Dieser Ordner hat einen Namen, den das Spiel nicht lesen kann. Bitte nimm einen anderen.", L"The game cannot read the name of this folder. Please use another one."), L"Everybody's Tennis Recomp", MB_ICONINFORMATION);
        mfree(path);
    }
    if (SUCCEEDED(in)) done();
}
static void textures_default(void) {
    if (!g_cfg.tex_dir[0]) return;
    g_cfg.tex_dir[0] = 0;
    gpu_texpack_folder();
}

// dir: -1 left, +1 right, 0 confirm
static void menu_change(int dir) {
    int step = dir ? dir : 1, it = menu_item();
    if (it >= IT_KEY) { if (!dir) g_capture = it - IT_KEY; return; }
    switch (it) {
    case MI_RESUME: if (!dir) menu_close(); break;
    case MI_SETTINGS: if (!dir) menu_goto(PG_VIDEO); break;
    case MI_KEYS: if (!dir) menu_goto(PG_CONTROLS); break;
    case MI_KEYRESET: if (!dir) controls_default(menu_player()); break;
    case MI_VERSUS: g_cfg.versus = (g_cfg.versus + 3 + step) % 3; break;
    case MI_RENDERER: g_cfg.renderer = !g_cfg.renderer; break;
    case MI_RES:
        g_cfg.res = dir ? clampv(g_cfg.res + dir, 1, render_max_resolution()) : (g_cfg.res % render_max_resolution()) + 1;
        render_set_resolution(g_cfg.res);
        break;
    case MI_FILTER: g_cfg.filter = (g_cfg.filter + 3 + step) % 3; break;
    case MI_MSAA: g_cfg.msaa = (g_cfg.msaa + 4 + step) % 4; break;
    case MI_ANISO: g_cfg.aniso = (g_cfg.aniso + 5 + step) % 5; break;
    case MI_FRAMEGEN:
        g_cfg.framegen = (g_cfg.framegen + 4 + step) % 4;
        if (g_cfg.framegen) timeBeginPeriod(1);
        if (g_cfg.framegen && g_gpu) fg_retry();
        break;
    case MI_FGLIMIT: g_cfg.fg_limit = (g_cfg.fg_limit + 4 + step) % 4; break;
    case MI_FGDLL: if (!dir) choose_dll(); break;
    case MI_TEXDIR: if (!dir) choose_textures(); break;
    case MI_REMASTER: g_cfg.remaster = !g_cfg.remaster; break;
    case MI_RMLIGHT: g_cfg.remaster_light = !g_cfg.remaster_light; break;
    case MI_UP2D: g_cfg.up2d = !g_cfg.up2d; break;
    case MI_HDR: g_cfg.hdr = !g_cfg.hdr; break;
    case MI_HDRWHITE: g_cfg.hdr_white = step < 0 && g_cfg.hdr_white <= 80 ? 0 : !g_cfg.hdr_white ? (step > 0 ? 80 : 0) : clampv(g_cfg.hdr_white + step * 20, 80, 400); break;
    case MI_HDRGAMUT: g_cfg.hdr_gamut = clampv(g_cfg.hdr_gamut + step * 10, 0, 100); break;
    case MI_HDRBOOST: g_cfg.hdr_boost = clampv(g_cfg.hdr_boost + step * 10, 0, 100); break;
    case MI_BRIGHT: g_cfg.bright = clampv(g_cfg.bright + step * 5, 50, 150); break;
    case MI_CONTRAST: g_cfg.contrast = clampv(g_cfg.contrast + step * 5, 50, 150); break;
    case MI_SATUR: g_cfg.satur = clampv(g_cfg.satur + step * 10, 0, 200); break;
    case MI_BLOOM: g_cfg.bloom = clampv(g_cfg.bloom + step * 10, 0, 100); break;
    case MI_COLRESET: if (!dir) { g_cfg.bright = g_cfg.contrast = g_cfg.satur = 100; g_cfg.bloom = 0; g_cfg.hdr_white = 0; g_cfg.hdr_gamut = 20; g_cfg.hdr_boost = 60; } break;
    case MI_FXAA: g_cfg.fxaa = !g_cfg.fxaa; break;
    case MI_PLAYER: g_ctl_player = !g_ctl_player; break;
    case MI_DEV: device_step(menu_player(), step); break;
    case MI_SCALING: g_cfg.scaling = (g_cfg.scaling + 3 + step) % 3; break;
    case MI_ASPECT: g_cfg.aspect = (g_cfg.aspect + 5 + step) % 5; aspect_apply(); apply_window_size(); break;
    case MI_SIZE:
        g_cfg.scale = dir ? clampv(g_cfg.scale + dir, 1, 6) : (g_cfg.scale % 6) + 1;
        apply_window_size();
        break;
    case MI_FULL: set_fullscreen(!g_fullscreen); break;
    case MI_FPS: g_cfg.show_fps = !g_cfg.show_fps; break;
    case MI_VSYNC: g_cfg.vsync = !g_cfg.vsync; break;
    case MI_LOWER: g_cfg.lower = !g_cfg.lower; break;
    case MI_FASTLOAD: g_cfg.fastload = !g_cfg.fastload; break;
    case MI_SHARP: g_cfg.sharp = !g_cfg.sharp; break;
    case MI_TEXPACK:  // a pack may have been copied in the meantime
        if (gpu_texpack_state(0) == 1) g_cfg.texpack = !g_cfg.texpack;
        else if (gpu_texpack_state(1) == 1) g_cfg.texpack = 1;
        break;
    case MI_VOL: g_cfg.vol_master = clampv(g_cfg.vol_master + step * 10, 0, 200); break;
    case MI_MUSIC: g_cfg.vol_music = clampv(g_cfg.vol_music + step * 10, 0, 200); break;
    case MI_SFX: g_cfg.vol_sfx = clampv(g_cfg.vol_sfx + step * 10, 0, 200); break;
    case MI_LANG: g_cfg.ui_lang = !g_cfg.ui_lang; update_title(); break;
    case MI_GAMELANG: g_cfg.game_lang = (g_cfg.game_lang + 6 + step) % 6; break;
    case MI_QUIT: if (!dir) g_closed = 1; break;
    }
}

static void menu_back(void) {
    if (g_capture >= 0) g_capture = -1;
    else if (g_menu_page != PG_PAUSE) { g_menu_page = PG_PAUSE; g_menu_sel = 1; }  // "Settings"
    else menu_close();
}
static void menu_nav(int d) { int n = menu_count(); g_menu_sel = (g_menu_sel + n + d) % n; }
static void menu_tab(int d) {
    if (g_menu_page == PG_PAUSE || g_capture >= 0) return;
    menu_goto(1 + (g_menu_page - 1 + PG_COUNT - 1 + d) % (PG_COUNT - 1));
}

// the new controller button belongs to one PSP button only
static void capture_pad(uint32_t bit) {
    int p = menu_player();
    for (int b = 0; b < PB_COUNT; b++) g_cfg.pad[p][b] &= ~bit;
    g_cfg.pad[p][g_capture] = bit;
    g_capture = -1;
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void menu_key(int vk) {
    if (g_capture >= 0) {
        if (vk != VK_ESCAPE) {
            // a key belongs to one button only
            int p = menu_player();
            for (int b = 0; b < PB_COUNT; b++)
                for (int k = 0; k < 2; k++)
                    if (g_cfg.keys[p][b][k] == vk) g_cfg.keys[p][b][k] = 0;
            g_cfg.keys[p][g_capture][0] = vk;
            g_cfg.keys[p][g_capture][1] = 0;
        }
        g_capture = -1;
    } else switch (vk) {
        case VK_UP: menu_nav(-1); break;
        case VK_DOWN: menu_nav(1); break;
        case VK_LEFT: menu_change(-1); break;
        case VK_RIGHT: menu_change(1); break;
        case 'Q': case VK_PRIOR: menu_tab(-1); break;
        case 'E': case VK_NEXT: case VK_TAB: menu_tab(1); break;
        case VK_RETURN: case VK_SPACE: case 'K': menu_change(0); break;
        case VK_ESCAPE: case VK_F1: case VK_BACK: menu_back(); break;
        case VK_DELETE: if (menu_item() == MI_TEXDIR) textures_default(); break;
        default: break;
        }
    InvalidateRect(g_hwnd, NULL, FALSE);
}

// ---------------------------------------------------------------- mouse: the areas of the last drawing

typedef struct { RECT r; int row, dir, tab; } HitArea;  // row >= 0: list row (dir as in menu_change); tab > 0: settings tab
static HitArea g_hit[64];
static int g_nhit;
static float g_hit_y0 = -1e9f, g_hit_y1 = 1e9f;  // visible part of a scrolled list
static void hit_add(float x, float y, float w, float h, int row, int dir, int tab) {
    if (y < g_hit_y0) { h -= g_hit_y0 - y; y = g_hit_y0; }
    if (y + h > g_hit_y1) h = g_hit_y1 - y;
    if (g_nhit >= 64 || h <= 0) return;
    HitArea a = { { (int)x, (int)y, (int)(x + w), (int)(y + h) }, row, dir, tab };
    g_hit[g_nhit++] = a;
}
static const HitArea *hit_test(int x, int y) {  // later areas (arrows) lie on top of earlier ones (rows)
    POINT p = { x, y };
    for (int i = g_nhit - 1; i >= 0; i--) if (PtInRect(&g_hit[i].r, p)) return &g_hit[i];
    return NULL;
}
static void menu_mouse_move(int x, int y) {
    static int lx = -1, ly = -1;
    if (g_capture >= 0 || (x == lx && y == ly)) return;  // Windows also sends moves when nothing moved
    lx = x; ly = y;
    const HitArea *a = hit_test(x, y);
    if (a && a->row >= 0 && a->row != g_menu_sel) { g_menu_sel = a->row; InvalidateRect(g_hwnd, NULL, FALSE); }
}
static void menu_mouse_click(int x, int y) {
    const HitArea *a = hit_test(x, y);
    if (g_capture >= 0) g_capture = -1;
    else if (a && a->tab) menu_goto(a->tab);
    else if (a && a->row >= 0 && a->row < menu_count()) { g_menu_sel = a->row; menu_change(a->dir); }
    InvalidateRect(g_hwnd, NULL, FALSE);
}

// ---------------------------------------------------------------- drawing

#define C_COURT  0xF20B5D4Bu   // ARGB
#define C_COURT2 0xFF08463Au
#define C_LINE   0xFFFFFFFFu
#define C_BALL   0xFFD9F03Au
#define C_PAPER  0xFFF7FAF4u
#define C_INK    0xFF12352Du
#define C_INK2   0xFF56706Au
#define C_CLAY   0xFFD9643Au

static GpGraphics *g_gp;
static float g_u;  // drawing unit: 1 at a 960x544 window

static void fill_rect(uint32_t col, float x, float y, float w, float h) {
    GpSolidFill *b;
    GdipCreateSolidFill(col, &b);
    GdipFillRectangle(g_gp, (GpBrush *)b, x, y, w, h);
    GdipDeleteBrush((GpBrush *)b);
}
static void fill_round(uint32_t col, float x, float y, float w, float h, float r) {
    GpPath *p;
    GpSolidFill *b;
    float d = r * 2;
    if (d > h) d = h;
    if (d > w) d = w;
    GdipCreatePath(FillModeAlternate, &p);
    GdipAddPathArc(p, x, y, d, d, 180, 90);
    GdipAddPathArc(p, x + w - d, y, d, d, 270, 90);
    GdipAddPathArc(p, x + w - d, y + h - d, d, d, 0, 90);
    GdipAddPathArc(p, x, y + h - d, d, d, 90, 90);
    GdipClosePathFigure(p);
    GdipCreateSolidFill(col, &b);
    GdipFillPath(g_gp, (GpBrush *)b, p);
    GdipDeleteBrush((GpBrush *)b);
    GdipDeletePath(p);
}
static void draw_line(uint32_t col, float w, float x0, float y0, float x1, float y1) {
    GpPen *p;
    GdipCreatePen1(col, w, UnitPixel, &p);
    GdipDrawLine(g_gp, p, x0, y0, x1, y1);
    GdipDeletePen(p);
}
static void draw_arc(uint32_t col, float w, float x, float y, float d, float a0, float sweep) {
    GpPen *p;
    GdipCreatePen1(col, w, UnitPixel, &p);
    GdipDrawArc(g_gp, p, x, y, d, d, a0, sweep);
    GdipDeletePen(p);
}
static void fill_tri(uint32_t col, float x0, float y0, float x1, float y1, float x2, float y2) {
    GpSolidFill *b;
    GpPointF pt[3] = { { x0, y0 }, { x1, y1 }, { x2, y2 } };
    GdipCreateSolidFill(col, &b);
    GdipFillPolygon(g_gp, (GpBrush *)b, pt, 3, FillModeAlternate);
    GdipDeleteBrush((GpBrush *)b);
}
// a tennis ball: circle with the two seams
static void draw_ball(float x, float y, float d) {
    GpSolidFill *b;
    GdipCreateSolidFill(C_BALL, &b);
    GdipFillEllipse(g_gp, (GpBrush *)b, x, y, d, d);
    GdipDeleteBrush((GpBrush *)b);
    GpPath *p;
    GdipCreatePath(FillModeAlternate, &p);
    GdipAddPathEllipse(p, x, y, d, d);
    GdipSetClipPath(g_gp, p, CombineModeReplace);
    draw_arc(C_LINE, d * 0.075f, x - d * 0.72f, y, d, -60, 120);
    draw_arc(C_LINE, d * 0.075f, x + d * 0.72f, y, d, 120, 120);
    GdipResetClip(g_gp);
    GdipDeletePath(p);
}

enum { AL_LEFT, AL_CENTER, AL_RIGHT };
// draws one line (wrap = 0: shortened with an ellipsis) or a paragraph
static void text(const wchar_t *s, float size, int bold, uint32_t col, float x, float y, float w, float h, int align, int wrap) {
    GpFontFamily *fam = NULL;
    GpFont *font = NULL;
    GpSolidFill *b;
    GpStringFormat *sf;
    if (GdipCreateFontFamilyFromName(bold ? L"Segoe UI Semibold" : L"Segoe UI", NULL, &fam) != Ok &&
        GdipGetGenericFontFamilySansSerif(&fam) != Ok) return;
    GdipCreateFont(fam, size, FontStyleRegular, UnitPixel, &font);
    GdipCreateSolidFill(col, &b);
    GdipCreateStringFormat(wrap ? 0 : StringFormatFlagsNoWrap, 0, &sf);
    GdipSetStringFormatAlign(sf, align == AL_LEFT ? StringAlignmentNear : align == AL_CENTER ? StringAlignmentCenter : StringAlignmentFar);
    GdipSetStringFormatLineAlign(sf, wrap ? StringAlignmentNear : StringAlignmentCenter);
    GdipSetStringFormatTrimming(sf, StringTrimmingEllipsisCharacter);
    GpRectF r = { x, y, w, h };
    if (font) GdipDrawString(g_gp, s, -1, font, &r, sf, (GpBrush *)b);
    GdipDeleteStringFormat(sf);
    GdipDeleteBrush((GpBrush *)b);
    if (font) GdipDeleteFont(font);
    GdipDeleteFontFamily(fam);
}
static float text_width(const wchar_t *s, float size, int bold) {
    GpFontFamily *fam = NULL;
    GpFont *font = NULL;
    GpRectF in = { 0, 0, 10000, 1000 }, out = { 0 };
    if (GdipCreateFontFamilyFromName(bold ? L"Segoe UI Semibold" : L"Segoe UI", NULL, &fam) != Ok &&
        GdipGetGenericFontFamilySansSerif(&fam) != Ok) return 0;
    GdipCreateFont(fam, size, FontStyleRegular, UnitPixel, &font);
    if (font) { GdipMeasureString(g_gp, s, -1, font, &in, NULL, &out, NULL, NULL); GdipDeleteFont(font); }
    GdipDeleteFontFamily(fam);
    return out.Width;
}

static void row_text(int it, wchar_t *l, wchar_t *v, int n) {
    v[0] = 0;
    if (it >= IT_KEY) {
        int b = it - IT_KEY, p = menu_player();
        wchar_t a[40], c[40], m[48];
        wcsncpy(l, g_btn_name[g_cfg.ui_lang][b], n);
        if (g_capture == b) { wcsncpy(v, TR(L"Taste oder Knopf drücken …", L"Press a key or button …"), n); return; }
        key_label(g_cfg.keys[p][b][0], a, 40);
        key_label(g_cfg.keys[p][b][1], c, 40);
        pad_map_text(g_cfg.pad[p][b], m, 48);
        if (g_cfg.keys[p][b][1]) swprintf(v, n, L"%ls / %ls   ·   %ls", a, c, m); else swprintf(v, n, L"%ls   ·   %ls", a, m);
    } else item_text(it, l, v, n);
}

// a switch as in Windows 11: a pill with a knob, left = off, right = on
static void draw_switch(float x, float y, float w, float h, int on, int sel) {
    float d = h * (on ? 0.64f : 0.54f), m = (h - d) / 2;
    if (on) fill_round(0xFF0B5D4Bu, x, y, w, h, h / 2);
    else {  // only an outline
        float b = h * 0.08f;
        fill_round(sel ? C_INK : C_INK2, x, y, w, h, h / 2);
        fill_round(sel ? C_BALL : C_PAPER, x + b, y + b, w - 2 * b, h - 2 * b, (h - 2 * b) / 2);
    }
    fill_round(on ? C_BALL : sel ? C_INK : C_INK2, on ? x + w - d - m : x + m, y + m, d, d, d / 2);
}

// one list row; dark: on the green panel, otherwise on paper
static void draw_row(int row, int it, float x, float y, float w, float h, float size, int dark) {
    int sel = row == g_menu_sel;
    wchar_t l[128], v[160];
    row_text(it, l, v, 128);
    uint32_t fg = dark ? C_LINE : C_INK, fg2 = dark ? 0xFFCFE6DDu : C_INK2;
    if (sel) {
        fill_round(C_BALL, x, y + h * 0.04f, w, h * 0.92f, h * 0.3f);
        fg = fg2 = C_INK;
    } else if (it == MI_QUIT) fg = dark ? 0xFFFFB59Au : C_CLAY;
    if (it == MI_TEXPACK && !sel && gpu_texpack_state(0) != 1) fg = fg2 = 0xFF9DAFA8u;  // nothing to switch
    hit_add(x, y, w, h, row, 0, 0);
    float pad = h * 0.42f;
    if (!v[0]) { text(l, size, dark || sel, fg, x + pad, y, w - 2 * pad, h, AL_LEFT, 0); return; }
    float lw = text_width(l, size, dark || sel) + size * 0.5f;
    text(l, size, dark || sel, fg, x + pad, y, lw, h, AL_LEFT, 0);
    float right = x + w - pad, arrow = h * 0.16f, cy = y + h / 2;
    int on = 0;
    if (item_toggle(it, &on) && !dark) {
        float sh = h * 0.46f, sw = sh * 2.0f;
        draw_switch(right - sw, cy - sh / 2, sw, sh, on, sel);
        text(v, size, 0, fg2, x + pad + lw, y, right - sw - size * 0.8f - (x + pad + lw), h, AL_RIGHT, 0);
        return;
    }
    if (it == MI_SIZE && g_fullscreen && !sel) fg2 = 0xFFB4C2BCu;  // no effect in fullscreen
    if (item_has_value(it)) {
        float slot = h * 0.75f;
        if (sel) {
            fill_tri(C_INK, right, cy, right - arrow * 1.3f, cy - arrow, right - arrow * 1.3f, cy + arrow);
            hit_add(right - slot + pad, y, slot, h, row, 1, 0);
        }
        right -= arrow * 2.2f;
        int vol = it == MI_VOL || it == MI_MUSIC || it == MI_SFX;
        float avail = right - (x + pad + lw) - arrow * 2.6f, vw = text_width(v, size, 0) + size * 0.4f;
        if (vw > avail) vw = avail;
        if (vol) {  // bar from 0 to 200 %
            int pct = it == MI_VOL ? g_cfg.vol_master : it == MI_MUSIC ? g_cfg.vol_music : g_cfg.vol_sfx;
            float bw = w * 0.30f, bh = h * 0.16f, tw = size * 3.6f;
            vw = bw + tw;
            fill_round(sel ? 0x50123529u : 0x30123529u, right - vw, cy - bh / 2, bw, bh, bh / 2);
            if (pct) fill_round(sel ? C_INK : C_COURT, right - vw, cy - bh / 2, bw * pct / 200.0f, bh, bh / 2);
            text(v, size, 0, fg2, right - tw, y, tw, h, AL_RIGHT, 0);
        } else text(v, size, 0, fg2, right - vw, y, vw, h, AL_RIGHT, 0);
        if (sel) {
            float ax = right - vw - arrow * 0.8f;
            fill_tri(C_INK, ax - arrow * 1.3f, cy, ax, cy - arrow, ax, cy + arrow);
            hit_add(ax - slot, y, slot + arrow, h, row, -1, 0);
        }
    } else text(v, size, 0, fg2, x + pad + lw, y, right - (x + pad + lw), h, AL_RIGHT, 0);
}

// a key cap with its meaning; returns the x behind it
static float draw_hint(const wchar_t *key, const wchar_t *what, float x, float y, float size, uint32_t fg, uint32_t cap, uint32_t capfg) {
    float kw = text_width(key, size, 1) + size * 0.7f, h = size * 1.7f;
    fill_round(cap, x, y, kw, h, h * 0.25f);
    text(key, size, 1, capfg, x, y, kw, h, AL_CENTER, 0);
    float ww = text_width(what, size, 0) + size * 0.3f;
    text(what, size, 0, fg, x + kw + size * 0.25f, y, ww, h, AL_LEFT, 0);
    return x + kw + ww + size * 1.1f;
}

static void draw_pause(float cw, float ch) {
    float u = g_u, pw = 470 * u;
    if (pw > cw) pw = cw;
    // green court panel with a white sideline
    fill_rect(C_COURT, 0, 0, pw, ch);
    fill_rect(C_LINE, pw - 10 * u, 0, 3 * u, ch);
    float oy = (ch - 544 * u) / 2, x = 36 * u, w = pw - 82 * u;
    draw_ball(x, oy + 30 * u, 42 * u);
    text(TR(L"PAUSE", L"PAUSED"), 13 * u, 1, C_BALL, x + 52 * u, oy + 26 * u, w, 20 * u, AL_LEFT, 0);
    text(L"Everybody's Tennis", 30 * u, 1, C_LINE, x + 51 * u, oy + 42 * u, w - 20 * u, 40 * u, AL_LEFT, 0);
    draw_line(0x80FFFFFFu, 1.5f * u, x, oy + 92 * u, x + w, oy + 92 * u);
    const int *it = page_items();
    float y = oy + 106 * u;
    for (int i = 0; it[i] >= 0; i++) {
        int quick = it[i] == MI_RES || it[i] == MI_ASPECT || it[i] == MI_VERSUS;
        if (it[i] == MI_RES) {
            y += 12 * u;
            text(TR(L"SCHNELL EINSTELLEN", L"QUICK SETTINGS"), 11.5f * u, 1, C_BALL, x + 12 * u, y, w, 20 * u, AL_LEFT, 0);
            y += 22 * u;
        }
        if (it[i] == MI_QUIT) y += 14 * u;
        float h = (quick ? 36 : 42) * u;
        draw_row(i, it[i], x, y, w, h, (quick ? 15 : 20) * u, 1);
        y += h;
    }
    text(item_help(menu_item()), 13 * u, 0, 0xFFE3F1EBu, x + 12 * u, oy + 440 * u, w - 12 * u, 58 * u, AL_LEFT, 1);
    float hx = x + 12 * u, hy = oy + 502 * u;
    hx = draw_hint(L"Enter / A", TR(L"Wählen", L"Select"), hx, hy, 12 * u, C_LINE, C_COURT2, C_LINE);
    hx = draw_hint(L"← →", TR(L"Ändern", L"Change"), hx, hy, 12 * u, C_LINE, C_COURT2, C_LINE);
    draw_hint(L"Esc / B", TR(L"Weiter", L"Resume"), hx, hy, 12 * u, C_LINE, C_COURT2, C_LINE);
    if (cw - pw > 330 * u) {  // note on the right, over the darkened picture
        float nx = cw - 320 * u;
        text(L"UCES01420", 12 * u, 0, C_LINE, nx, ch - 62 * u, 300 * u, 18 * u, AL_RIGHT, 0);
        text(TR(L"Inoffizielles Fanprojekt, nicht mit Sony verbunden.", L"Unofficial fan project, not affiliated with Sony."), 11.5f * u, 0,
             0xFFD8DEDBu, nx, ch - 42 * u, 300 * u, 18 * u, AL_RIGHT, 0);
    }
}

#include "menu_preview.inc"

static void draw_settings(float cw, float ch) {
    float u = g_u, ox = (cw - 960 * u) / 2, oy = (ch - 544 * u) / 2;
    fill_rect(C_PAPER, 0, 0, cw, ch);
    // green header with the tabs
    fill_rect(0xFF0B5D4Bu, 0, 0, cw, oy + 82 * u);
    fill_rect(C_LINE, 0, oy + 74 * u, cw, 2.5f * u);
    draw_ball(ox + 28 * u, oy + 20 * u, 36 * u);
    text(TR(L"Einstellungen", L"Settings"), 26 * u, 1, C_LINE, ox + 72 * u, oy + 16 * u, 200 * u, 44 * u, AL_LEFT, 0);
    float x = ox + 292 * u;
    for (int pg = 1; pg < PG_COUNT; pg++) {
        const wchar_t *n = tab_name(pg);
        float w = text_width(n, 16 * u, 1) + 28 * u;
        if (pg == g_menu_page) fill_round(C_BALL, x, oy + 22 * u, w, 34 * u, 17 * u);
        text(n, 16 * u, 1, pg == g_menu_page ? C_INK : C_LINE, x, oy + 22 * u, w, 34 * u, AL_CENTER, 0);
        hit_add(x, oy + 14 * u, w, 50 * u, -1, 0, pg);
        x += w + 4 * u;
    }
    // the list on the left
    const int *it = page_items();
    int n = menu_count();
    float top = oy + 92 * u, lx = ox + 28 * u, lw = 560 * u, view = 402 * u, h = 38 * u, head = 34 * u;
    float total = 0, sel_y0 = 0, sel_y1 = 0;
    for (int i = 0; i < n; i++) {
        float y0 = total;
        if (item_section(it[i])) total += head;
        if (i == g_menu_sel) { sel_y0 = y0; sel_y1 = total + h; }  // with its heading, so that this comes into view too
        total += h;
    }
    // the selected row stays in view
    static float scroll;  // in units of u
    static int scroll_page = -1;
    if (scroll_page != g_menu_page * 10 + g_ctl_player) { scroll_page = g_menu_page * 10 + g_ctl_player; if (!g_menu_sel) scroll = 0; }
    float sc = scroll * u, maxs = total > view ? total - view : 0;
    if (sel_y1 > sc + view) sc = sel_y1 - view;
    if (sel_y0 < sc) sc = sel_y0;
    if (sc > maxs) sc = maxs;
    if (sc < 0) sc = 0;
    scroll = sc / u;
    GdipSetClipRect(g_gp, 0, top, cw, view, CombineModeReplace);
    g_hit_y0 = top;
    g_hit_y1 = top + view;
    float y = top - sc, size = 14.5f * u;
    for (int i = 0; i < n; i++) {
        const wchar_t *sec = item_section(it[i]);
        if (sec) {
            if (y + head > top && y < top + view) {
                float tw = text_width(sec, 12.5f * u, 1);
                text(sec, 12.5f * u, 1, 0xFF0B5D4Bu, lx + 12 * u, y + 8 * u, lw, 22 * u, AL_LEFT, 0);
                draw_line(0x660B5D4Bu, 1.5f * u, lx + 20 * u + tw, y + 20 * u, lx + lw - 12 * u, y + 20 * u);
            }
            y += head;
        }
        if (y + h > top && y < top + view) draw_row(i, it[i], lx, y, lw, h, size, 0);
        y += h;
    }
    g_hit_y0 = -1e9f;
    g_hit_y1 = 1e9f;
    GdipResetClip(g_gp);
    if (maxs > 0) {  // scroll bar
        float bh = view * view / total, bx = lx + lw + 6 * u;
        fill_round(0x220B5D4Bu, bx, top, 5 * u, view, 2.5f * u);
        fill_round(0xFF0B5D4Bu, bx, top + (view - bh) * sc / maxs, 5 * u, bh, 2.5f * u);
    }
    top = oy + 98 * u;
    // the explanation on the right, with a preview where one helps
    float cx = ox + 612 * u, cwid = 320 * u, chgt = 394 * u;
    fill_round(0xFFE4F0E6u, cx, top, cwid, chgt, 14 * u);
    wchar_t l[128], v[160];
    row_text(menu_item(), l, v, 128);
    text(l, 20 * u, 1, 0xFF0B5D4Bu, cx + 18 * u, top + 12 * u, cwid - 30 * u, 34 * u, AL_LEFT, 0);
    fill_round(0xFF2E8B6Fu, cx + 21 * u, top + 48 * u, 44 * u, 4 * u, 2 * u);
    if (v[0]) text(v, 14 * u, 1, C_INK2, cx + 18 * u, top + 58 * u, cwid - 30 * u, 24 * u, AL_LEFT, 0);
    float ty = top + (v[0] ? 88 : 62) * u, tw = cwid - 34 * u, hh = pv_text_height(item_help(menu_item()), 14.5f * u, tw) + 4 * u;
    text(item_help(menu_item()), 14.5f * u, 0, C_INK, cx + 18 * u, ty, tw, hh, AL_LEFT, 1);
    draw_preview(menu_item(), cx + 21 * u, ty + hh + 8 * u, cwid - 42 * u, top + chgt - 6 * u);
    // key hints
    float hx = ox + 36 * u, hy = oy + 506 * u;
    hx = draw_hint(L"Enter / A", TR(L"Wählen", L"Select"), hx, hy, 12.5f * u, C_INK, 0xFFD5E5DAu, C_INK);
    hx = draw_hint(L"← →", TR(L"Ändern", L"Change"), hx, hy, 12.5f * u, C_INK, 0xFFD5E5DAu, C_INK);
    hx = draw_hint(L"Q E / L R", TR(L"Reiter", L"Tab"), hx, hy, 12.5f * u, C_INK, 0xFFD5E5DAu, C_INK);
    hx = draw_hint(L"Esc / B", TR(L"Zurück", L"Back"), hx, hy, 12.5f * u, C_INK, 0xFFD5E5DAu, C_INK);
    draw_hint(L"Start", TR(L"Weiterspielen", L"Resume"), hx, hy, 12.5f * u, C_INK, 0xFFD5E5DAu, C_INK);
}

static int gdip_start(void) {
    static ULONG_PTR token;
    if (!token) {
        GdiplusStartupInput in = { 0 };
        in.GdiplusVersion = 1;
        if (GdiplusStartup(&token, &in, NULL) != Ok) token = 0;
    }
    return token != 0;
}
static void draw_menu(HDC dc, int cw, int ch) {
    if (!gdip_start()) return;
    if (GdipCreateFromHDC(dc, &g_gp) != Ok) return;
    GdipSetSmoothingMode(g_gp, SmoothingModeAntiAlias);
    GdipSetTextRenderingHint(g_gp, TextRenderingHintAntiAlias);
    g_u = cw / 960.0f < ch / 544.0f ? cw / 960.0f : ch / 544.0f;
    g_nhit = 0;
    if (g_menu_page == PG_PAUSE) {
        fill_rect(0x70000000u, 0, 0, (float)cw, (float)ch);
        draw_pause((float)cw, (float)ch);
    } else draw_settings((float)cw, (float)ch);
    GdipDeleteGraphics(g_gp);
    g_gp = NULL;
}
