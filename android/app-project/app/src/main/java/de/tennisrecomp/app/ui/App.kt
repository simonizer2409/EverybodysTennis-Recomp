package de.tennisrecomp.app.ui

import android.text.Html
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyListScope
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Album
import androidx.compose.material.icons.rounded.Check
import androidx.compose.material.icons.rounded.Delete
import androidx.compose.material.icons.rounded.Description
import androidx.compose.material.icons.rounded.Download
import androidx.compose.material.icons.rounded.FolderOpen
import androidx.compose.material.icons.rounded.Image
import androidx.compose.material.icons.rounded.PlayArrow
import androidx.compose.material.icons.rounded.Save
import androidx.compose.material.icons.rounded.SportsEsports
import androidx.compose.material.icons.rounded.SportsTennis
import androidx.compose.material.icons.rounded.Tune
import androidx.compose.material.icons.rounded.Upload
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.Icon
import androidx.compose.material3.LargeTopAppBar
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.ListItem
import androidx.compose.material3.ListItemDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Slider
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.input.nestedscroll.nestedScroll
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import de.tennisrecomp.app.LauncherVm
import de.tennisrecomp.app.tr
import kotlin.math.roundToInt

private class Page(val title: String, val icon: ImageVector)

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun App(vm: LauncherVm, start: () -> Unit) {
    val pages = listOf(Page(tr("Spielen", "Play"), Icons.Rounded.SportsTennis), Page(tr("Bild", "Picture"), Icons.Rounded.Image),
        Page(tr("Steuerung", "Controls"), Icons.Rounded.SportsEsports), Page(tr("Allgemein", "General"), Icons.Rounded.Tune))
    var page by rememberSaveable { mutableStateOf(0) }
    val snack = remember { SnackbarHostState() }
    LaunchedEffect(Unit) { vm.messages.collect { snack.showSnackbar(it) } }
    val scroll = TopAppBarDefaults.exitUntilCollapsedScrollBehavior()
    Scaffold(
        modifier = Modifier.nestedScroll(scroll.nestedScrollConnection),
        snackbarHost = { SnackbarHost(snack) },
        topBar = { LargeTopAppBar(title = { Text(if (page == 0) "Everybody's Tennis Recomp" else pages[page].title, maxLines = 1, overflow = TextOverflow.Ellipsis) }, scrollBehavior = scroll) },
        bottomBar = { NavigationBar { pages.forEachIndexed { i, p -> NavigationBarItem(selected = page == i, onClick = { page = i }, icon = { Icon(p.icon, null) }, label = { Text(p.title) }) } } }
    ) { pad ->
        LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(16.dp, pad.calculateTopPadding(), 16.dp, pad.calculateBottomPadding() + 24.dp),
            verticalArrangement = Arrangement.spacedBy(2.dp), horizontalAlignment = Alignment.CenterHorizontally) {
            when (page) { 0 -> play(vm, start); 1 -> picture(vm); 2 -> controls(vm); else -> general(vm) }
        }
    }
}

// ---------------------------------------------------------------- pages

private fun LazyListScope.play(vm: LauncherVm, start: () -> Unit) {
    item { StartCard(vm, start) }
    item { Header(tr("Zwei Spieler", "Two players")) }
    item {
        Group(true, true) {
            Pick(vm, tr("Spieler 2 im Freien Spiel", "Player 2 in Free Play"), tr("Mit einem zweiten Controller", "With a second controller"), "multiplayer", "versus", 0,
                listOf(tr("Aus", "Off"), tr("Als Gegner", "As opponent"), tr("Doppel: als Partner", "Doubles: as partner")))
        }
    }
    item { Header(tr("Speicherdaten", "Save data")) }
    item { SaveCard(vm) }
}

