# Everybody's Tennis Recomp 0.3

[Deutsch](#deutsch)

> **No game data is included.** You need an image of your own European disc (**UCES01420**).

## What's new since 0.2

### Android
- **New: an Android app** for phones and tablets with Android 10 or newer (64-bit, Vulkan graphics)
- The setup builds the app on your PC from your own disc image
- One setup for everything: choose **Windows**, **Android** or both
- Start screen for all settings: picture, sound, controllers and touch controls. It uses the colours of your phone
- Touch controls on the screen, with adjustable size and opacity
- **Import and export saves** (ZIP or folder). Saves from a PSP, PPSSPP or the Windows version work
- Two players with two controllers

### Windows
- **Vulkan** as a new renderer. HDR, glow and generated pictures still need Direct3D 11
- New picture format **19.5:9** (also on Android)

## Install or update on Windows

1. Download `EverybodysTennisRecomp-Setup-0.3.exe`.
2. Run it, tick **Windows** and select your disc image (`.iso` or `.chd`). Windows may warn because the setup is not
   signed: **More info → Run anyway**.
3. Wait a few minutes while the game is built on your PC.

**Updating:** close the game and install into the same folder. Saves and settings are kept.

## Install on Android

1. Run the same setup and tick **Android**.
2. Copy `EverybodysTennis.apk` and your disc image (`.iso`) to the phone.
3. Tap the APK on the phone and allow the installation.
4. Open the app and choose your disc image.

> The finished APK contains parts of your game. **Do not share or upload it.**

Updates install over the old app if you build them on the same PC. The signing key is in
`%LOCALAPPDATA%\EverybodysTennisRecomp\android-key.txt`.

The checksum of the setup is in `SHA256SUMS.txt`.

## Known limitations

- The Android app was tested in an emulator, not yet on a real phone.
- The two-player mode was tested with scripted input, not with two real controllers.
- The optional data install of the PSP version is not supported. Choose **No** when the game asks.

---

<a id="deutsch"></a>
# Deutsch

> **Es sind keine Spieldaten enthalten.** Du brauchst ein Abbild deiner eigenen europäischen Disc (**UCES01420**).

## Neu seit 0.2

### Android
- **Neu: eine Android-App** für Handys und Tablets ab Android 10 (64 Bit, Grafik mit Vulkan)
- Das Setup baut die App auf deinem PC aus deinem eigenen Spielabbild
- Ein Setup für alles: **Windows**, **Android** oder beides auswählen
- Startbildschirm für alle Einstellungen: Bild, Ton, Controller und Touch-Tasten. Er nutzt die Farben deines Handys
- Touch-Tasten auf dem Bildschirm, Größe und Deckkraft einstellbar
- **Spielstände importieren und exportieren** (ZIP oder Ordner). Das geht mit Spielständen von PSP, PPSSPP und der
  Windows-Fassung
- Zu zweit mit zwei Controllern

### Windows
- **Vulkan** als neuer Renderer. HDR, Leuchten und Zwischenbilder brauchen weiterhin Direct3D 11
- Neues Bildformat **19,5:9** (auch auf Android)

## Auf Windows installieren oder aktualisieren

1. `EverybodysTennisRecomp-Setup-0.3.exe` herunterladen.
2. Starten, **Windows** ankreuzen und dein Spielabbild (`.iso` oder `.chd`) wählen. Windows warnt eventuell, weil das
   Setup nicht signiert ist: **Weitere Informationen → Trotzdem ausführen**.
3. Ein paar Minuten warten. Das Spiel wird auf deinem PC gebaut.

**Update:** Spiel beenden und in denselben Ordner installieren. Spielstände und Einstellungen bleiben.

## Auf Android installieren

1. Dasselbe Setup starten und **Android** ankreuzen.
2. `EverybodysTennis.apk` und dein Spielabbild (`.iso`) auf das Handy kopieren.
3. Die APK auf dem Handy antippen und die Installation erlauben.
4. Die App öffnen und dein Spielabbild auswählen.

> Die fertige APK enthält Teile deines Spiels. **Nicht weitergeben oder hochladen.**

Updates lassen sich über die alte App installieren, wenn du sie auf demselben PC baust. Der Signaturschlüssel liegt in
`%LOCALAPPDATA%\EverybodysTennisRecomp\android-key.txt`.

Die Prüfsumme des Setups steht in `SHA256SUMS.txt`.

## Bekannte Grenzen

- Die Android-App ist im Emulator getestet, noch nicht auf einem echten Handy.
- Der Zwei-Spieler-Modus ist mit Eingabeskripten getestet, nicht mit zwei echten Controllern.
- Die optionale Daten-Installation der PSP-Fassung wird nicht unterstützt. Bei der Frage **Nein** wählen.
