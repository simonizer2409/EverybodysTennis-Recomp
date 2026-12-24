# Everybody's Tennis – PSP-Recomp für Windows: technische Notizen

Statische Rekompilierung von *Everybody's Tennis* (UCES01420, EU, Disc 1.01): Der PSP-Code
(Allegrex-MIPS) wird vorab in C übersetzt und mit einer eigenen Laufzeit zu `bin\tennis.exe`
gebaut. Es läuft kein Emulator. Die Spieldaten kommen aus deinem eigenen Abbild.

Für Spieler: siehe [README.de.md](../README.de.md). Diese Datei beschreibt den Entwicklungsstand und das
Innenleben. Pfade wie `bin\…` beziehen sich auf den Entwickler-Build; in einer Installation über das Setup
liegt alles direkt im Installationsordner (Programm: `EverybodysTennisRecomp.exe`).

## Stand

**Läuft:** Start → Titel → Neues Spiel (Namenseingabe) → Hauptmenü → Tennis-Solo → Freies Spiel →
Charakterauswahl → **komplettes Match** (Ballwechsel, Punkte, Matchende), dazu Story-Modus-Oberwelt,
Musik und Effekte, Spielstände. Menüsprache Deutsch oder Englisch, Spielsprache wählbar
(`[general] ui_language`, `game_language` in `tennis.ini`; das Spiel fragt die PSP-Systemsprache einmal beim
Start über `sceUtilityGetSystemParamInt(8)` ab).

Besonderheiten:
- Die optionale Daten-Installation (`GAMEDATA.BDL`) ist auf der Disc PGD-verschlüsselt und wird deshalb
  als „abgebrochen“ gemeldet. Das Spiel lädt dann wie ohne Installation von der UMD. Bei der Frage
  „Daten installieren?“ also **Nein** wählen.
- Die Bildschirmtastatur (z. B. Spielername) ist ein kleines Windows-Eingabefenster.