@Composable
private fun StartCard(vm: LauncherVm, start: () -> Unit) {
    val pick = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { if (it != null) vm.chooseIso(it) }
    Card(colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.primaryContainer), shape = RoundedCornerShape(28.dp), modifier = Modifier.widthIn(max = 840.dp).fillMaxWidth()) {
        Column(Modifier.padding(24.dp), verticalArrangement = Arrangement.spacedBy(16.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(16.dp)) {
                Icon(if (vm.isoName != null) Icons.Rounded.Album else Icons.Rounded.SportsTennis, null, Modifier.size(40.dp), tint = MaterialTheme.colorScheme.onPrimaryContainer)
                Column {
                    Text(if (vm.ready) tr("Bereit zum Spielen", "Ready to play") else tr("Wähle dein Spiel", "Choose your game"), style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.SemiBold, color = MaterialTheme.colorScheme.onPrimaryContainer)
                    Text(vm.isoName ?: tr("Das Abbild deiner Disc UCES01420 (.iso oder .chd)", "The image of your disc UCES01420 (.iso or .chd)"), style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onPrimaryContainer, maxLines = 2, overflow = TextOverflow.Ellipsis)
                }
            }
            if (vm.ready) Button(onClick = start, modifier = Modifier.fillMaxWidth().height(64.dp), shape = RoundedCornerShape(24.dp)) {
                Icon(Icons.Rounded.PlayArrow, null, Modifier.size(28.dp)); Spacer(Modifier.width(8.dp)); Text(tr("Spiel starten", "Start game"), style = MaterialTheme.typography.titleMedium)
            }
            val choose: @Composable () -> Unit = { Icon(Icons.Rounded.FolderOpen, null, Modifier.size(ButtonDefaults.IconSize)); Spacer(Modifier.width(8.dp)); Text(if (vm.isoName == null) tr("Spielabbild auswählen", "Choose disc image") else tr("Anderes Abbild wählen", "Choose another image")) }
            if (vm.isoName == null) Button(onClick = { pick.launch(arrayOf("*/*")) }, modifier = Modifier.fillMaxWidth().height(56.dp)) { choose() }
            else OutlinedButton(onClick = { pick.launch(arrayOf("*/*")) }, modifier = Modifier.fillMaxWidth()) { choose() }
        }
    }
}

@Composable
private fun SaveCard(vm: LauncherVm) {
    val export = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("application/zip")) { if (it != null) vm.exportSaves(it) }
    val zip = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { if (it != null) vm.importZip(it) }
    val folder = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocumentTree()) { if (it != null) vm.importFolder(it) }
    Group(true, true) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(16.dp)) {
                Icon(Icons.Rounded.Save, null, tint = MaterialTheme.colorScheme.primary)
                Column {
                    Text(if (vm.saves.isEmpty()) tr("Noch kein Spielstand", "No save yet") else tr("Spielstand vorhanden", "Save found"), style = MaterialTheme.typography.bodyLarge)
                    Text(tr("Import von einer PSP, aus PPSSPP oder von Windows. Ein vorhandener Spielstand wird vorher gesichert.", "Import from a PSP, PPSSPP or Windows. An existing save is backed up first."),
                        style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
                }
            }
            if (vm.busy) LinearProgressIndicator(Modifier.fillMaxWidth())
            FilledTonalButton(onClick = { zip.launch(arrayOf("application/zip", "application/octet-stream", "*/*")) }, enabled = !vm.busy, modifier = Modifier.fillMaxWidth()) { Icon(Icons.Rounded.Download, null); Spacer(Modifier.width(8.dp)); Text(tr("Aus ZIP-Datei importieren", "Import from a zip file")) }
            FilledTonalButton(onClick = { folder.launch(null) }, enabled = !vm.busy, modifier = Modifier.fillMaxWidth()) { Icon(Icons.Rounded.FolderOpen, null); Spacer(Modifier.width(8.dp)); Text(tr("Aus Ordner importieren", "Import from a folder")) }
            OutlinedButton(onClick = { export.launch(vm.exportName) }, enabled = !vm.busy && vm.saves.isNotEmpty(), modifier = Modifier.fillMaxWidth()) { Icon(Icons.Rounded.Upload, null); Spacer(Modifier.width(8.dp)); Text(tr("Als ZIP-Datei exportieren", "Export as a zip file")) }
        }
    }
}

