# Everybody's Tennis Recomp 1.0

[Deutsch](#deutsch)

> **No game data is included.** You need an image of your own European disc (**UCES01420**).

![Laguna Beach: PSP original on the left, new look with HD textures on the right](https://raw.githubusercontent.com/simonizer2409/EverybodysTennis-Recomp/main/docs/bilder/platz-1.jpg)

## What's new since 0.9

### New look (Windows and Android)
- Real sunlight with shadows, reflections in the water and rounder shapes
- The court **Laguna Beach** with new boards, plants, rocks, furniture, umbrellas and flags
- The player **Amorette** with new hair, hands and all three outfits, and a new racket
- Newly drawn displays: score, stamina, serve choices, pause menu
- It is **off at first**. Windows: *Settings → Video → New look*. Android: *Picture → New look*
- For weaker graphics cards, Windows has a second switch, *New look: lighter*. Android always uses this lighter version
- It looks best with the texture pack [Everybody's Tennis HD Textures](https://github.com/simonizer2409/EverybodysTennis-texture-pack/releases/latest)

Left the PSP original, right the new look with the texture pack, both in Full HD:

![First outfit](https://raw.githubusercontent.com/simonizer2409/EverybodysTennis-Recomp/main/docs/bilder/outfit-1.jpg)
![Second outfit](https://raw.githubusercontent.com/simonizer2409/EverybodysTennis-Recomp/main/docs/bilder/outfit-2.jpg)

More pictures are in the [README](https://github.com/simonizer2409/EverybodysTennis-Recomp#new-look).

### Android: a ready app
- The APK is now a **normal download**. No PC is needed any more
- The app translates the game from your own disc image on the phone, each time the game starts. The APK contains no game data
- **Jun:** the Windows setup can still make an app with Jun, so the image of your PS2 disc stays on the PC. You can also choose
  the folder `ps2` of the Windows version in the app
- The licenses are now shown in the app
- **Much smoother:** the work is shared out better between the processor cores. On a phone with a Snapdragon 8 Elite Gen 5, the new
  look at 4x resolution with generated pictures (2x, your own Lossless.dll) ran at 59 pictures per second on average

### Windows: smoother generated pictures
- With VSync, generated pictures (Lossless.dll) could slow the whole game down. This is fixed

## Install or update on Windows

1. Download `EverybodysTennisRecomp-Setup-1.0.exe`.
2. Run it, tick **Windows** and select your disc image (`.iso` or `.chd`). Windows may warn because the setup is not
   signed: **More info → Run anyway**.
3. Optional: select the image of your PS2 disc (`.iso` or `.chd`) for Jun.
4. Wait a few minutes while the game is built on your PC.

**Updating:** close the game and install into the same folder. Saves and settings are kept. If Jun is already set up, she
stays, also when you leave the PS2 field empty.

## Install on Android

1. Download `EverybodysTennisRecomp-1.0.apk` on the phone, tap it and allow the installation.
2. Copy your PSP disc image (`.iso` or `.chd`) to the phone.
3. Open the app and choose your disc image.

**With Jun:** run the Windows setup, tick **Android** and select both disc images. Then install the finished
`EverybodysTennis.apk` instead. It contains data from your PS2 disc: **do not share or upload it.**

> **Coming from version 0.9 or older?** The ready APK does not install over an app you made with the setup. Export your save in
> the old app first, uninstall it, install the new one and import the save. An app made with the setup on the same PC does
> install over the old one.

The checksums of both files are in `SHA256SUMS.txt`.

## Known limitations

**New look**
- So far one court and one player. Other courts, players and the opponents look as before
- It needs Vulkan and much more graphics power
- The newly drawn words exist only for the German game language
- On Android it was measured on one fast phone only. Slower phones may need a lower resolution

**Android**
- The app was tested in the emulator and on one phone.
- Not supported: CHD files that need a parent file, use zstd or were made with `createcd`.
- Do not move or delete the disc image: the app reads it from where it is. If you move it, choose it again.
- **Imported drivers (Turnip):** HDR together with generated pictures can cause problems, for example a pale picture.
  Then turn off one of the two, or use the phone's own driver.
- Android does not allow choosing the folder *Download* itself for texture packs. Use a folder inside.

**Jun**
- She takes Amorette's place inside the game. The two share slot, records and unlocks, except for the loyalty.
- If both players choose Jun in two-player mode, they wear the same costume.
- Her shadow and a few pictures in the menus are still Amorette's.
- The PS2 image must be the European version. CHD files that use zstd or need a parent file do not work.

**General**
- Texture packs need Vulkan. Only KTX2 pictures (UASTC) with names made with `xxh64` and `ignoreAddress = true` are read, not PNG.
- With generated pictures, the first start takes a few seconds longer.
- The two-player mode was tested with the keyboard, not with two real controllers.
- The optional data install of the PSP version is not supported. Choose **No** when the game asks.

---

<a id="deutsch"></a>
# Deutsch

> **Es sind keine Spieldaten enthalten.** Du brauchst ein Abbild deiner eigenen europäischen Disc (**UCES01420**).

## Neu seit 0.9

### Neuer Look (Windows und Android)
- Echtes Sonnenlicht mit Schatten, Spiegelungen im Wasser und rundere Formen
- Der Platz **Laguna Beach** mit neuen Brettern, Pflanzen, Felsen, Möbeln, Schirmen und Fahnen
- Die Spielerin **Amorette** mit neuen Haaren, Händen und allen drei Outfits, dazu ein neuer Schläger
- Neu gezeichnete Anzeigen: Punktestand, Ausdauer, Aufschlagwahl, Pausenmenü
- Er ist **zuerst aus**. Windows: *Einstellungen → Bild → Neuer Look*. Android: *Bild → Neuer Look*
- Für schwächere Grafikkarten hat Windows einen zweiten Schalter, *Neuer Look: sparsam*. Android nutzt diese Fassung immer
- Am besten sieht er mit dem Texturpaket [Everybody's Tennis HD-Texturen](https://github.com/simonizer2409/EverybodysTennis-texture-pack/releases/latest) aus

Vergleichsbilder stehen oben und in der [README](https://github.com/simonizer2409/EverybodysTennis-Recomp/blob/main/README.de.md#neuer-look):
links das PSP-Original, rechts der Neue Look mit Texturpaket, beides in Full HD.

### Android: eine fertige App
- Die APK ist jetzt ein **normaler Download**. Einen PC brauchst du nicht mehr
- Die App übersetzt das Spiel auf dem Handy aus deinem eigenen Spielabbild, bei jedem Spielstart. Die APK enthält keine Spieldaten
- **Jun:** Das Windows-Setup kann weiterhin eine App mit Jun erstellen, das Abbild deiner PS2-Disc bleibt also auf dem PC. Du kannst
  auch den Ordner `ps2` der Windows-Fassung in der App auswählen
- Die Lizenzen stehen jetzt in der App
- **Deutlich flüssiger:** Die Arbeit ist besser auf die Prozessorkerne verteilt. Auf einem Handy mit Snapdragon 8 Elite Gen 5 lief der
  Neue Look bei 4-facher Auflösung mit Zwischenbildern (2x, eigene Lossless.dll) im Schnitt mit 59 Bildern pro Sekunde

### Windows: Zwischenbilder laufen flüssiger
- Zusammen mit VSync konnten die Zwischenbilder (Lossless.dll) das ganze Spiel ausbremsen. Das ist behoben

## Auf Windows installieren oder aktualisieren

1. `EverybodysTennisRecomp-Setup-1.0.exe` herunterladen.
2. Starten, **Windows** ankreuzen und dein Spielabbild (`.iso` oder `.chd`) wählen. Windows warnt eventuell, weil das
   Setup nicht signiert ist: **Weitere Informationen → Trotzdem ausführen**.
3. Optional: das Abbild deiner PS2-Disc (`.iso` oder `.chd`) für Jun wählen.
4. Ein paar Minuten warten. Das Spiel wird auf deinem PC gebaut.

**Update:** Spiel beenden und in denselben Ordner installieren. Spielstände und Einstellungen bleiben. Ist Jun schon
eingerichtet, bleibt sie erhalten, auch wenn du das PS2-Feld leer lässt.

## Auf Android installieren

1. `EverybodysTennisRecomp-1.0.apk` auf dem Handy herunterladen, antippen und die Installation erlauben.
2. Dein PSP-Spielabbild (`.iso` oder `.chd`) auf das Handy kopieren.
3. Die App öffnen und dein Spielabbild auswählen.

**Mit Jun:** das Windows-Setup starten, **Android** ankreuzen und beide Abbilder wählen. Installiere dann stattdessen die fertige
`EverybodysTennis.apk`. Sie enthält Daten deiner PS2-Disc: **nicht weitergeben oder hochladen.**

> **Du hast schon Version 0.9 oder älter?** Die fertige APK lässt sich nicht über eine App installieren, die du mit dem Setup
> erstellt hast. Exportiere zuerst in der alten App den Spielstand, deinstalliere sie, installiere die neue und importiere den
> Spielstand. Eine auf demselben PC mit dem Setup erstellte App lässt sich über die alte installieren.

Die Prüfsummen beider Dateien stehen in `SHA256SUMS.txt`.

## Bekannte Grenzen

**Neuer Look**
- Bisher ein Platz und eine Spielerin. Andere Plätze, Spieler und die Gegner sehen aus wie bisher
- Er braucht Vulkan und deutlich mehr Grafikleistung
- Die neu gezeichneten Wörter gibt es nur für die Spielsprache Deutsch
- Auf Android nur auf einem schnellen Handy gemessen. Langsamere brauchen eventuell eine niedrigere Auflösung

**Android**
- Die App ist im Emulator und auf einem Handy getestet.
- Nicht unterstützt: CHD-Dateien, die eine zweite CHD brauchen, zstd nutzen oder mit `createcd` erstellt wurden.
- Das Spielabbild nicht verschieben oder löschen: Die App liest es von dort. Verschiebst du es, wähle es neu aus.
- **Importierte Treiber (Turnip):** HDR und Zwischenbilder zusammen können Probleme machen, zum Beispiel ein blasses
  Bild. Dann eins von beiden ausschalten oder den Treiber des Handys nehmen.
- Den Ordner *Download* selbst lässt Android für Texturpakete nicht auswählen. Nimm einen Ordner darin.

**Jun**
- Sie nimmt im Spiel Amorettes Platz ein. Beide teilen sich Platz, Statistik und Freischaltungen, nur die Loyalität ist getrennt.
- Wählen im Zwei-Spieler-Modus beide Spieler Jun, tragen sie dasselbe Kostüm.
- Ihr Schatten und einzelne Bilder in den Menüs sind noch die von Amorette.
- Das PS2-Abbild muss die europäische Fassung sein. CHD-Dateien, die zstd nutzen oder eine zweite CHD brauchen, gehen nicht.

**Allgemein**
- Texturpakete brauchen Vulkan. Gelesen werden nur KTX2-Bilder (UASTC) mit Namen nach `xxh64` und `ignoreAddress = true`, kein PNG.
- Mit Zwischenbildern dauert der erste Start ein paar Sekunden länger.
- Der Zwei-Spieler-Modus ist mit der Tastatur getestet, nicht mit zwei echten Controllern.
- Die optionale Daten-Installation der PSP-Fassung wird nicht unterstützt. Bei der Frage **Nein** wählen.
