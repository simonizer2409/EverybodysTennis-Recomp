# Everybody's Tennis Recomp

[English](README.md) · **Deutsch**

Eine statische Rekompilierung des PSP-Spiels *Everybody's Tennis* (europäische Fassung, UCES01420) für
Windows. Der MIPS-Code des Spiels wird vorab in C übersetzt und zu einem eigenständigen Windows-Programm
kompiliert. Es läuft kein Emulator.

> **Es sind keine Spieldaten enthalten.** Du brauchst dein eigenes Spiel. Das Setup nimmt ein Abbild
> deiner UMD, entschlüsselt daraus das Programm und übersetzt es auf deinem PC.
>
> Inoffizielles Fanprojekt, nicht mit Sony Interactive Entertainment verbunden.

## Funktionen

- Story-Modus, Freies Spiel, Menüs, Musik, Sprachausgabe, Videos und Speichern funktionieren
- **Interne Auflösung bis 8x** (3840×2176, 4K) mit dem Direct3D-11-Renderer, Software-Renderer als Ausweichlösung
- **Bildformate** 16:9 (Original), 16:10, 3:2 und 4:3: Die 3D-Kamera zeigt oben und unten mehr Bild statt
  schwarzer Balken („Vert+“, wie der 3:2-CWCheat)
- **Zu zweit an einem PC** im Freien Spiel: Spieler 2 übernimmt den Computergegner oder spielt im Doppel
  an deiner Seite gegen zwei Computergegner
- Tastatur und Controller: Xbox (XInput), DualSense, DualSense Edge und DualShock 4 (USB oder Bluetooth,
  ohne Zusatzprogramm)
- **Spielstände übernehmen** von einer PSP oder aus PPSSPP
- Menüs auf Deutsch oder Englisch, Spielsprache Deutsch, Englisch, Französisch, Spanisch oder Italienisch
- Vollbild, Fenstergrößen, scharfe oder weiche Skalierung, Lautstärkeregler, freie Tastenbelegung

## Voraussetzungen

- Windows 10 oder 11, 64 Bit
- Eine Grafikkarte mit Direct3D 11 (jede aus den letzten zehn Jahren, auch eingebaute)
- Während der Installation etwa 2,3 GB freier Speicher (danach 1,7 GB), 4 GB Arbeitsspeicher
- Ein Abbild **deiner eigenen** UMD von *Everybody's Tennis*, europäische Fassung **UCES01420**, als
  `.iso` oder `.chd`. Die UMD lässt sich mit einer PSP mit Custom Firmware auslesen. Die nordamerikanische
  Fassung *Hot Shots Tennis: Get a Grip* und die japanische Fassung sind andere Programme und werden nicht
  unterstützt.

## Installation

1. `EverybodysTennisRecomp-Setup-<Version>.exe` von der Seite [Releases](../../releases) herunterladen.
2. Starten. Windows SmartScreen warnt eventuell, weil das Setup nicht signiert ist: **Weitere Informationen
   → Trotzdem ausführen**.
3. Sprache wählen, dein Spielabbild und den Installationsordner auswählen. Das Setup prüft das Abbild
   (Disc-Kennung und Prüfsumme des entschlüsselten Programms), bevor es etwas installiert.
4. **Installieren** klicken. Das Setup entschlüsselt das Spielprogramm, übersetzt es nach C und kompiliert
   es mit dem mitgelieferten Compiler. Das dauert je nach PC zwei bis zehn Minuten.

Administratorrechte sind nicht nötig. Standardordner ist `%LOCALAPPDATA%\Programs\EverybodysTennisRecomp`.
Ein erneuter Start des Setups aktualisiert eine vorhandene Installation; Spielstände und Einstellungen
bleiben erhalten.

Ohne Fenster (z. B. für Skripte):

```powershell
EverybodysTennisRecomp-Setup-1.0.0.exe /S /iso="D:\Spiele\Everybodys Tennis.iso" /lang=de
```

Weitere Schalter: `/dir=<Ordner>`, `/nodesktop`, `/nostartmenu`, `/importsave` (PPSSPP-Spielstand übernehmen).

**Deinstallieren:** *Einstellungen → Apps → Installierte Apps → Everybody's Tennis Recomp* oder
`Uninstall.exe` im Installationsordner. Du wirst gefragt, ob die Spielstände bleiben sollen.

## Steuerung

| PSP | Tastatur | Controller |
|---|---|---|
| Steuerkreuz | Pfeiltasten / WASD | Steuerkreuz |
| Analogstick | – | linker Stick |
| ✕ / ○ / □ / △ | K (oder Leertaste) / L / J / I | A / B / X / Y bzw. ✕ / ○ / □ / △ |
| L / R | Q / E | LB / RB bzw. L1 / R1, oder die Trigger |
| Start / Select | Enter / Rücktaste | Start / Back bzw. Options / Create |

**F11** oder **Alt+Enter** schaltet das Vollbild um. Die Tasten lassen sich im Einstellungsmenü neu belegen,
Controller haben die feste Belegung oben.

## Einstellungsmenü

