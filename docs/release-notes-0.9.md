# Everybody's Tennis Recomp 0.9

[Deutsch](#deutsch)

> **No game data is included.** You need an image of your own European disc (**UCES01420**).

## What's new since 0.8.2

### Windows and Android
- **Faces in the score display.** The round pictures beside the names and in the panel after each game were empty. They now
  show the players, in singles, doubles and two-player mode. Jun has her own face from the PS2 version
- **Multiplayer menu:** cancelling the search for rooms no longer crashes the game. (There is still no wireless play.)
- **Jun:**
  - After a match with her, the opponent selection shows the right faces again
  - Amorette as an opponent is no longer called "Jun"
  - Her picture on the loyalty screen now stays inside the heart. If Jun is already set up, select the image of your PS2 disc
    once more when you update; otherwise the old picture stays

The matching texture pack is version 1.1: [Everybody's Tennis HD Textures](https://github.com/simonizer2409/EverybodysTennis-texture-pack/releases/latest).
Version 1.0 keeps working.

## Install or update on Windows

1. Download `EverybodysTennisRecomp-Setup-0.9.exe`.
2. Run it, tick **Windows** and select your disc image (`.iso` or `.chd`). Windows may warn because the setup is not
   signed: **More info → Run anyway**.
3. Optional: select the image of your PS2 disc (`.iso` or `.chd`) for Jun.
4. Wait a few minutes while the game is built on your PC.

**Updating:** close the game and install into the same folder. Saves and settings are kept. If Jun is already set up, she
stays, also when you leave the PS2 field empty.

## Install on Android

1. Run the same setup and tick **Android**.
   Optional: select the image of your PS2 disc for Jun.
2. Copy `EverybodysTennis.apk` and your PSP disc image (`.iso` or `.chd`) to the phone.
3. Tap the APK on the phone and allow the installation.
4. Open the app and choose your disc image.

> The finished APK contains parts of your game and, with Jun, data from your PS2 disc. **Do not share or upload it.** The same goes for the folder `ps2` next to
> the Windows program.

Updates install over the old app if you build them on the same PC. The signing key is in
`%LOCALAPPDATA%\EverybodysTennisRecomp\android-key.txt`.

The checksum of the setup is in `SHA256SUMS.txt`.

## Known limitations

**Jun**
- On Android, Jun was tested in the emulator, not on a real phone.
- She takes Amorette's place inside the game: if you choose Jun, a teammate or opponent can still be Amorette, but
  Amorette and Jun share the same slot, records and unlocks except for the loyalty.
- If both players choose Jun in two-player mode, they wear the same costume.
- Her shadow and a few pictures in the menus are still Amorette's.
- The PS2 image must be the European version. CHD files that use zstd or need a parent file do not work.

**Texture packs**
- They need Vulkan; the software renderer shows the original textures.
- On Android they were tested in the emulator, not on a real phone.
- Android does not allow choosing the folder *Download* itself. Use a folder inside.
- Only KTX2 pictures (UASTC) with names made with `xxh64` and `ignoreAddress = true` are read, not PNG.

**General**
- The Android version was tested in the emulator, not on a real phone.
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

## Neu seit 0.8.2

### Windows und Android
- **Gesichter in der Match-Anzeige.** Die runden Bilder neben den Namen und in der Tafel nach jedem Spiel waren leer. Jetzt
  zeigen sie die Spieler, im Einzel, im Doppel und im Zwei-Spieler-Modus. Jun hat ihr eigenes Gesicht aus der PS2-Fassung
- **Mehrspieler-Menü:** Das Abbrechen der Raumsuche lässt das Spiel nicht mehr abstürzen. (Spielen über WLAN gibt es weiterhin nicht.)
- **Jun:**
  - Nach einem Match mit ihr zeigt die Gegnerauswahl wieder die richtigen Gesichter
  - Amorette als Gegnerin heißt nicht mehr „Jun“
  - Ihr Bild auf dem Loyalitätsbildschirm bleibt jetzt im Herz. Ist Jun schon eingerichtet, wähle beim Update das Abbild deiner
    PS2-Disc noch einmal aus, sonst bleibt das alte Bild

Das passende Texturpaket ist Version 1.1: [Everybody's Tennis HD-Texturen](https://github.com/simonizer2409/EverybodysTennis-texture-pack/releases/latest).
Version 1.0 läuft weiterhin.

## Auf Windows installieren oder aktualisieren

1. `EverybodysTennisRecomp-Setup-0.9.exe` herunterladen.
2. Starten, **Windows** ankreuzen und dein Spielabbild (`.iso` oder `.chd`) wählen. Windows warnt eventuell, weil das
   Setup nicht signiert ist: **Weitere Informationen → Trotzdem ausführen**.
3. Optional: das Abbild deiner PS2-Disc (`.iso` oder `.chd`) für Jun wählen.
4. Ein paar Minuten warten. Das Spiel wird auf deinem PC gebaut.

**Update:** Spiel beenden und in denselben Ordner installieren. Spielstände und Einstellungen bleiben. Ist Jun schon
eingerichtet, bleibt sie erhalten, auch wenn du das PS2-Feld leer lässt.

## Auf Android installieren

1. Dasselbe Setup starten und **Android** ankreuzen.
   Optional: das Abbild deiner PS2-Disc für Jun wählen.
2. `EverybodysTennis.apk` und dein PSP-Spielabbild (`.iso` oder `.chd`) auf das Handy kopieren.
3. Die APK auf dem Handy antippen und die Installation erlauben.
4. Die App öffnen und dein Spielabbild auswählen.

> Die fertige APK enthält Teile deines Spiels und mit Jun auch Daten deiner PS2-Disc. **Nicht weitergeben oder hochladen.** Dasselbe gilt für den Ordner `ps2`
> neben dem Windows-Programm.

Updates lassen sich über die alte App installieren, wenn du sie auf demselben PC baust. Der Signaturschlüssel liegt in
`%LOCALAPPDATA%\EverybodysTennisRecomp\android-key.txt`.

Die Prüfsumme des Setups steht in `SHA256SUMS.txt`.

## Bekannte Grenzen

**Jun**
- Auf Android ist Jun im Emulator getestet, nicht auf einem echten Handy.
- Sie nimmt im Spiel Amorettes Platz ein: Amorette kann weiterhin deine Partnerin oder Gegnerin sein, aber beide teilen
  sich denselben Platz samt Statistik und Freischaltungen, nur die Loyalität ist getrennt.
- Wählen im Zwei-Spieler-Modus beide Spieler Jun, tragen sie dasselbe Kostüm.
- Ihr Schatten und einzelne Bilder in den Menüs sind noch die von Amorette.
- Das PS2-Abbild muss die europäische Fassung sein. CHD-Dateien, die zstd nutzen oder eine zweite CHD brauchen, gehen nicht.

**Texturpakete**
- Sie brauchen Vulkan; der Software-Renderer zeigt die Originaltexturen.
- Auf Android im Emulator getestet, nicht auf einem echten Handy.
- Den Ordner *Download* selbst lässt Android nicht auswählen. Nimm einen Ordner darin.
- Gelesen werden nur KTX2-Bilder (UASTC) mit Namen nach `xxh64` und `ignoreAddress = true`, kein PNG.

**Allgemein**
- Die Android-Fassung ist im Emulator getestet, nicht auf einem echten Handy.
- Auf Android nicht unterstützt: CHD-Dateien, die eine zweite CHD brauchen, zstd nutzen oder mit `createcd` erstellt wurden.
- Das Spielabbild nicht verschieben oder löschen: Die App liest es von dort. Verschiebst du es, wähle es neu aus.
- **Importierte Treiber (Turnip):** HDR und Zwischenbilder zusammen können Probleme machen, zum Beispiel ein blasses
  Bild. Dann eins von beiden ausschalten oder den Treiber des Handys nehmen.
- Mit Zwischenbildern dauert der erste Start ein paar Sekunden länger.
- Der Zwei-Spieler-Modus ist mit der Tastatur getestet, nicht mit zwei echten Controllern.
- Die optionale Daten-Installation der PSP-Fassung wird nicht unterstützt. Bei der Frage **Nein** wählen.
