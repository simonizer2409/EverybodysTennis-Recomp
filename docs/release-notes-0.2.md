# Everybody's Tennis Recomp 0.2

[Deutsch](#deutsch)

> **No game data is included.** You need an image of your own European disc (**UCES01420**).

## What's new since 0.1

### Menu
- New pause and settings menu (**Esc**, **F1** or **Select + Start**), for keyboard, mouse and controller
- Settings are sorted into tabs and sections, with a short explanation and a preview picture

### Picture
- Anti-aliasing (MSAA, FXAA) and anisotropic filtering
- Sharper upscaling, sharper game text and smoother 2D pictures
- Colour settings: brightness, contrast, saturation and glow
- **HDR output** for HDR screens (turn HDR on in Windows first)
- VSync, and an option that lowers the frame rate when the PC cannot keep up
- **Generated pictures** (2x, 4x or 8x). This needs your own `Lossless.dll` from the program *Lossless Scaling*;
  it is **not** included. The game itself still runs at 30 frames per second.

The picture settings above need the graphics card renderer. Only "Lower when behind" works with both.

### Two players on one PC (singles)
- Level and opponent screens no longer appear
- Player 2 chooses right after player 1. A sign next to the title shows whose turn it is
- The overview shows both chosen characters, instead of player 2 on the left and a question mark on the right
- **Change Character** after a match now lets both players choose again
- Fixed: after giving up a match, level and opponent screens appeared again
- **Rematch** keeps both characters and controllers
- Player 2 shows a rank too. It is the same as player 1's, because both use one save

### Controls
- Choose the device for each player
- Remap keys and controller buttons for each player
- Player 2 can use the keyboard (number pad)

### Other
- Fast loading: leaves out waiting times while the game loads silently
- The frame rate display also shows generated pictures

## Install or update

1. Download `EverybodysTennisRecomp-Setup-0.2.exe`.
2. Run it and select your disc image (`.iso` or `.chd`). Windows may warn because the setup is not signed:
   **More info → Run anyway**.
3. Wait two to ten minutes while the game is built on your PC.

**Updating from 0.1:** close the game and install into the same folder. Saves and settings are kept.

The checksum of the setup is in `SHA256SUMS.txt`.

## Known limitations

- The two-player mode was tested with scripted input, not with two real controllers.
- The optional data install of the PSP version is not supported. Choose **No** when the game asks.

---

<a id="deutsch"></a>
# Deutsch

> **Es sind keine Spieldaten enthalten.** Du brauchst ein Abbild deiner eigenen europäischen Disc (**UCES01420**).

## Neu seit 0.1

### Menü
- Neues Pausen- und Einstellungsmenü (**Esc**, **F1** oder **Select + Start**) für Tastatur, Maus und Controller
- Einstellungen in Reitern und Abschnitten, mit kurzer Erklärung und Vorschaubild

### Bild
- Kantenglättung (MSAA, FXAA) und anisotrope Filterung
- Schärferes Hochskalieren, schärfere Spieltexte und glattere 2D-Grafiken
- Farbeinstellungen: Helligkeit, Kontrast, Sättigung und Leuchten
- **HDR-Ausgabe** für HDR-Bildschirme (HDR zuerst in Windows einschalten)
- VSync und eine Option, die die Bildrate senkt, wenn der PC nicht mitkommt
- **Zwischenbilder** (2x, 4x oder 8x). Dafür brauchst du deine eigene `Lossless.dll` aus dem Programm
  *Lossless Scaling*; sie ist **nicht** enthalten. Das Spiel selbst läuft weiter mit 30 Bildern pro Sekunde.

Diese Bildeinstellungen brauchen den Grafikkarten-Renderer. Nur „Bildrate bei Überlast senken“ geht mit beiden.

### Zu zweit an einem PC (Einzel)
- Niveau und Gegnerwahl erscheinen nicht mehr
- Spieler 2 wählt direkt nach Spieler 1. Ein Schild neben dem Titel zeigt, wer dran ist
- Die Übersicht zeigt beide gewählten Figuren. Vorher stand links Spieler 2 und rechts ein Fragezeichen
- **Charakter ändern** nach einem Match lässt jetzt beide Spieler neu wählen
- Behoben: Nach dem Aufgeben erschienen Niveau und Gegnerwahl wieder
- **Revanche** behält beide Figuren und Controller
- Auch Spieler 2 zeigt einen Status. Er ist derselbe wie bei Spieler 1, weil beide einen Spielstand nutzen

### Steuerung
- Gerät für jeden Spieler wählbar
- Tasten und Controller-Knöpfe für jeden Spieler frei belegbar
- Spieler 2 kann die Tastatur nutzen (Ziffernblock)

### Sonstiges
- Schnelles Laden: lässt Wartezeiten weg, solange das Spiel lautlos lädt
- Die Bildraten-Anzeige zeigt auch die Zwischenbilder

## Installieren oder aktualisieren

1. `EverybodysTennisRecomp-Setup-0.2.exe` herunterladen.
2. Starten und dein Spielabbild (`.iso` oder `.chd`) wählen. Windows warnt eventuell, weil das Setup nicht
   signiert ist: **Weitere Informationen → Trotzdem ausführen**.
3. Zwei bis zehn Minuten warten. Das Spiel wird auf deinem PC gebaut.

**Update von 0.1:** Spiel beenden und in denselben Ordner installieren. Spielstände und Einstellungen bleiben.

Die Prüfsumme des Setups steht in `SHA256SUMS.txt`.

## Bekannte Grenzen

- Der Zwei-Spieler-Modus ist mit Eingabeskripten getestet, nicht mit zwei echten Controllern.
- Die optionale Daten-Installation der PSP-Fassung wird nicht unterstützt. Bei der Frage **Nein** wählen.
