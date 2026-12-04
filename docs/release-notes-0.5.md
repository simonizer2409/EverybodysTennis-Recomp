# Everybody's Tennis Recomp 0.5

[Deutsch](#deutsch)

> **No game data is included.** You need an image of your own European disc (**UCES01420**).

## What's new since 0.4

### Windows and Android
- **Smoother matches:** much unnecessary work was removed. In a doubles match on the Android emulator, the game went from
  20–26 to about 30 pictures per second, and more computing time stays free
- Large textures are only loaded again where they changed
- Faster game code: checks at every function call were removed
- "Lower when behind" only starts after four slow seconds in a row. Before, one slow second was enough
- **Generated pictures** pause by themselves when they slow the game down
- Generated pictures now use the Vulkan shaders that come with `Lossless.dll`. With imported drivers the app uses
  their 16-bit versions, which makes generated pictures with Turnip much faster
- Compiled shaders of the game are kept, so there should be fewer short stops from the second start on

### Android
- **The app now reads `.chd` images directly.** They are not unpacked, so they take less space on the phone
- After importing a save, the app says that it was copied. The original can then be moved or deleted
- The app tells Android how much power it needs (Android 13 or newer, if the phone supports it)
- The game sleeps while it waits, which should keep the phone cooler
- Imported drivers: changed waiting for the screen, and the app asks for a steady screen rate
- **New: General → Save the log**, to find out what goes wrong

## Install or update on Windows

1. Download `EverybodysTennisRecomp-Setup-0.5.exe`.
2. Run it, tick **Windows** and select your disc image (`.iso` or `.chd`). Windows may warn because the setup is not
   signed: **More info → Run anyway**.
3. Wait a few minutes while the game is built on your PC.

**Updating:** close the game and install into the same folder. Saves and settings are kept.

## Install on Android

1. Run the same setup and tick **Android**.
2. Copy `EverybodysTennis.apk` and your disc image (`.iso` or `.chd`) to the phone.
3. Tap the APK on the phone and allow the installation.
4. Open the app and choose your disc image.

> The finished APK contains parts of your game. **Do not share or upload it.**

Updates install over the old app if you build them on the same PC. The signing key is in
`%LOCALAPPDATA%\EverybodysTennisRecomp\android-key.txt`.

The checksum of the setup is in `SHA256SUMS.txt`.

## Known limitations

- Not supported on Android: CHD files that need a parent file, use zstd or were made with `createcd`.
- Do not move or delete the disc image: the app reads it from where it is. If you move it, choose it again.
- Most speed improvements were measured in the Android emulator.
- **Imported drivers (Turnip):** HDR together with generated pictures can cause problems, for example a pale picture.
  Then turn off one of the two, or use the phone's own driver.
- With generated pictures, the first start takes a few seconds longer.
- The two-player mode was tested with scripted input, not with two real controllers.
- The optional data install of the PSP version is not supported. Choose **No** when the game asks.

---

<a id="deutsch"></a>
# Deutsch

> **Es sind keine Spieldaten enthalten.** Du brauchst ein Abbild deiner eigenen europäischen Disc (**UCES01420**).

## Neu seit 0.4

### Windows und Android
- **Flüssigere Matches:** viel unnötige Arbeit ist weg. In einem Doppel im Android-Emulator stieg das Spiel von 20–26 auf
  etwa 30 Bilder pro Sekunde, und es bleibt mehr Rechenzeit frei
- Große Texturen werden nur noch dort neu geladen, wo sie sich geändert haben
- Schnellerer Spielcode: Prüfungen bei jedem Funktionsaufruf sind weg
- „Bei Rückstand weniger Bilder“ greift erst nach vier langsamen Sekunden hintereinander. Vorher reichte eine
- **Zwischenbilder** pausieren von selbst, wenn sie das Spiel bremsen
- Zwischenbilder nutzen jetzt die Vulkan-Shader, die in `Lossless.dll` stecken. Mit importierten Treibern nimmt die App
  deren 16-Bit-Fassung. Dadurch sind Zwischenbilder mit Turnip viel schneller
- Fertige Shader des Spiels werden gespeichert. Dadurch sollte es ab dem zweiten Start seltener kurz stocken

### Android
- **Die App liest jetzt auch `.chd`-Abbilder direkt.** Sie werden nicht entpackt und brauchen weniger Platz auf dem Handy
- Nach dem Import eines Spielstands sagt die App, dass er kopiert wurde. Das Original kann dann verschoben oder gelöscht werden
- Die App sagt Android, wie viel Leistung sie braucht (ab Android 13, wenn das Handy es unterstützt)
- Das Spiel schläft beim Warten. Das sollte das Handy kühler halten
- Importierte Treiber: anderes Warten auf den Bildschirm, und die App bittet um eine gleichmäßige Bildrate
- **Neu: Allgemein → Protokoll speichern**, um Fehler zu finden

## Auf Windows installieren oder aktualisieren

1. `EverybodysTennisRecomp-Setup-0.5.exe` herunterladen.
2. Starten, **Windows** ankreuzen und dein Spielabbild (`.iso` oder `.chd`) wählen. Windows warnt eventuell, weil das
   Setup nicht signiert ist: **Weitere Informationen → Trotzdem ausführen**.
3. Ein paar Minuten warten. Das Spiel wird auf deinem PC gebaut.

**Update:** Spiel beenden und in denselben Ordner installieren. Spielstände und Einstellungen bleiben.

## Auf Android installieren

1. Dasselbe Setup starten und **Android** ankreuzen.
2. `EverybodysTennis.apk` und dein Spielabbild (`.iso` oder `.chd`) auf das Handy kopieren.
3. Die APK auf dem Handy antippen und die Installation erlauben.
4. Die App öffnen und dein Spielabbild auswählen.

> Die fertige APK enthält Teile deines Spiels. **Nicht weitergeben oder hochladen.**

Updates lassen sich über die alte App installieren, wenn du sie auf demselben PC baust. Der Signaturschlüssel liegt in
`%LOCALAPPDATA%\EverybodysTennisRecomp\android-key.txt`.

Die Prüfsumme des Setups steht in `SHA256SUMS.txt`.

## Bekannte Grenzen

- Auf Android nicht unterstützt: CHD-Dateien, die eine zweite CHD brauchen, zstd nutzen oder mit `createcd` erstellt wurden.
- Das Spielabbild nicht verschieben oder löschen: Die App liest es von dort. Verschiebst du es, wähle es neu aus.
- Die meisten Verbesserungen sind im Android-Emulator gemessen.
- **Importierte Treiber (Turnip):** HDR und Zwischenbilder zusammen können Probleme machen, zum Beispiel ein blasses
  Bild. Dann eins von beiden ausschalten oder den Treiber des Handys nehmen.
- Mit Zwischenbildern dauert der erste Start ein paar Sekunden länger.
- Der Zwei-Spieler-Modus ist mit Eingabeskripten getestet, nicht mit zwei echten Controllern.
- Die optionale Daten-Installation der PSP-Fassung wird nicht unterstützt. Bei der Frage **Nein** wählen.