| Bereich | Stand |
|---|---|
| Recompiler (`tools/recomp.py`) | fertig: 9.490 Funktionen, 271 Sprungtabellen, auch Code im Datenbereich |
| CPU inkl. FPU | fertig (im generierten C) |
| VFPU (Vektor-Einheit) | Interpreter für alle im Spiel vorkommenden Befehlsgruppen (`runtime/vfpu.c`) |
| Threads, Semaphoren, Events, Mutex, Callbacks, VBlank-Interrupts | fertig (Fibers, `runtime/kernel.c`) |
| Dateisystem | ISO direkt (Dateien, LBN, Roh-Sektoren `umd1:`), Memory Stick → `bin\memstick` |
| Spielstände | fertig: Laden, Speichern, Löschen, Größenabfrage (`runtime/savedata.c`); Import echter PSP-/PPSSPP-Spielstände (siehe unten) |
| Grafik (GE) | Eckpunkte (Transform, Licht, Skinning, Clipping) auf dem Prozessor; Pixel wahlweise auf der **Grafikkarte (Vulkan, Standard)** oder im Software-Renderer (Texturen mit Swizzle, CLUT, DXT, Blending, Tiefe, parallel auf mehreren Kernen) |
| Interne Auflösung | 1x–8x; mit der Grafikkarte laufen auch 8x (3840×2176, 4K) im Match mit voller Geschwindigkeit |
| Schrift (sceLibFont) | echte PSP-Schriften im PGF-Format, gezeichnet wie auf der PSP (`runtime/font.c`): die eigene Schrift des Spiels und die Firmware-Schrift Nr. 9 (`ltn8.pgf`) aus `bin\data\font` oder einer PPSSPP-Installation (`assets\flash0\font`); ohne diese Datei Segoe UI in Nenngröße |
| Eingabe | Tastatur, XInput-Controller, DualSense/DualSense Edge/DualShock 4 direkt über HID (`runtime/pad.c`) |
| Audio-Ausgabe | waveOut, 44,1 kHz Stereo, 9 PSP-Kanäle gemischt, weicher Begrenzer (`runtime/audio.c`) |
| Soundeffekte (SAS) | VAG-ADPCM-Stimmen, Tonhöhe, Lautstärke, ADSR-Hüllkurven, Rauschen; Hall wird ignoriert (`runtime/sas.c`) |
| Musik (ATRAC3/ATRAC3plus) | über FFmpeg (LGPL-DLLs in `bin\`), Streaming und Schleifen sample-genau (`runtime/atrac.c`) |
| Videos (PSMF) | eigener MPEG-PS-Demuxer, H.264 + ATRAC3plus über FFmpeg, Takt über die Audiouhr (`runtime/psmf.c`) |
| Bezier-/Spline-Flächen | fehlen noch (werden geloggt) |
| Mehrspieler | **zu zweit an einem PC** im Freien Spiel (`runtime/versus.c`, siehe unten); kein WLAN/Ad-hoc (`runtime/net.c` meldet den WLAN-Schalter aus) |
| Threads-Verdrängung | Schleifen im Spielcode prüfen regelmäßig auf fällige Interrupts/höher priorisierte Threads |
| Testautomatik | `--input tests\match1.txt --name Tester` spielt bis ins Match (Skriptformat: `Sekunde TASTE[+TASTE] [ms]`; `MENU` öffnet das Menü, `MENUKEY:<Tastencode>` bedient es, siehe `tests\menu.txt`) |

## Steuerung

| PSP | Tastatur | Controller |
|---|---|---|
| Steuerkreuz | Pfeiltasten / WASD | Steuerkreuz |
| Analogstick | – | linker Stick |
| ✕ / ○ / □ / △ | K (oder Leertaste) / L / J / I | A / B / X / Y bzw. ✕ / ○ / □ / △ |
| L / R | Q / E | LB / RB bzw. L1 / R1, oder Trigger |
| Start / Select | Enter / Rücktaste | Start / Back bzw. Options / Create |

Controller werden in fester Reihenfolge gezählt (erst Xbox-Controller, dann PlayStation-Controller).
Controller 1 und die Tastatur steuern Spieler 1, Controller 2 steuert Spieler 2.

Fenster: **F11** oder **Alt+Enter** schaltet Vollbild um. Die Titelleiste zeigt die Bildrate.

## Einstellungsmenü

**Esc** oder **F1** (Controller: **Select + Start** gleichzeitig) öffnet das Menü und hält das Spiel an.
Bedienung: Pfeiltasten/Steuerkreuz oder Maus, ←/→ ändert, Enter/A wählt, Q/E bzw. L/R wechselt den Reiter,
Esc/B geht zurück. Das Menü steht in `runtime\menu.inc` (GDI+, eigenes Design ohne Spielgrafik).

| Eintrag | Wirkung |
|---|---|
| Spieler 2 im Freien Spiel | Aus, Als Gegner, Doppel: als Partner (siehe „Zu zweit an einem PC“) |
| Renderer | Vulkan oder Software, wirkt nach einem Neustart |
| Interne Auflösung | 1x (480×272) bis 8x (3840×2176, 4K) mit der Grafikkarte, bis 4x mit dem Software-Renderer; wird sofort umgeschaltet |
| Bildfilter | Scharf (Pixel) oder Weich (Flächenfilter beim Skalieren) |
| Skalierung | Seitenrichtig, Ganzzahlig (scharfe Pixel ohne Verzerrung) oder Gestreckt |
| Bildformat | 16:9 (Original), 16:10, 3:2 oder 4:3. Bei den schmaleren Formaten zeigt die 3D-Kamera oben und unten mehr Bild, statt Ränder zu lassen („Vert+“, wie der CWCheat „Seitenverhältnis 3:2“), z. B. für 3:2-Bildschirme wie beim Surface. 2D-Elemente (Menüs, Anzeigen) werden dabei etwas in die Höhe gestreckt. Umgesetzt als Haken im Rekompilierer (`tools/recomp.py`, `HOOKS`) an der Projektionsberechnung `0x0886BF1C` (`runtime/patches.c`) |
| Fenstergröße | 1x–6x von 480×272 |
| Vollbild, Bildrate anzeigen | an/aus (Bildrate oben links im Bild) |
| Gesamtlautstärke, Musik und Sprache, Effekte | 0–200 % |
| Tastenbelegung | jede PSP-Taste neu auf eine Taste legen, „Standard wiederherstellen“ |

Alles wird beim Schließen des Menüs in `bin\tennis.ini` gespeichert (Abschnitte `[video]`, `[audio]`,
`[keys]` mit Windows-Tastencodes). Der Controller ist fest belegt.

## Zu zweit an einem PC

Zwei Spieler spielen im **Freien Spiel** an einem PC, jeder mit eigenem Controller. Den WLAN-Modus
„Tennis für Jedermann“ gibt es nicht: Der WLAN-Schalter meldet „aus“, wie bei einer PSP ohne WLAN.

Wie in der PC-Fassung von Dissidia 012: ein einziges Spiel, Spieler 2 übernimmt mit Controller 2 den
Computergegner.

1. Zwei Controller anschließen. DualSense- und DualShock-4-Controller gehen per USB oder Bluetooth
   ohne Zusatzprogramm. Läuft DS4Windows, liest das Spiel sie als Xbox-Controller, wie DS4Windows sie
   weitergibt, damit derselbe Controller nicht doppelt zählt.
2. **Esc** (oder Select + Start) → **Spieler 2 im Freien Spiel**:
   - **Als Gegner**: Spieler 2 übernimmt im Einzel den Gegner, im Doppel einen der beiden Gegner.
   - **Doppel: als Partner**: Im Doppel spielen beide zusammen gegen zwei Computergegner. Im Einzel
     gilt weiter „Als Gegner“.
3. **Hauptmenü → Tennis-Solo → Freies Spiel**, Einzel oder Doppel, Niveau. In den Menüs des Freien
   Spiels bedienen beide Controller das Spiel.
   - **Einzel:** Niveau und Gegnerwahl gibt es nicht, nach „Einzel“ kommt direkt die Charakterauswahl:
     1. Zuerst wählt **Spieler 1** (rotes Schild „Spieler 1“ neben dem Titel).
     2. Nach „O.K.“ wählt sofort **Spieler 2** Charakter, Spind, Schläger und Hand (blaues Schild).
     Danach kommt die Übersicht mit beiden Figuren. Kreis dort: Spieler 2 wählt noch einmal.
     Die Spinde sind die aus dem Spielstand von Spieler 1. Mit Kreis in der Charakterauswahl kommt man
     zurück zu Einzel/Doppel und fängt von vorn an.
   - **Doppel:** Spieler 1 wählt seinen Charakter. Als Partner wählt Spieler 2 bei „Partner wählen“
     Charakter und Spind selbst. Als Gegner wird er der Gegner aus der Gegnerwahl, im Standardkostüm.
4. Im Match steuert Controller 2 seinen Spieler:
   - Als Gegner (am oberen Bildrand) sind die Richtungen gespiegelt, damit sie zum Bildschirm passen:
     „runter“ heißt zum Netz.
   - Als Partner (auf der Seite von Spieler 1) bleiben sie ungespiegelt.
   - Die übrigen Spieler steuert weiter der Computer.

**Wie es funktioniert** (`runtime/versus.c`): Das Spiel liest den Controller einmal pro Bild
(`0x0882DC00`) in ein Pad-Objekt bei `0x08B20000`. Jeder Spieler hat einen Zeiger auf so ein Objekt
(+320) und ein Computer-Kennzeichen (+332). Der Computergegner baut sich sein Pad selbst, aus der
KI. Der Recomp lässt die Pad-Funktion des Spiels jedes Bild ein zweites Mal laufen, mit Controller 2
als Quelle und einem eigenen Pad-Objekt. Dann schaltet er den Computergegner der anderen Mannschaft
(+324) auf „Mensch“ mit diesem Pad. Die Übernahme gilt nur, nachdem das Freies-Spiel-Menü lief
(`0x08A6164C`). Haupt- und Tennis-Solo-Menü (`0x089E7F20`) schalten sie wieder ab, der Story-Modus
bleibt also unberührt.

**Grenzen:**
- Nur Freies Spiel. Der Story-Modus ist nicht betroffen.
- So funktionieren die beiden Wahlen: Jeder Spieler hat einen Aufstellungs-Eintrag (`0x08B51B70` + 288 × Nummer: Kostüm
  ab +24, Computer-Kennzeichen +224, Name +228). Die Charakterauswahl schreibt Eintrag 0.
  - Niveau und Gegnerwahl: Die Freies-Spiel-Menüfunktion `0x08A6164C` bekommt ihr Menüobjekt als
    erstes Argument (+0x2F8 Bildschirm: 1 Einzel/Doppel, 2 Niveau, 3 Gegnerliste, 5 Charakterauswahl;
    +0x318 ein Byte: 1 für Einzel). Den Bildschirm wechselt `0x08A61174`. Beim Wechsel von 1 auf 2 bleibt
    das Menü auf 1. Nur für die Funktion `0x08A628F4`, die den Bildschirm auswertet, steht kurz eine 5 da.
  - Jedes „O.K.“ schreibt Eintrag 0 über den Setter `0x089D1C98` (aufgerufen von `0x089D1864`).
    Direkt danach merkt sich der Recomp den Eintrag: beim ersten Mal als Spieler 1, beim zweiten Mal
    als Spieler 2. Nach dem ersten Mal bekommt die Charakterauswahl (`0x08981740`, Zustand +112,
    nächster +116) statt „verlassen“ (37) den Zustand, der die Figurenwahl neu zeigt. War der letzte Knopf Kreis, hat man die Auswahl nach hinten verlassen, und alles beginnt
    von vorn.
  - Beim Laden setzt das Spiel mit demselben Setter Eintrag 1 (Gegner) und Eintrag 0 neu. Gleich
    danach, noch vor dem Laden der Modelle, schreibt der Recomp Spieler 2 in Eintrag 1 (Name aus
    `[multiplayer] name2`) und Spieler 1 in Eintrag 0. „Gleich danach“ heißt: die erste Funktion, die
    derselbe Gast-Thread mit dem Stapelzeiger wieder auf Höhe des Setters betritt.
  - Einzel oder Doppel in der Charakterauswahl: `0x08B520F0`.
  - Übersicht („Bestätigen“): Ihr Objekt steht in `0x08B51B44`, bei +352 liegt eine Liste mit vier
    Plätzen zu 48 Byte (0 Spieler, 1 Partner, 2 und 3 Gegner; +4 Zeiger auf die Figurdaten). Das Spiel
    zeigt dort die letzte Auswahl und für den zufälligen Gegner ein Fragezeichen. Der Recomp merkt sich
    beide Figuren beim Bestätigen (Argumente des Setters). Er zeigt links Spieler 1; rechts
    zeichnet er die Tafeln (`0x089BAACC`, `0x089BA9C4`, `0x089BB7FC`) mit den Daten von Spieler 2 und lädt
    statt des Fragezeichens dessen Figur (`0x08A15E3C`).
  - Revanche: Beide Figuren bleiben, Controller 2 steuert weiter seinen Spieler. „Charakter ändern“ öffnet
    zu zweit die Charakterauswahl für beide (`0x08A019B0`; im Original wechselt nur der CPU-Gegner).
- Ergebnisse zählen wie ein normales Freies Spiel für Spieler 1, auch in der Statistik.
- Spieler 2 braucht einen Controller. Die Tastatur steuert immer Spieler 1.
- Ausprobiert mit Eingabeskripten (`--versus` bzw. `--versus-partner`, `tests\vs_p1.txt` und `tests\vs_p2.txt`, Doppel
  `tests\vs_dbl.txt`): Bewegung in alle Richtungen, Aufschläge und Punkte beider Seiten, Seitenwechsel,
  doppelte Charakterauswahl (`tests\vs_p1.txt` mit `tests\vs_p2select.txt`: Spieler 1 Emily, Spieler 2
  Hugo), Überspringen von Niveau und Gegnerwahl, Zurück mit Kreis. Mit echten Controllern ist es nicht
  getestet.

## Spielstände von einer PSP oder aus PPSSPP übernehmen

1. Den Ordner `PSP\SAVEDATA\UCES01420` von der PSP, aus PPSSPP oder von der SD-Karte des Handys
   kopieren. Er enthält `PARAM.SFO`, `DATA0.BIN` und `ICON0.PNG`.
2. Seinen Inhalt nach `bin\memstick\PSP\SAVEDATA\UCES01420` legen und den bisherigen Inhalt dort
   vorher wegsichern. `sfo.bin` muss weg sein, sonst gilt der Ordner als Recomp-Spielstand.
3. Spiel starten, „Fortfahren“.

Beim ersten Laden entschlüsselt der Recomp `DATA0.BIN` (`runtime/savecrypt.c`). Er nimmt dafür den
Schlüssel, den das Spiel beim Laden übergibt, und das PSP-Verfahren (KIRK/`sceChnnlsv`). Die
Prüfsumme aus `PARAM.SFO` kontrolliert er mit. Danach wandelt er den Ordner einmalig ins eigene Format
um. Die Originale bleiben als `DATA0.BIN.psp` und `PARAM.SFO.psp` liegen.

Getestet mit einem Spielstand aus PPSSPP auf Android: Verschlüsselungsmodus 5, Prüfsumme stimmt,
17 Stunden Spielzeit kamen an. Spielstände im Modus 2, 4 oder 6 sind an die einzelne PSP gebunden und
lassen sich nicht übernehmen. Den Rückweg, also einen Recomp-Spielstand für PSP oder PPSSPP
verschlüsseln, gibt es noch nicht.

## Renderer

### Grafikkarten-Renderer (Standard)

`runtime/render_vk.inc` (Windows und Android, Windows-Teil in `vk_win.inc`). Zwischenbilder: `framegen.inc`;
`vk_driver.inc` lädt auf Android einen importierten Treiber (Turnip) und zeigt dessen Bilder an;
die Shader aus der Lossless.dll des Nutzers übersetzt `dxbc.inc` beim Start nach SPIR-V. Der Prozessor berechnet weiter die Eckpunkte, die Grafikkarte zeichnet die
Dreiecke. Jeder Bildpuffer, in den das Spiel zeichnet, bekommt auf der Grafikkarte ein Renderziel in
N-facher Größe, jeder Tiefenpuffer eine passende Tiefentextur. PSP-Texturen werden einmal dekodiert und
zwischengespeichert. Ob sich ihr Inhalt geändert hat, wird einmal pro Bild per Prüfsumme kontrolliert.
Verwendet das Spiel einen Bildpuffer als Textur, wird direkt die Kopie auf der Grafikkarte genommen,
also in voller Auflösung. Bildteile, die der Prozessor direkt in den Grafikspeicher schreibt (Videos,
Kopien), werden erkannt und hochgeladen. Zurück in den PSP-Speicher kopiert wird nur, wenn der
Prozessor die Pixel wirklich braucht, etwa bei einer Kopie aus einem Bildpuffer.

Bekannte Grenzen: Blend-Modi, die die Grafikkarte nicht kennt (doppelte Ziel-Alpha, Betrag der Differenz),
werden angenähert. Wo zwei Bilder aneinanderstoßen, kann die Filterung bei höherer Auflösung feine
Linien erzeugen, etwa im Hintergrund des Startbildschirms. Liest das Spiel einen Bildpuffer mit dem
Prozessor aus, ohne ihn zu kopieren, sieht es einen veralteten Stand. In den Tests ist das nicht vorgekommen.

### Texturpakete

`runtime/texpack.inc` ersetzt Texturen durch KTX2-Bilder aus `textures` oder dem gewählten Ordner. Die Dateinamen sind
die von PPSSPP: XXH32 der Palette mit Format und Größe, dann XXH64 der Pixel im Spielspeicher (`runtime/xxhash.inc`). Drei Nebenthreads lesen und entpacken nach BC7 oder, wo die Grafik das nicht kann (Handys), nach ASTC 4x4 (`ktx.dll`, `libktx.so`), bis dahin zeigt das Spiel das Original.
Höchstens 768 MB Grafikspeicher, danach fliegt das am längsten nicht benutzte Bild raus. `--debug` schreibt jedes geladene Bild ins Log.
Unter Android wählt man den Ordner über den Dateidialog des Systems (Storage Access Framework). `TexturePacks.kt` öffnet die Dateien
und gibt der Laufzeit nur die Dateinummern (`platform_packs`, `platform_pack_names`, `platform_pack_open` in `platform_android.c`). Diese Aufrufe laufen nur in
den Nebenthreads, denn die Threads des Spiels sind Fibers und dürfen Java nicht aufrufen.

### Software-Renderer

Für jeden Bild- und Tiefenpuffer gibt es einen N-mal größeren Schattenpuffer im Arbeitsspeicher. Nach
jedem Zeichendurchgang wird er geglättet in den PSP-Speicher zurückgerechnet.

Gemessen im Match (Core Ultra 7 266V mit Intel Arc 140V; das Spiel selbst läuft mit 30 Bildern/s):

| Interne Auflösung | Software | Grafikkarte |
|---|---|---|
| 1x | 30 | 30 (Startbildschirm) |
| 2x | 28–30 | – |
| 3x | ~17 | – |
| 4x | – | 30 |
| 6x | – | 30 |
| 8x (4K) | – | 30 |

Der Grafikspeicher bleibt klein: Im Match braucht das Spiel 2 Bildpuffer und 1 Tiefenpuffer. Das sind
bei 8x 192 MB, mit allem anderen etwa 380 MB. Der Software-Renderer geht bis 4x, mehr schafft der
Prozessor nicht.

Mit der Grafikkarte sinkt die Grafikzeit auf dem Prozessor im Match von etwa 1,0 s auf 0,67 s pro 5 s,
obwohl 16-mal so viele Pixel gezeichnet werden.

## Jun aus der PS2-Fassung

Optional. `tools\ps2\jun_setup.py PS2.iso|PS2.chd PSP.iso EBOOT.elf bin\ps2` erstellt alles aus den eigenen Discs
(etwa 15 s), das Setup ruft es mit dem PS2-Abbild auf. Einzeln:

- `jun_build.py`: Modell, Skelett, Texturen, Animationen und Mimik je Kostüm → `jun_c00.ps2c` bis `jun_c09.ps2c`
- `jun_voice.py`: Stimmen → `voice\sas.bin`. Jeder Ton ist einem von Amorette zugeordnet und wird an dessen Anfang erkannt
- `jun_pics.py`: Menübilder (Loyalität, Gesichter, Namenszug) → `jun_pics.bin`

`runtime\ps2char.c` zeichnet sie statt der PSP-Figur (`ps2char_prim`, vor jedem Zeichenbefehl) und überträgt die PSP-Bewegungen
auf ihr Skelett (`pose_psp`). Schläge, Aufschlag, Jubel im Stehen und die Siegerszene nutzen ihre eigenen PS2-Animationen. Im Spiel ist
sie Amorette (Charakter 5): Die PS2-Seite der Auswahl setzt den Cursor dorthin, Name, Bilder und Töne werden ersetzt, solange
Jun gewählt ist. Ihre Loyalität liegt in `PS2JUN.BIN` neben dem Spielstand und wird beim Speichern gegen Amorettes getauscht, der
Spielstand selbst bleibt unverändert. Fehlt der Ordner `ps2`, ist alles davon aus.

Android: Das Setup legt den Ordner `ps2` mit `tools\apk.py` als `assets/ps2` in die APK. Der Launcher entpackt ihn nach jeder
Installation einmal in den Datenordner der App (`Files.unpackPs2`), `costume.txt` bleibt dabei stehen. L2 / R2 gehen getrennt
an die Laufzeit (`platform_android.c`), außerhalb der Auswahl zählen sie als L / R. Farbauswahl (`ColourPicker.kt`), Schild und
PS2-Knopf zeichnet die App über dem Bild (`GameActivity.overlay`).

`importer\` ist ein eigenes Programm zum Ansehen und Zuordnen der übrigen PS2-Charaktere (bauen mit `quellcode\bauen.ps1`). Es ist
nicht im Setup, und die Laufzeit lädt seine Pakete noch nicht.

## Bauen und Starten

Einmalig (Abbild nach `game\disc.iso`, Programm entschlüsseln nach `game\EBOOT.elf`, erster Build):

```powershell
powershell -ExecutionPolicy Bypass -File tools\setup.ps1 -Image "D:\Spiele\Everybodys Tennis.iso"
```

Danach genügt `tools\build.ps1`. Starten: `bin\tennis.exe`.

Die Entschlüsselung (`installer\disc.c`) liest `PSP_GAME\SYSDIR\EBOOT.BIN` aus dem ISO und entschlüsselt den
„~PSP“-Container (Typ 2, Kennung `0xD91613F0`, KIRK-Befehl 1, AES über Windows BCrypt). Das Ergebnis ist
Byte für Byte gleich dem PPSSPP-Dump (`DumpFileTypes = 1`), bis auf dessen 348 Byte Nachspann; der
Recompiler erzeugt daraus identischen Code. Die NID-Namentabelle (`analysis\nids.json`, aus einer lokalen
PPSSPP-Installation) ist optional und dient nur dem Log.

### Release

`tools\release.ps1 -Version 0.2` baut `dist\EverybodysTennisRecomp-Setup-0.2.exe` (Quellen in
`installer\`): vorkompilierte Laufzeit (`libtennisrt.a`), `recomp.py`/`chd.py`, die nötigen Teile von
llvm-mingw und CPython 3.12, FFmpeg-DLLs, README und Lizenzen, LZMS-komprimiert an das Setup-Programm
angehängt (`installer\pack.c`, Format in `installer\payload.h`). Das Skript ermittelt die benötigten
Toolchain-Dateien selbst (Header per `clang -M`, Bibliotheken per `--verbose`-Link, Python-Module per
Probelauf) und prüft die Teilmenge am Ende mit einem Testlauf. Spielcode oder -daten enthält das Setup nicht.

Das Setup prüft Disc-Kennung und SHA-256 des entschlüsselten Programms, ruft `recomp.py` auf, kompiliert die
erzeugten Dateien parallel (Anzahl nach Kernen und freiem Speicher), linkt gegen die Laufzeit, gibt dem
Programm per `UpdateResource` das Tennisball-Symbol des Setups und ein Manifest (UTF-8-Codepage für Pfade
mit Umlauten), legt `data\disc.iso` als Hardlink oder Kopie an und richtet Verknüpfungen, den Eintrag unter
„Installierte Apps“ und `Uninstall.exe` ein (das Setup-Programm ohne angehängte Daten).

Optionen zur Fehlersuche: `--debug` (Thread-Statistik alle 5 s, Datei- und Thread-Protokoll), `--profile`
(Gast- und Host-Profil, Host-Profil in `bin\host_profile.txt`), `--trace-hle` (jeden Systemaufruf loggen), `--shots N` (alle N Bilder ein
BMP nach `bin\shots`), `--autopress` (drückt automatisch Start/Kreuz), `--exit-after S`.
Das Log liegt in `bin\tennis.log`. Ein Watchdog meldet hängende Threads, ein Crash-Handler zeigt
die zuletzt betretenen Spielfunktionen. `tools\showfn.py <Adresse>` zeigt den generierten C-Code einer
Funktion.

## Aufbau

```
tools/chd.py          CHD-v5-Leser (lzma/zlib/huff/flac, auch createcd, CRC-geprüft), schreibt game\disc.iso
tools/iso.py          ISO9660 auflisten/extrahieren
tools/recomp.py       Loader, Relocation, Funktions-/Sprungtabellen-Erkennung, MIPS → C
tools/nid_from_ppsspp.py  Namen der Systemfunktionen aus der lokalen PPSSPP-Installation (optional)
tools/release.ps1     baut das Release-Setup
tools/textures/collect.py  alle Texturen der eigenen PSP-Disc als PNG samt Liste mit Prüfsummen (nicht im Setup)
installer/            Setup: disc.c (ISO, PARAM.SFO, EBOOT-Entschlüsselung), setup.c (Assistent, Deinstallation), pack.c, payload.c
generated/            erzeugter C-Code (nicht von Hand ändern) + image.bin
runtime/              Laufzeit: core, kernel, mem, io, savedata, ge+render (+ render_vk.inc, framegen.inc), vfpu, font, gfx, misc, platform_win
bin/                  tennis.exe, data\ (image.bin, disc.iso als Hardlink), memstick\, Log
```

FFmpeg: `tools\ffmpeg\` enthält den LGPL-Shared-Build von github.com/BtbN/FFmpeg-Builds (n8.1).
`build.ps1` kopiert `avcodec`, `avutil` und `swresample` nach `bin\`. Fehlen die DLLs, läuft das Spiel,
aber die Musik bleibt still. Das ZIP in `download\` (82 MB) wird danach nicht mehr gebraucht.
`--record-audio` schreibt die Gesamtmischung nach `bin\audio_capture.raw` (s16, Stereo, 44,1 kHz).

Hinweis: `bin\old\` sammelt EXEs, die von abgebrochenen Testläufen noch gesperrt waren. Den Ordner kann
man nach einem Neustart löschen.