**Esc** oder **F1** (Controller: **Select + Start** gleichzeitig) öffnet die Einstellungen und hält das Spiel an.

| Eintrag | |
|---|---|
| Spieler 2 im Freien Spiel | Aus, Als Gegner, Doppel: als Partner |
| Renderer | Grafikkarte (Direct3D 11) oder Software (nach Neustart) |
| Interne Auflösung | 1x (480×272) bis 8x (3840×2176); mit dem Software-Renderer bis 4x |
| Bildfilter, Skalierung | Scharf oder weich; seitenrichtig, ganzzahlig oder gestreckt |
| Bildformat | 16:9, 16:10, 3:2, 4:3 |
| Fenstergröße, Vollbild, Bildrate anzeigen | |
| Gesamtlautstärke, Musik und Sprache, Effekte | 0–200 % |
| Menüsprache | Deutsch oder English |
| Spielsprache | Automatisch (Windows-Sprache), English, Français, Español, Deutsch, Italiano – nach Neustart |
| Tastenbelegung | jede PSP-Taste neu belegen |

Die Einstellungen stehen in `tennis.ini` im Installationsordner.

## Zu zweit an einem PC

1. Zwei Controller anschließen. Controller 1 und die Tastatur steuern Spieler 1, Controller 2 steuert Spieler 2.
2. In den Einstellungen **Spieler 2 im Freien Spiel** auf *Als Gegner* oder *Doppel: als Partner* stellen.
3. **Hauptmenü → Tennis-Solo → Freies Spiel**:
   - **Einzel:** Niveau und Gegnerwahl werden übersprungen. Spieler 1 wählt seinen Charakter, danach öffnet
     sich die Charakterauswahl noch einmal für Spieler 2 (Charakter, Spind, Schläger).
   - **Doppel:** Als Partner wählt Spieler 2 den Partner; als Gegner steuert Spieler 2 einen der Gegner.
4. Im Match sind die Richtungen des Gegners gespiegelt, damit „runter“ immer zum Netz heißt.

Der Story-Modus bleibt für einen Spieler. Den WLAN-Modus der PSP-Fassung gibt es nicht.

## Spielstände von einer PSP oder aus PPSSPP übernehmen

Das Setup bietet an, einen PPSSPP-Spielstand zu übernehmen, wenn es einen unter
`Dokumente\PPSSPP\PSP\SAVEDATA` findet. Von Hand: Den Ordner `PSP\SAVEDATA\UCES01420` vom Memory Stick
der PSP, aus PPSSPP oder vom Android-Handy nach `memstick\PSP\SAVEDATA\` im Installationsordner kopieren
(einen vorhandenen Ordner gleichen Namens vorher wegsichern). Beim ersten Laden wird der Spielstand
entschlüsselt und umgewandelt; die Originale bleiben als `DATA0.BIN.psp` und `PARAM.SFO.psp` liegen.
Spielstände, die an eine einzelne PSP gebunden sind (Verschlüsselungsmodus 2, 4 und 6), lassen sich nicht
übernehmen.

## Bekannte Grenzen

- Die optionale Daten-Installation der PSP-Fassung („Daten installieren?“) wird nicht unterstützt – **Nein**
  wählen; das Spiel lädt dann wie auf einer PSP ohne Installation vom Abbild.
- Die Bildschirmtastatur (z. B. für den Spielernamen) ist ein kleines Windows-Eingabefenster.
- Bezier-/Spline-Flächen der Grafikeinheit werden noch nicht gezeichnet.
- Der Zwei-Spieler-Modus ist mit Eingabeskripten getestet, noch nicht mit zwei echten Controllern.
- Das Spiel läuft mit seinen originalen 30 Bildern pro Sekunde; die Spiellogik hängt an der Bildrate.

## Probleme

- **Das Setup lehnt das Abbild ab:** Nur die europäische Disc UCES01420 passt. Veränderte oder
  unvollständige Abbilder werden abgelehnt, weil das übersetzte Programm genau zum Original passen muss.
- **Virenscanner-Warnung:** Das Setup startet einen Compiler und erzeugt auf deinem PC ein neues, nicht
  signiertes Programm. Das finden manche Scanner verdächtig. Du kannst alles auch selbst aus dem Quellcode
  bauen (siehe unten).
- **Keine Musik:** Die FFmpeg-DLLs neben `EverybodysTennisRecomp.exe` fehlen.
- **Menütexte sehen anders aus als auf der PSP:** Die Firmware-Schrift der PSP wurde nicht gefunden.
  PPSSPP vor dem Setup installieren oder `ltn8.pgf` nach `data\font` kopieren.
- Das Protokoll des letzten Starts steht in `tennis.log`, das des Setups in
  `%TEMP%\EverybodysTennisRecomp-setup.log`.

## Aus dem Quellcode bauen

Siehe [README.md](README.md#building-from-source) (englisch). Technische Einzelheiten auf Deutsch stehen in
[docs/technik.de.md](docs/technik.de.md).

## Lizenz

Der Quellcode steht unter der [MIT-Lizenz](LICENSE). Fremdkomponenten: [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
*Everybody's Tennis* und alle Inhalte gehören Sony Interactive Entertainment.