private fun LazyListScope.picture(vm: LauncherVm) {
    item { Header(tr("Grafik", "Graphics")) }
    item { Group(first = true) { Pick(vm, "Renderer", tr("Vulkan nutzt die Grafikeinheit des Handys", "Vulkan uses the phone's graphics unit"), "video", "renderer", 1, listOf("Software", "Vulkan")) } }
    item { Group { Pick(vm, tr("Interne Auflösung", "Internal resolution"), tr("Höher ist schärfer, braucht aber mehr Leistung", "Higher is sharper but needs more power"), "video", "resolution", 3,
        (1..8).map { "${it}x (${480 * it}×${272 * it})" }, 1) } }
    item { Group { Pick(vm, tr("Kantenglättung (MSAA)", "Anti-aliasing (MSAA)"), tr("Glattere Kanten an 3D-Figuren", "Smoother edges of 3D shapes"), "video", "msaa", 1, listOf(tr("Aus", "Off"), "2x", "4x", "8x")) } }
    item { Group { Toggle(vm, "FXAA", tr("Glättet Kanten im fertigen Bild, kostet wenig", "Smooths edges of the finished picture, cheap"), "video", "fxaa", 0) } }
    item { Group(last = true) { Pick(vm, tr("Anisotrope Filterung", "Anisotropic filtering"), tr("Schärfere schräg gesehene Flächen", "Sharper surfaces seen at an angle"), "video", "anisotropic", 2, listOf(tr("Aus", "Off"), "2x", "4x", "8x", "16x")) } }
    item { Header(tr("Neuer Look", "New look")) }
    item { Group(true, true) { Toggle(vm, tr("Neuer Look", "New look"), tr("Sonne mit echten Schatten, rundere Formen und Wasser mit Spiegelungen. Bisher nur auf dem Platz Laguna Beach. Braucht viel Leistung und Vulkan", "Sun with real shadows, rounder shapes and water with reflections. So far only on the Laguna Beach court. Needs a lot of power and Vulkan"), "video", "remaster", 0) } }
    item { Header(tr("Texturpaket", "Texture pack")) }
    item { TextureRows(vm) }
    item { Header(tr("Grafiktreiber", "Graphics driver")) }
    item { DriverRows(vm) }
    item { Header(tr("Zwischenbilder", "Generated pictures")) }
    item { DllRow(vm) }
    item { Group { Pick(vm, tr("Zwischenbilder (LSFG)", "Generated pictures (LSFG)"), tr("Macht Bewegungen flüssiger. Braucht Vulkan und ein starkes Handy", "Smoother motion. Needs Vulkan and a fast phone"), "framegen", "on", 0, listOf(tr("Aus", "Off"), "2x", "4x", "8x")) } }
    item { Group(last = true) { Pick(vm, tr("Ziel", "Target"), tr("Höchstens so viele Bilder wie der Bildschirm zeigt", "At most as many pictures as the screen shows"), "framegen", "limit", 0, listOf("60 fps", "120 fps", "240 fps", "Max.")) } }
    item { Header("HDR") }
    item { Group(true, !vm.hdr) { Toggle(vm, tr("HDR-Ausgabe", "HDR output"), if (vm.hdr) tr("Hellere Lichter. Braucht Vulkan", "Brighter lights. Needs Vulkan") else tr("Dieser Bildschirm kann kein HDR10", "This screen has no HDR10"), "color", "hdr", 0) } }
    if (vm.hdr) {
        item { Group { Pick(vm, tr("Helligkeit von Weiß", "Brightness of white"), "", "color", "white", 0, listOf("Standard (203 Nits)", "150 Nits", "250 Nits", "300 Nits", "400 Nits"), values = listOf(0, 150, 250, 300, 400)) } }
        item { Group { Amount(vm, tr("Kräftige Farben", "Vivid colours"), "color", "hdrcolours", 20, 0, 100) } }
        item { Group(last = true) { Amount(vm, tr("Stärke heller Stellen", "Strength of bright areas"), "color", "hdrhighlights", 60, 0, 100) } }
    }
    item { Header(tr("Anzeige", "Display")) }
    item { Group(first = true) { Pick(vm, tr("Bildformat", "Picture format"), tr("19,5:9 zeigt links und rechts mehr, 16:10 bis 4:3 oben und unten", "19.5:9 shows more at the sides, 16:10 to 4:3 at the top and bottom"), "video", "aspect", 0,
        listOf("16:9 (Original)", "16:10", "3:2", "4:3", "19.5:9")) } }
    item { Group { Pick(vm, tr("Skalierung", "Scaling"), tr("Wie das Bild auf den Bildschirm passt", "How the picture fits the screen"), "video", "scaling", 0, listOf(tr("Seitenrichtig", "Keep aspect"), tr("Ganze Vielfache", "Integer steps"), tr("Gestreckt", "Stretched"))) } }
    item { Group { Pick(vm, tr("Bildfilter", "Picture filter"), "", "video", "filter", 1, listOf(tr("Scharf", "Sharp"), tr("Weich", "Smooth"), tr("Schärfen beim Vergrößern", "Sharpen when enlarging"))) } }
    item { Group { Toggle(vm, tr("Scharfe Schrift", "Sharp text"), tr("Ab 2x Auflösung", "From 2x resolution"), "video", "sharptext", 1) } }
    item { Group { Toggle(vm, tr("2D-Grafiken glätten", "Smooth 2D pictures"), tr("Ab 2x Auflösung", "From 2x resolution"), "video", "upscale2d", 1) } }
    item { Group { Toggle(vm, "VSync", tr("Kein Zerreißen des Bildes", "No tearing of the picture"), "video", "vsync", 1) } }
    item { Group { Toggle(vm, tr("Weniger Bilder bei Überlastung", "Fewer pictures when overloaded"), tr("Das Spiel bleibt dann gleich schnell. Nur mit Vulkan", "Keeps the game at full speed. Vulkan only"), "video", "lowerwhenbehind", 1) } }
    item { Group(last = true) { Toggle(vm, tr("Bildrate anzeigen", "Show frame rate"), "", "video", "showfps", 0) } }
    item { Header(tr("Farbe", "Colour")) }
    item { Group(first = true) { Amount(vm, tr("Helligkeit", "Brightness"), "color", "brightness", 100, 50, 150) } }
    item { Group { Amount(vm, tr("Kontrast", "Contrast"), "color", "contrast", 100, 50, 150) } }
    item { Group { Amount(vm, tr("Sättigung", "Saturation"), "color", "saturation", 100, 0, 200) } }
    item { Group(last = true) { Amount(vm, tr("Leuchten heller Stellen", "Glow of bright areas"), "color", "glow", 0, 0, 100) } }
}

