# Everybody's Tennis Recomp 0.6

[Deutsch](#deutsch)

> **No game data is included.** You need an image of your own European disc (**UCES01420**).

## What's new since 0.5

### Windows and Android
- **The crowd no longer claps all the time.** On some courts, for example the Shiranui court, the audience clapped (sound
  and animation) during the whole match. Now it claps like on the PSP: at the start and after a point
- **Two-player mode: the chosen court is played.** In free play with player 2 as opponent, another court was often
  loaded (mostly Nagisa Hill) instead of the one chosen in the settings

### Windows
- Bigger sound buffer (about 90 ms instead of 45 ms), like on Android, against crackling at a steady frame rate.
  The sound comes about 45 ms later

### Android
- **Sound after the background:** when the app was in the background for a few minutes, the game went on without sound
  until the app was restarted. The sound now starts again by itself

## Install or update on Windows

1. Download `EverybodysTennisRecomp-Setup-0.6.exe`.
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

- The Android sound fix was only built, not tested on a real phone.
- Whether the bigger buffer stops crackling on every PC is not tested. The two-player court was tested with one court
  (the Shiranui court).
- Not supported on Android: CHD files that need a parent file, use zstd or were made with `createcd`.
- Do not move or delete the disc image: the app reads it from where it is. If you move it, choose it again.
- **Imported drivers (Turnip):** HDR together with generated pictures can cause problems, for example a pale picture.
  Then turn off one of the two, or use the phone's own driver.
- With generated pictures, the first start takes a few seconds longer.
- The two-player mode was tested with the keyboard, not with two real controllers.
- The optional data install of the PSP version is not supported. Choose **No** when the game asks.

---

<a id="deutsch"></a>
# Deutsch

> **Es sind keine Spieldaten enthalten.** Du brauchst ein Abbild deiner eigenen europäischen Disc (**UCES01420**).

## Neu seit 0.5

### Windows und Android
- **Die Zuschauer klatschen nicht mehr ununterbrochen.** Auf manchen Plätzen, zum Beispiel der Königlichen
  Shiranui-Anlage, klatschte das Publikum (Ton und Animation) das ganze Match über. Jetzt klatscht es wie auf der PSP:
  am Anfang und nach einem Punkt
- **Zwei-Spieler-Modus: Der gewählte Platz wird gespielt.** Im freien Spiel mit Spieler 2 als Gegner kam oft ein
  anderer Platz (meist Nagisa-Hill) statt des in den Einstellungen gewählten

### Windows
- Größerer Tonpuffer (etwa 90 ms statt 45 ms), wie auf Android, gegen Kratzen bei stabiler Bildrate. Der Ton kommt
  dadurch etwa 45 ms später

### Android
- **Ton nach dem Hintergrund:** War die App ein paar Minuten im Hintergrund, lief das Spiel danach ohne Ton weiter, bis
  die App neu gestartet wurde. Jetzt startet der Ton von selbst wieder

## Auf Windows installieren oder aktualisieren

1. `EverybodysTennisRecomp-Setup-0.6.exe` herunterladen.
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

- Der Ton-Fix für Android ist nur gebaut, nicht auf einem echten Handy getestet.
- Ob der größere Puffer das Kratzen auf jedem PC beseitigt, ist nicht getestet. Der Platz im Zwei-Spieler-Modus ist mit
  einem Platz (Königliche Shiranui-Anlage) getestet.
- Auf Android nicht unterstützt: CHD-Dateien, die eine zweite CHD brauchen, zstd nutzen oder mit `createcd` erstellt wurden.
- Das Spielabbild nicht verschieben oder löschen: Die App liest es von dort. Verschiebst du es, wähle es neu aus.
- **Importierte Treiber (Turnip):** HDR und Zwischenbilder zusammen können Probleme machen, zum Beispiel ein blasses
  Bild. Dann eins von beiden ausschalten oder den Treiber des Handys nehmen.
- Mit Zwischenbildern dauert der erste Start ein paar Sekunden länger.
- Der Zwei-Spieler-Modus ist mit der Tastatur getestet, nicht mit zwei echten Controllern.
- Die optionale Daten-Installation der PSP-Fassung wird nicht unterstützt. Bei der Frage **Nein** wählen.
