# Everybody's Tennis Recomp 0.4

[Deutsch](#deutsch)

> **No game data is included.** You need an image of your own European disc (**UCES01420**).

## What's new since 0.3

### Windows and Android
- **HDR, glow and generated pictures now work with Vulkan.** Direct3D was removed
- Less work for the graphics chip: in matches, a picture took roughly 10–20 % less graphics time on the test PC
- The compiled shaders are kept, so generated pictures start faster from the second start on

### Android
- **HDR** on screens with HDR10
- **Generated pictures** (2x, 4x or 8x) with your own `Lossless.dll`. Choose the file under **Picture → Generated pictures**
- **Turnip drivers**: import a driver as a zip file under **Picture → Graphics driver** (only phones with Adreno graphics).
  If the driver does not work, the app goes back to the phone's own driver. No driver is included
- Two switches for imported drivers: **Drawing method** (against picture errors) and **Help against flicker**

### Windows
- The renderer is now simply called **Vulkan**. Without Vulkan only the slow software renderer works
- The desktop icon is now the same tennis ball as in the program

## Install or update on Windows

1. Download `EverybodysTennisRecomp-Setup-0.4.exe`.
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

- The Android app was tested in an emulator, not yet on a real phone. HDR was not tested on a real phone screen.
- Turnip drivers were not tested on a real Adreno phone.
- With generated pictures, the first start takes a few seconds longer.
- The two-player mode was tested with scripted input, not with two real controllers.
- The optional data install of the PSP version is not supported. Choose **No** when the game asks.

---

<a id="deutsch"></a>
# Deutsch

> **Es sind keine Spieldaten enthalten.** Du brauchst ein Abbild deiner eigenen europäischen Disc (**UCES01420**).

## Neu seit 0.3

### Windows und Android
- **HDR, Leuchten und Zwischenbilder laufen jetzt mit Vulkan.** Direct3D wurde entfernt
- Weniger Arbeit für den Grafikchip: Im Match brauchte ein Bild auf dem Test-PC grob 10–20 % weniger Grafikzeit
- Die fertigen Shader werden gespeichert. Zwischenbilder starten dadurch ab dem zweiten Mal schneller

### Android
- **HDR** auf Bildschirmen mit HDR10
- **Zwischenbilder** (2x, 4x oder 8x) mit deiner eigenen `Lossless.dll`. Die Datei wählst du unter **Bild → Zwischenbilder**
- **Turnip-Treiber**: einen Treiber als ZIP-Datei unter **Bild → Grafiktreiber** importieren (nur Handys mit
  Adreno-Grafik). Läuft er nicht, nimmt die App wieder den Treiber des Handys. Es ist kein Treiber enthalten
- Zwei Schalter für importierte Treiber: **Zeichenart** (gegen Bildfehler) und **Hilfe gegen Flackern**

### Windows
- Der Renderer heißt jetzt einfach **Vulkan**. Ohne Vulkan läuft nur der langsame Software-Renderer
- Das Desktop-Symbol ist jetzt derselbe Tennisball wie im Programm

## Auf Windows installieren oder aktualisieren

1. `EverybodysTennisRecomp-Setup-0.4.exe` herunterladen.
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

- Die Android-App ist im Emulator getestet, noch nicht auf einem echten Handy. HDR ist nicht auf einem echten
  Handybildschirm getestet.
- Turnip-Treiber sind nicht auf einem echten Adreno-Handy getestet.
- Mit Zwischenbildern dauert der erste Start ein paar Sekunden länger.
- Der Zwei-Spieler-Modus ist mit Eingabeskripten getestet, nicht mit zwei echten Controllern.
- Die optionale Daten-Installation der PSP-Fassung wird nicht unterstützt. Bei der Frage **Nein** wählen.