@Composable
private fun TextureRows(vm: LauncherVm) {
    val pick = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocumentTree()) { if (it != null) vm.chooseTextures(it) }
    val info = vm.texInfo
    Column(Modifier.widthIn(max = 840.dp).fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(2.dp)) {
        Group(first = true) { Toggle(vm, tr("Texturpaket benutzen", "Use texture pack"), tr("Feinere Texturen aus deinem eigenen Paket. Braucht Vulkan", "Finer textures from your own pack. Needs Vulkan"), "video", "texturepack", 1) }
        Group(last = info == null) {
            Row2(tr("Ordner auswählen", "Choose folder"), info ?: tr("Der Ordner mit deinen Texturpaketen, auf dem Handy oder der SD-Karte. Er wird nicht kopiert", "The folder with your texture packs, on the phone or SD card. It is not copied"),
                { if (!vm.busy) pick.launch(null) }) { Icon(Icons.Rounded.FolderOpen, null, tint = MaterialTheme.colorScheme.primary) }
        }
        if (info != null) Group(last = true) { Row2(tr("Diesen Ordner nicht mehr benutzen", "Stop using this folder"), "", { vm.forgetTextures() }) { Icon(Icons.Rounded.Delete, null, tint = MaterialTheme.colorScheme.error) } }
        if (vm.busy) LinearProgressIndicator(Modifier.fillMaxWidth())
    }
}

