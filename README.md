# Everybody's Tennis Recomp

**English** · [Deutsch](README.de.md)

A static recompilation of the PSP game *Everybody's Tennis* (European version, UCES01420) for Windows and Android, also known as *Hot Shots Tennis: Get a Grip*.
On Windows, the game's MIPS code is translated to C ahead of time and compiled into a native program. On Android, the app
translates it to ARM code when the game starts. No emulator is running.

> **No game data is included.** You need your own copy of the game. The setup (Windows) or the app (Android)
> takes an image of your UMD, decrypts the program from it and translates it on your own device.
>
> Unofficial fan project. Not affiliated with or endorsed by Sony Interactive Entertainment.

![Laguna Beach: PSP original on the left, new look with HD textures on the right](docs/bilder/platz-1.jpg)

## Features

- Story mode, free play, menus, music, voices, videos and saving work
- **New look** (optional, so far for the court Laguna Beach and Amorette): real sunlight and shadows, reflections in the water,
  rounder shapes, newly designed plants, furniture, outfits, racket and displays ([pictures](#new-look))
- **Internal resolution up to 8x** (3840×2176, 4K) with the Vulkan renderer, software renderer as a fallback
- **Picture formats** 16:9 (original), 16:10, 3:2, 4:3 and 19.5:9 – the 3D camera shows more at the top and bottom
  instead of black bars ("Vert+", like the 3:2 CWCheat)
- **Two players on one PC** in free play: player 2 takes over the computer opponent, or plays at your side
  in doubles against two computer players
- Keyboard and controllers: Xbox (XInput), DualSense, DualSense Edge and DualShock 4 (USB or Bluetooth, no
  extra software)
- **HDR**, anti-aliasing, colour settings and sharper scaling; generated pictures with your own `Lossless.dll`
- **Jun from the PS2 version** as an additional character, made from your own PS2 disc (optional, Windows and Android)
- **Import your saves** from a PSP or from PPSSPP
- Menus in German or English, game language English, French, Spanish, German or Italian
- Fullscreen, window sizes, sharp or smooth scaling, volume controls, fast loading, key remapping

## Requirements

- Windows 10 or 11, 64-bit
- For Android: see [Android](#android)
- A graphics card with Vulkan and a current driver. Without Vulkan only the slow software renderer works
- About 2.3 GB of free disk space during installation (1.7 GB afterwards), 4 GB RAM
- An image of **your own** *Everybody's Tennis* UMD, European version **UCES01420**, as `.iso` or `.chd`.
  You can dump your UMD with a PSP running custom firmware. The North American *Hot Shots Tennis: Get a
  Grip* and the Japanese version are different programs and are not supported.
- Optional, only for Jun: an image (`.iso` or `.chd`) of **your own** PS2 disc of *Everybody's Tennis*, European version **SCES-54535**

## Installation

1. Download `EverybodysTennisRecomp-Setup-<version>.exe` from the [Releases](../../releases) page.
2. Start it. Windows SmartScreen may warn because the setup is not signed: click **More info → Run anyway**.
3. Choose your language, tick **Windows**, then select your disc image and the install folder.
   The setup checks the image (disc ID and a checksum of the decrypted program) before anything is installed.
   For Jun, also select the image of your PS2 disc there. Otherwise leave that field empty.
4. Click **Install**. The setup decrypts the game program, translates it to C and compiles it with the
   bundled compiler. Depending on your PC this takes two to ten minutes.

No administrator rights are needed. The default folder is
`%LOCALAPPDATA%\Programs\EverybodysTennisRecomp`. Running the setup again updates an existing installation;
saves and settings are kept.

The setup can also run silently:

```powershell
EverybodysTennisRecomp-Setup-1.0.exe /S /iso="D:\Games\Everybodys Tennis.iso" /lang=en
```

Options: `/ps2iso=<image>` (PS2 disc, for Jun), `/target=windows|android|both`, `/apkdir=<folder>` (for the [Android app with Jun](#android-app-with-jun)), `/dir=<folder>`, `/nodesktop`, `/nostartmenu`, `/importsave` (import the PPSSPP save).

**Uninstall:** *Settings → Apps → Installed apps → Everybody's Tennis Recomp*, or `Uninstall.exe` in the
install folder. You are asked whether to keep your saves.

## Android

The app runs on Android 10 or newer (64-bit ARM, graphics with Vulkan). It contains no game data and needs no PC:

1. Download `EverybodysTennisRecomp-<version>.apk` from the [Releases](../../releases) page.
2. Copy the image of your own UMD (`.iso` or `.chd`) to the phone.
3. Tap the APK, allow the installation, open the app and choose your disc image.

The app reads the game program from your image and translates it into ARM code each time the game starts. This took about
1.5 seconds in the emulator. The translation stays in memory; nothing of it is saved.

All settings are on the app's start screen: resolution, picture format (also **19.5:9** for phones), new look, filters, sound,
controllers, touch controls. You can also **import and export saves** there (ZIP or folder; from a PSP, PPSSPP or the
Windows version).

### Android app with Jun

To play as Jun, the Windows setup can put her into the app. The image of your PS2 disc then stays on the PC:

1. Start the setup, tick **Android** (with or without Windows) and select the images of your PSP and your PS2 disc.
2. Copy the finished `EverybodysTennis.apk` and your PSP image to the phone and install the app as above.

If you already have the Windows version with Jun, there is a second way: copy its folder `ps2` to the phone and choose it in the
app under *General → Jun from the PS2*.

> An app with Jun contains data from your PS2 disc. **Please do not share or upload it.** Share the link to this page instead.

### Changing between the two apps

The ready APK and an app made by the setup are signed with different keys, so Android does not install one over the other.
This also applies to every app made with version 0.9 or older. To change: **export your save** in the old app, uninstall it, install
the new one and import the save. Apps made by the setup on the same PC keep installing over each other; the key is in
`%LOCALAPPDATA%\EverybodysTennisRecomp\android-key.txt`.

## New look

The new look rebuilds the picture instead of only sharpening it. Version 1.0 contains the first court, **Laguna Beach**, and the
player **Amorette** with her three outfits. Left the PSP original, right the new look together with the
[HD texture pack](#texture-packs). Both sides are rendered in Full HD.

![Court with the new boards and shadows](docs/bilder/platz-2.jpg)
![Surfboards, rocks and sea](docs/bilder/platz-3.jpg)
![Plants and umpire's chair](docs/bilder/platz-4.jpg)

Amorette's outfits:

![First outfit](docs/bilder/outfit-1.jpg)
![Second outfit](docs/bilder/outfit-2.jpg)
![Third outfit](docs/bilder/outfit-3.jpg)

In the match, and the score panel:

![Match view](docs/bilder/match.jpg)
![Score panel](docs/bilder/anzeige.jpg)

- **It is off at first.** Windows: *Settings → Video → New look*. Android: *Picture → New look*.
- It needs Vulkan and a lot more graphics power than the original look. If it is too slow, lower the internal resolution.
- **For weaker graphics cards (Windows):** *New look: lighter* keeps the look with slightly coarser shadows, reflections and curves.
  On the test PC it saved roughly 15 % of the graphics work. Android always uses it.
- It works without a texture pack, but looks best with the HD pack.
- Other courts, the other players and the opponents still look as before. On Laguna Beach they get the new light.
- The newly drawn words exist only for the German game language. In other languages the game keeps its original words.

## Controls
## Controls

| PSP | Keyboard | Controller |
|---|---|---|
| D-pad | Arrow keys / WASD | D-pad |
| Analog stick | – | Left stick |
| ✕ / ○ / □ / △ | K (or Space) / L / J / I | A / B / X / Y or ✕ / ○ / □ / △ |
| L / R | Q / E | LB / RB or L1 / R1, or the triggers (in the character select the triggers switch to the PS2 characters) |
| Start / Select | Enter / Backspace | Start / Back or Options / Create |

**F11** or **Alt+Enter** toggles fullscreen. Keys and controller buttons can be remapped for each
player in the settings menu; the table shows the defaults.

## Settings menu

**Esc** or **F1** (controller: **Select + Start** together) opens the pause menu. It has quick settings;
*Settings* leads to all options in tabs (Q/E or L/R), each with a short explanation. Keyboard, mouse and
controller all work.

| Setting | |
|---|---|
| Player 2 in Free Play | Off, As opponent, Doubles: as partner |
| Renderer | Vulkan or Software (after a restart) |
| Internal resolution | 1x (480×272) up to 8x (3840×2176); up to 4x with the software renderer |
| New look | Sun, shadows, water and new shapes on Laguna Beach (Vulkan only; off at first) |
| New look: lighter (Windows) | The same look with less work for weaker graphics cards (off at first) |
| Picture filter, Scaling | Sharp or smooth; keep aspect, integer steps or stretched |
| Picture format | 16:9, 16:10, 3:2, 4:3, 19.5:9 |
| Anti-aliasing (MSAA, FXAA), Anisotropic filtering | Smoother edges; sharper surfaces seen at an angle (graphics card only) |
| Controls (tab) | Choose player 1 or 2: device (automatic, keyboard, a certain controller), keys and controller buttons for each player |
| Graphics driver (Android) | Import a Turnip driver as a zip file (only phones with Adreno graphics). If it does not work, the phone's own driver is used. If the picture has errors, try the drawing method *Direct*; there is also a switch against flicker. With an imported driver, HDR together with generated pictures can cause problems (pale picture). No driver is included |
| Generated pictures | Computes pictures in between (2x, 4x or 8x) up to a target of 60, 120, 240 pictures per second or no limit. Needs your own `Lossless.dll` (the program Lossless Scaling); it is not included. The first start takes a few seconds longer. On Android, choose the file in the settings of the app |
| Colour (tab) | Brightness, contrast, saturation, glow; HDR output for HDR screens (graphics card only; on Android the screen needs HDR10) |
| Smooth 2D pictures | Smoother edges for menu pictures, from 2x resolution (graphics card only) |
| Texture pack, folder for texture packs | Finer textures from your own pack on or off, and the folder they are in (graphics card only; see below) |
| Sharp text | Sharper edges for the game's text, from 2x resolution (graphics card only) |
| VSync | Waits for the screen with every picture (graphics card only) |
| Lower when behind | Shows every second picture when the PC cannot keep up |
| Fast loading | Leaves out waiting times while the game loads silently |
| Window size, Fullscreen, Show frame rate | |
| Master volume, Music and voices, Sound effects | 0–200 % |
| Menu language | Deutsch or English |
| Game language | Automatic (Windows language), English, Français, Español, Deutsch, Italiano – after a restart |
| Key bindings | Remap every PSP button |

Settings are stored in `tennis.ini` in the install folder.

## Texture packs

The game can replace its textures with finer ones. No pack is included in the setup, but there is a finished one:
**[Everybody's Tennis HD Textures](https://github.com/simonizer2409/EverybodysTennis-texture-pack)**, with redesigned courts and outfits, 4x the original size, also for Jun and PPSSPP.

Same moment at 4x resolution, left without and right with this pack:

![Wooden court (Laguna Beach): original on the left, HD on the right](https://raw.githubusercontent.com/simonizer2409/EverybodysTennis-texture-pack/main/docs/bilder/holzplatz.jpg)
![Grass court (Tianlongshan): original on the left, HD on the right](https://raw.githubusercontent.com/simonizer2409/EverybodysTennis-texture-pack/main/docs/bilder/rasenplatz.jpg)
![Emily's introduction: original on the left, HD on the right](https://raw.githubusercontent.com/simonizer2409/EverybodysTennis-texture-pack/main/docs/bilder/figur.jpg)

- The format is the one of PPSSPP: a folder `UCES01420` with KTX2 pictures (UASTC, names made with `xxh64` and
  `ignoreAddress = true`). Pictures in PNG or other formats are not read. Several packs go into subfolders of their own;
  if two have the same texture, the first folder by name wins.
- **Windows:** put packs into `textures\` in the install folder, or choose any other folder: *Settings → Video → Folder for
  texture packs*. The Del key goes back to `textures`.
- **Android:** copy the pack to the phone or SD card and choose its folder in the app: *Settings → Texture pack → Choose folder*.
  The app only reads it, nothing is copied. Android does not allow choosing the top level of the storage or the folder
  *Download* itself, so use a folder inside.
- You can also choose PPSSPP's own folder `PSP\TEXTURES`. Then both programs use the same files.
- The names of Jun's textures are made in the same way. PPSSPP does not know her and ignores them.
- On and off: the switch *Texture pack* (Windows: takes effect at once; Android: with the next start of the game). If a pack was copied while the game was running, the switch searches again.
- Uninstalling leaves the folder `textures` in place.

> **Please do not share or upload** packs of your own made from the game's textures.

## Two players on one PC

1. Connect two controllers. By default controller 1 and the keyboard control player 1 and controller 2
   controls player 2. Other devices can be chosen in the *Controls* tab, also the keyboard for
   player 2 (number pad).
2. Open the settings and set **Player 2 in Free Play** to *As opponent* or *Doubles: as partner*.
3. Go to **Main menu → Tennis Solo → Free Play**:
   - **Singles:** there is no level or opponent screen. Player 1 chooses (character, locker, racket), then
     player 2; a sign next to the title shows whose turn it is. After a match, *Change Character* lets both choose again.
   - **Doubles:** as partner, player 2 picks the partner; as opponent, player 2 controls one of the opponents.
4. In the match the opponent's directions are mirrored so that "down" always means towards the net.

Story mode stays single player. The wireless mode of the PSP version is not available.

## Jun from the PS2 version

With an image of your own PS2 disc (SCES-54535) the setup makes Jun's data. On Windows it goes into the folder `ps2` next to the program, on Android [into the app](#android-app-with-jun).

- **Choosing her:** in the character select, **L2 / R2** (keyboard: Page Up / Page Down) switch between the PSP and the PS2
  characters. L / R still change the racket. With touch controls, a **PS2** button appears at the top of the character select.
- **Costumes:** the locker shows her two costumes. ✕ opens the choice of five colours, ○ goes back.
- **Loyalty:** hers is separate from Amorette's and is kept in `PS2JUN.BIN` in the save folder.
- **Adding or removing her later:** run the setup again and select the PS2 image; delete the folder `ps2` to remove her.
  For Android, make the app again with the PS2 image and install it over the one made before.

Model, expressions, voice, shots, serve and cheers are from the PS2 version; her other movements are the PSP version's. Inside
the game she uses Amorette's slot, so some records and pictures are shared with Amorette.

> The folder `ps2` holds data from your disc. **Please do not share or upload it.**

`importer/` holds the source of a separate Windows tool (in German) for looking at the characters of the PS2 disc and preparing
their costumes, expressions and voices. It is not part of the setup, and the game cannot load its packages yet. Building it needs the DLLs of Microsoft's NuGet package
`Microsoft.Web.WebView2` in `importer\quellcode\lib\`.

## Importing saves from a PSP or PPSSPP

The setup offers to import a PPSSPP save if it finds one in `Documents\PPSSPP\PSP\SAVEDATA`. To import
manually, copy the folder `PSP\SAVEDATA\UCES01420` from your PSP memory stick, from PPSSPP or from an
Android phone into `memstick\PSP\SAVEDATA\` in the install folder (move an existing folder of the same name
away first). The save is decrypted and converted on the first load; the originals are kept as
`DATA0.BIN.psp` and `PARAM.SFO.psp`. Saves bound to a single PSP (encryption modes 2, 4 and 6) cannot
be imported.

## Known limitations

- The optional data install of the PSP version ("Install data?") is not supported – choose **No**; the game
  then loads from the disc image as on a PSP without installation.
- The on-screen keyboard (e.g. for your player name) is a small Windows input box.
- Bezier/spline surfaces of the graphics engine are not drawn yet.
- The two-player mode was tested with scripted input, not yet with two real controllers.
- The new look covers one court and one player so far; its new words are German only.
- The Android app was tested in the emulator and on one phone (Snapdragon 8 Elite Gen 5). Not supported there: CHD files that need a parent file, use
  zstd or were made with `createcd`.
- Jun on Android was tested in the emulator, not on a real phone. Her shadow and a few menu pictures are still Amorette's.
- The game runs at its original 30 frames per second; its logic is tied to the frame rate.

## Troubleshooting

- **The setup says the image does not fit:** only the European disc UCES01420 works. A modified or
  incomplete image is rejected because the translated program must match the original exactly.
- **Antivirus warning:** the setup runs a compiler and creates a new, unsigned program on your PC, which
  some scanners find suspicious. You can build everything yourself from the source code (see below).
- **No music:** the FFmpeg DLLs next to `EverybodysTennisRecomp.exe` are missing.
- **Menu texts look different from the PSP:** the PSP firmware font was not found. Install PPSSPP before
  running the setup, or copy `ltn8.pgf` into `data\font`.
- A log of the last start is written to `tennis.log`, the setup log to `%TEMP%\EverybodysTennisRecomp-setup.log`.

## How it works

- `tools/recomp.py` loads the decrypted program (ELF/PRX), applies relocations, finds functions and
  jump tables (also code in the data section) and emits C for every MIPS instruction. CPU and FPU are
  plain C; the vector unit (VFPU) is interpreted.
- `runtime/translate.c` does the same on Android, but writes ARM64 code straight into memory when the game starts.
- `runtime/remaster*.inc` and `runtime/vk/rm*` are the new look.
- `runtime/` implements the PSP operating system at a high level: threads as fibers, kernel objects,
  file system (reading the ISO directly), savedata (with PSP save encryption), audio (SAS, ATRAC3 through
  FFmpeg), videos (PSMF), fonts (PGF), the graphics engine (vertex processing on the CPU, rasterisation with
  Vulkan or in software), input and the settings menu.
- `tools/ps2/` reads the PS2 disc (models, animations, expressions, voices) and writes Jun's data; `runtime/ps2char.c` draws her in
  the place of a PSP character and moves her with the game's motions.
- `installer/` is the setup: ISO/CHD reading, decryption of the encrypted `EBOOT.BIN`
  (KIRK command 1, AES via Windows BCrypt), the wizard, and the uninstaller.

## Building from source

Requirements: [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) (clang, lld) with CMake and Ninja on
`PATH`, Python 3.10+, and the LGPL shared FFmpeg 8.1 build from
[BtbN/FFmpeg-Builds](https://github.com/BtbN/FFmpeg-Builds) unpacked to `tools\ffmpeg\`.

```powershell
# once: unpack/link your image to game\disc.iso, decrypt game\EBOOT.elf, first build
powershell -ExecutionPolicy Bypass -File tools\setup.ps1 -Image "D:\Games\Everybodys Tennis.iso"
# after changes
powershell -ExecutionPolicy Bypass -File tools\build.ps1
bin\tennis.exe
```

Building the release setup (needs a finished build and a toolchain that also contains CPython 3.12 under
`python\`):

```powershell
powershell -ExecutionPolicy Bypass -File tools\release.ps1 -Version 1.0
```

Building the release setup additionally needs (for Android) JDK 17, the Android SDK with NDK, and the FFmpeg 8.1 Android jars of
[bytedeco](https://github.com/bytedeco/javacpp-presets) in `download\ffmpeg-android\`, and `KTX-Software-4.4.2-Android.zip` of
[KTX-Software](https://github.com/KhronosGroup/KTX-Software/releases) unpacked in `download\ktx-android\`. `release.ps1` builds the app itself. Only the app:

```powershell
powershell -ExecutionPolicy Bypass -File android\native\build.ps1
powershell -ExecutionPolicy Bypass -File android\app-project\bauen.ps1
```

The first build makes a signing key, `android\app-project\app.jks`. Keep it safe and private: updates need the same key.

`release.ps1` writes `dist\EverybodysTennisRecomp-Setup-1.0.exe`, `dist\EverybodysTennisRecomp-1.0.apk` and `dist\SHA256SUMS.txt`. The setup contains
the prebuilt runtime, the recompiler, a trimmed compiler and Python – but no game code or data. The
folders `game\`, `generated\`, `bin\` and `build\` contain material derived from the game and must never
be published.

Debugging options of `tennis.exe`: `--debug`, `--profile`, `--trace-hle`, `--shots N`, `--exit-after S`,
`--input <script>` (scripted input, see `tests\`).

## License

The source code is under the [MIT License](LICENSE). Third-party components: [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
*Everybody's Tennis* and all of its content belong to Sony Interactive Entertainment.