@Composable
private fun DriverRows(vm: LauncherVm) {
    val pick = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { if (it != null) vm.importDriver(it) }
    val own = vm.drivers.any { it.first == vm.str("video", "driver", "") }
    Column(Modifier.widthIn(max = 840.dp).fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(2.dp)) {
        Group(first = true) { PickText(vm, tr("Treiber", "Driver"), "video", "driver", "", listOf("" to tr("Vom Handy", "Phone's own")) + vm.drivers) }
        Group(last = !own) {
            Row2(tr("Turnip-Treiber importieren", "Import a Turnip driver"), tr("ZIP-Datei, nur für Handys mit Adreno-Grafik (Snapdragon). Mit HDR und Zwischenbildern zusammen kann es Probleme geben", "Zip file, only for phones with Adreno graphics (Snapdragon). HDR together with generated pictures can cause problems"),
                { if (!vm.busy) pick.launch(arrayOf("application/zip", "application/octet-stream", "*/*")) }) { Icon(Icons.Rounded.FolderOpen, null, tint = MaterialTheme.colorScheme.primary) }
        }
        if (own) Group { Pick(vm, tr("Zeichenart", "Drawing method"), tr("Bei Bildfehlern „Direkt“ versuchen. Nur für Turnip", "Try \"Direct\" if the picture has errors. Turnip only"), "video", "driverdraw", 0, listOf(tr("Automatisch", "Automatic"), tr("Direkt", "Direct"), tr("In Kacheln", "In tiles"))) }
        if (own) Group { Toggle(vm, tr("Hilfe gegen Flackern", "Help against flicker"), tr("Vor allem für Samsung-Handys mit Adreno 740", "Mainly for Samsung phones with Adreno 740"), "video", "driverflicker", 0) }
        if (own) Group(last = true) { Row2(tr("Diesen Treiber entfernen", "Remove this driver"), "", { vm.removeDriver() }) { Icon(Icons.Rounded.Delete, null, tint = MaterialTheme.colorScheme.error) } }
    }
}

@Composable
private fun LogRow(vm: LauncherVm) {
    val save = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("text/plain")) { if (it != null) vm.exportLog(it) }
    Group(true, true) {
        Row2(tr("Protokoll speichern", "Save the log"), tr("Das Protokoll des letzten Spiels, um Fehler zu finden", "The log of the last game, to find faults"), { save.launch("tennis-log.txt") }) {
            Icon(Icons.Rounded.Save, null, tint = MaterialTheme.colorScheme.primary)
        }
    }
}

@Composable
private fun DllRow(vm: LauncherVm) {
    val pick = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { if (it != null) vm.chooseDll(it) }
    Group(first = true) {
        Row2(tr("Lossless.dll auswählen", "Choose Lossless.dll"), if (vm.dll) tr("Vorhanden", "Found") else tr("Aus deiner Kopie von Lossless Scaling (Steam)", "From your copy of Lossless Scaling (Steam)"), { pick.launch(arrayOf("*/*")) }) {
            Icon(if (vm.dll) Icons.Rounded.Check else Icons.Rounded.FolderOpen, null, tint = MaterialTheme.colorScheme.primary)
        }
    }
}

private fun LazyListScope.controls(vm: LauncherVm) {
    item { Header("Touch") }
    item { Group(first = true) { Toggle(vm, tr("Tasten auf dem Bildschirm", "On-screen buttons"), tr("Verschwinden, solange ein Controller benutzt wird", "Disappear while a controller is used"), "touch", "show", 1) } }
    item { Group { Amount(vm, tr("Größe", "Size"), "touch", "size", 100, 60, 140) } }
    item { Group(last = true) { Amount(vm, tr("Deckkraft", "Opacity"), "touch", "opacity", 45, 10, 100) } }
    item { Header("Controller") }
    item { Group(true, true) { Pick(vm, tr("Erster Controller steuert", "First controller plays as"), tr("Der zweite Controller übernimmt den anderen Spieler", "The second controller takes the other player"), "input", "firstpad", 1,
        listOf(tr("Spieler 1", "Player 1"), tr("Spieler 2 (Touch ist Spieler 1)", "Player 2 (touch is player 1)")), 1) } }
    item {
        Group(true, true) {
            Column(Modifier.padding(16.dp)) {
                Text(tr("Belegung", "Buttons"), style = MaterialTheme.typography.bodyLarge)
                Text(tr("A = Kreuz · B = Kreis · X = Quadrat · Y = Dreieck · Schultertasten = L/R · Start · Select", "A = Cross · B = Circle · X = Square · Y = Triangle · shoulder buttons = L/R · Start · Select"), style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
        }
    }
}

private fun LazyListScope.general(vm: LauncherVm) {
    item { Header(tr("Ton", "Sound")) }
    item { Group(first = true) { Amount(vm, tr("Gesamtlautstärke", "Master volume"), "audio", "volume", 100, 0, 200) } }
    item { Group { Amount(vm, tr("Musik und Sprache", "Music and voices"), "audio", "music", 100, 0, 200) } }
    item { Group(last = true) { Amount(vm, tr("Effekte", "Sound effects"), "audio", "effects", 100, 0, 200) } }
    item { Header(tr("Spiel", "Game")) }
    item { Group(first = true) { PickText(vm, tr("Spielsprache", "Game language"), "general", "game_language", "auto",
        listOf("auto" to tr("Automatisch", "Automatic"), "en" to "English", "fr" to "Français", "es" to "Español", "de" to "Deutsch", "it" to "Italiano")) } }
    item { Group(last = true) { Toggle(vm, tr("Schnelles Laden", "Fast loading"), tr("Lässt Wartezeiten weg, solange das Spiel lautlos lädt", "Leaves out waiting times while the game loads silently"), "general", "fastloading", 1) } }
    item { Header(tr("Jun von der PS2", "Jun from the PS2")) }
    item { JunRow(vm) }
    item { Header(tr("Hilfe bei Problemen", "Help with problems")) }
    item { LogRow(vm) }
    item { Header(tr("Über die App", "About the app")) }
    item { LicenseRow() }
    item { Header(tr("Zurücksetzen", "Reset")) }
    item { Group(true, true) { Row(Modifier.padding(16.dp).fillMaxWidth()) { OutlinedButton(onClick = { vm.reset() }, modifier = Modifier.fillMaxWidth()) { Text(tr("Alle Einstellungen zurücksetzen", "Reset all settings")) } } } }
    item { Text(tr("Inoffizielles Fanprojekt. Spieldaten sind nicht enthalten.", "Unofficial fan project. No game data is included."), style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant, modifier = Modifier.padding(16.dp)) }
}

@Composable
private fun JunRow(vm: LauncherVm) {
    val pick = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocumentTree()) { if (it != null) vm.importJun(it) }
    Group(true, true) {
        Row2(if (vm.jun) tr("Jun ist dabei", "Jun is there") else tr("Ordner „ps2“ importieren", "Import the folder “ps2”"),
            tr("Das Windows-Setup macht ihn aus deiner eigenen PS2-Disc. Er liegt neben dem Windows-Spiel. Oder du erstellst mit dem Setup die App, dann ist Jun schon drin", "The Windows setup makes it from your own PS2 disc, next to the Windows game. Or make the app with the setup, then Jun is already in it"),
            { if (!vm.busy) pick.launch(null) }) { Icon(Icons.Rounded.FolderOpen, null, tint = MaterialTheme.colorScheme.primary) }
    }
    if (vm.busy) LinearProgressIndicator(Modifier.fillMaxWidth())
}

/** The license texts in assets/licenses (put there by bauen.ps1). */
@Composable
private fun LicenseRow() {
    var open by rememberSaveable { mutableStateOf(false) }
    Group(true, true) {
        Row2(tr("Lizenzen", "Licenses"), tr("MIT-Lizenz der App und die Lizenzen von FFmpeg, KTX-Software, AndroidX und LLVM", "MIT license of the app and the licenses of FFmpeg, KTX-Software, AndroidX and LLVM"), { open = true }) {
            Icon(Icons.Rounded.Description, null, tint = MaterialTheme.colorScheme.primary)
        }
    }
    if (!open) return
    val am = LocalContext.current.assets
    val lines = remember {
        am.list("licenses").orEmpty().sortedBy { if (it == "LICENSE.txt") 0 else if (it.startsWith("THIRD")) 1 else 2 }.flatMap { n ->
            val t = am.open("licenses/$n").bufferedReader().use { it.readText() }
            listOf("# $n") + (if (n.endsWith(".html")) Html.fromHtml(t, Html.FROM_HTML_MODE_COMPACT).toString() else t).lines()
        }
    }
    Dialog({ open = false }, DialogProperties(usePlatformDefaultWidth = false)) {
        Surface(Modifier.fillMaxSize()) {
            Column(Modifier.safeDrawingPadding()) {
                SelectionContainer(Modifier.weight(1f)) {
                    LazyColumn(contentPadding = PaddingValues(16.dp)) {
                        items(lines) { l -> if (l.startsWith("# ")) Text(l.drop(2), style = MaterialTheme.typography.titleMedium, modifier = Modifier.padding(top = 16.dp, bottom = 8.dp)) else Text(l, style = MaterialTheme.typography.bodySmall) }
                    }
                }
                Button(onClick = { open = false }, modifier = Modifier.fillMaxWidth().padding(16.dp)) { Text(tr("Schließen", "Close")) }
            }
        }
    }
}

// ---------------------------------------------------------------- building blocks

@Composable
private fun Header(t: String) = Text(t, style = MaterialTheme.typography.titleSmall, color = MaterialTheme.colorScheme.primary, modifier = Modifier.widthIn(max = 840.dp).fillMaxWidth().padding(start = 16.dp, top = 24.dp, bottom = 8.dp))

@Composable
private fun Group(first: Boolean = false, last: Boolean = false, content: @Composable () -> Unit) {
    val big = 24.dp; val small = 4.dp
    Surface(color = MaterialTheme.colorScheme.surfaceContainer, shape = RoundedCornerShape(if (first) big else small, if (first) big else small, if (last) big else small, if (last) big else small), modifier = Modifier.widthIn(max = 840.dp).fillMaxWidth(), content = content)
}

@Composable
private fun Row2(title: String, sub: String, onClick: () -> Unit, trailing: @Composable () -> Unit) =
    ListItem(headlineContent = { Text(title) }, supportingContent = if (sub.isNotEmpty()) ({ Text(sub) }) else null, trailingContent = trailing,
        colors = ListItemDefaults.colors(containerColor = Color.Transparent), modifier = Modifier.clickable(onClick = onClick))

@Composable
private fun Toggle(vm: LauncherVm, title: String, sub: String, sec: String, key: String, def: Int) {
    val v = vm.int(sec, key, def) != 0
    Row2(title, sub, { vm.put(sec, key, if (v) 0 else 1) }) { Switch(v, { vm.put(sec, key, if (it) 1 else 0) }) }
}

@Composable
private fun Choice(title: String, sub: String, cur: Int, opts: List<String>, onPick: (Int) -> Unit) {
    var open by remember { mutableStateOf(false) }
    Row2(title, sub, { open = true }) {
        Column {
            Text(opts.getOrElse(cur) { "?" }, style = MaterialTheme.typography.labelLarge, color = MaterialTheme.colorScheme.primary, modifier = Modifier.widthIn(max = 180.dp))
            DropdownMenu(open, { open = false }) {
                opts.forEachIndexed { i, o -> DropdownMenuItem(text = { Text(o) }, onClick = { open = false; onPick(i) }, trailingIcon = if (i == cur) ({ Icon(Icons.Rounded.Check, null) }) else null) }
            }
        }
    }
}

@Composable
private fun Pick(vm: LauncherVm, title: String, sub: String, sec: String, key: String, def: Int, opts: List<String>, first: Int = 0, values: List<Int>? = null) {
    val v = vm.int(sec, key, def)
    Choice(title, sub, values?.indexOf(v) ?: (v - first), opts) { vm.put(sec, key, values?.get(it) ?: (it + first)) }
}

@Composable
private fun PickText(vm: LauncherVm, title: String, sec: String, key: String, def: String, opts: List<Pair<String, String>>) =
    Choice(title, "", opts.indexOfFirst { it.first == vm.str(sec, key, def) }, opts.map { it.second }) { vm.put(sec, key, opts[it].first) }

@Composable
private fun Amount(vm: LauncherVm, title: String, sec: String, key: String, def: Int, lo: Int, hi: Int) {
    val saved = vm.int(sec, key, def)
    var v by remember(saved) { mutableFloatStateOf(saved.toFloat()) }
    Column(Modifier.padding(16.dp, 12.dp)) {
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
            Text(title, style = MaterialTheme.typography.bodyLarge)
            Text("${v.roundToInt()} %", style = MaterialTheme.typography.labelLarge, color = MaterialTheme.colorScheme.primary)
        }
        Slider(v, { v = (it / 5).roundToInt() * 5f }, valueRange = lo.toFloat()..hi.toFloat(), onValueChangeFinished = { vm.put(sec, key, v.roundToInt()) })
    }
}
