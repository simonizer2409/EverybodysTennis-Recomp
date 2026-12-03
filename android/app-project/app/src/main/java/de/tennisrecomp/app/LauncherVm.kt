package de.tennisrecomp.app

import android.app.Application
import android.content.Intent
import android.net.Uri
import android.provider.DocumentsContract
import android.provider.OpenableColumns
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.flow.receiveAsFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File
import java.io.FileInputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.nio.channels.FileChannel
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.zip.ZipEntry
import java.util.zip.ZipInputStream
import java.util.zip.ZipOutputStream

/** Text in the phone's language: German or English. */
fun tr(de: String, en: String) = if (Locale.getDefault().language == "de") de else en

class LauncherVm(app: Application) : AndroidViewModel(app) {
    private val prefs = app.getSharedPreferences("launcher", 0)
    private val root = Files.root(app)
    val ini = Ini(File(root, "tennis.ini"))
    var rev by mutableIntStateOf(0); private set       // settings changed
    var isoName by mutableStateOf<String?>(null); private set
    var saves by mutableStateOf<List<String>>(emptyList()); private set
    var busy by mutableStateOf(false); private set
    private val msg = Channel<String>(Channel.BUFFERED)
    val messages = msg.receiveAsFlow()

    private val saveDir get() = File(root, "memstick/PSP/SAVEDATA")

    init { prepare(); refresh() }

    /** Data that came with a private build of the app. */
    private fun prepare() {
        val img = Files.image(getApplication())
        if (img.exists()) return
        try { getApplication<Application>().assets.open("image.bin").use { i -> img.outputStream().use { i.copyTo(it) } } } catch (_: Exception) { }
    }

    fun refresh() {
        isoName = isoUri()?.let { nameOf(it) } ?: File(root, "data/disc.iso").takeIf { it.canRead() }?.name
        saves = saveDir.listFiles { f -> f.isDirectory && f.name.startsWith("UCES01420") }?.map { it.name }?.sorted() ?: emptyList()
    }
    val ready get() = isoName != null && Files.image(getApplication()).exists()

    // ---------------------------------------------------------------- settings
    fun int(s: String, k: String, d: Int): Int { rev; return ini.int(s, k, d) }
    fun str(s: String, k: String, d: String): String { rev; return ini.str(s, k, d) }
    fun put(s: String, k: String, v: Any) { ini.put(s, k, v); rev++ }
    fun reset() {
        File(root, "tennis.ini").delete()
        ini.load()
        rev++
        say(tr("Einstellungen zurückgesetzt", "Settings reset"))
    }
    private fun say(t: String) { msg.trySend(t) }

    // ---------------------------------------------------------------- disc image
    fun isoUri(): Uri? = prefs.getString("iso", null)?.let { Uri.parse(it) }?.takeIf { u ->
        getApplication<Application>().contentResolver.persistedUriPermissions.any { it.uri == u && it.isReadPermission }
    }
    private fun nameOf(u: Uri): String = try {
        getApplication<Application>().contentResolver.query(u, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { if (it.moveToFirst()) it.getString(0) else null }
    } catch (_: Exception) { null } ?: u.lastPathSegment ?: "ISO"

    fun chooseIso(u: Uri) = viewModelScope.launch {
        val cr = getApplication<Application>().contentResolver
        val err = withContext(Dispatchers.IO) {
            try {
                cr.openFileDescriptor(u, "r")!!.use { fd -> FileInputStream(fd.fileDescriptor).channel.use { checkIso(it) } }
            } catch (e: Exception) { tr("Die Datei lässt sich nicht lesen.", "The file cannot be read.") }
        }
        if (err != null) { say(err); return@launch }
        cr.takePersistableUriPermission(u, Intent.FLAG_GRANT_READ_URI_PERMISSION)
        prefs.edit().putString("iso", u.toString()).apply()
        refresh()
        say(tr("Spiel gefunden", "Game found"))
    }

    /** null: the European disc UCES01420; otherwise what is wrong. */
    private fun checkIso(c: FileChannel): String? {
        val bad = tr("Das ist kein Abbild der europäischen Disc UCES01420 (.iso).", "This is not an image of the European disc UCES01420 (.iso).")
        fun read(pos: Long, n: Int): ByteBuffer {
            val b = ByteBuffer.allocate(n).order(ByteOrder.LITTLE_ENDIAN)
            while (b.hasRemaining()) if (c.read(b, pos + b.position()) < 0) break
            b.flip()
            return b
        }
        if (c.size() < 40000) return bad
        val pvd = read(16 * 2048L, 2048)
        if (pvd.remaining() < 2048 || String(pvd.array(), 1, 5) != "CD001") return bad
        val dir = read(pvd.getInt(158).toLong() * 2048, pvd.getInt(166).coerceIn(2048, 1 shl 20))
        var p = 0
        while (p < dir.limit() - 34) {
            val len = dir.get(p).toInt() and 255
            if (len == 0) { p = (p / 2048 + 1) * 2048; continue }
            val nl = dir.get(p + 32).toInt() and 255
            val name = String(dir.array(), p + 33, nl.coerceAtMost(dir.limit() - p - 33))
            if (name.startsWith("UMD_DATA.BIN")) {
                val t = read(dir.getInt(p + 2).toLong() * 2048, 64)
                return if (String(t.array(), 0, t.limit()).startsWith("UCES-01420")) null else bad
            }
            p += len
        }
        return bad
    }

    // ---------------------------------------------------------------- saves
    private fun stamp() = SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(Date())
    val exportName get() = "EverybodysTennis-${SimpleDateFormat("yyyy-MM-dd", Locale.US).format(Date())}.zip"

    private fun job(what: suspend () -> String) = viewModelScope.launch {
        busy = true
        val t = try { withContext(Dispatchers.IO) { what() } } catch (e: Exception) { tr("Das hat nicht geklappt: ", "That did not work: ") + (e.message ?: "?") }
        busy = false
        refresh()
        say(t)
    }

    /** All save folders into a zip, in the layout of a memory stick (PSP/SAVEDATA/...). */
    fun exportSaves(u: Uri) = job {
        val dirs = saveDir.listFiles { f -> f.isDirectory && f.name.startsWith("UCES01420") } ?: emptyArray()
        if (dirs.isEmpty()) return@job tr("Noch keine Speicherdaten vorhanden", "There are no saves yet")
        getApplication<Application>().contentResolver.openOutputStream(u, "wt")!!.use { os ->
            ZipOutputStream(os).use { z ->
                for (d in dirs) for (f in d.walkTopDown().filter { it.isFile }) {
                    z.putNextEntry(ZipEntry("PSP/SAVEDATA/" + f.relativeTo(saveDir).invariantSeparatorsPath))
                    f.inputStream().use { it.copyTo(z) }
                    z.closeEntry()
                }
            }
        }
        tr("Speicherdaten exportiert", "Saves exported")
    }

    private class Found(val path: String, val data: ByteArray)

    /** Files below a folder UCES01420..., wherever it is in the zip or folder. */
    private fun part(path: String): String? {
        val i = path.split('/').indexOfFirst { it.startsWith("UCES01420") }
        if (i < 0) return null
        val p = path.split('/').drop(i)
        return if (p.size == 2 && p.none { it.isEmpty() || it == ".." }) p.joinToString("/") else null
    }

    private fun install(found: List<Found>): String {
        if (found.isEmpty()) return tr("Darin ist kein Spielstand von Everybody's Tennis (UCES01420).", "There is no Everybody's Tennis save (UCES01420) in it.")
        saveDir.mkdirs()
        val backup = File(root, "memstick/backup-${stamp()}")
        for (n in found.map { it.path.substringBefore('/') }.distinct()) {
            val d = File(saveDir, n)
            if (d.exists()) { backup.mkdirs(); if (!d.renameTo(File(backup, n))) { d.copyRecursively(File(backup, n)); d.deleteRecursively() } }
        }
        for (f in found) File(saveDir, f.path).apply { parentFile!!.mkdirs(); writeBytes(f.data) }
        return tr("Spielstand importiert. Der alte ist gesichert.", "Save imported. The old one was kept as a backup.")
            .let { if (backup.exists()) it else tr("Spielstand importiert", "Save imported") }
    }

    fun importZip(u: Uri) = job {
        val found = mutableListOf<Found>()
        getApplication<Application>().contentResolver.openInputStream(u)!!.use { s ->
            ZipInputStream(s).use { z ->
                var e = z.nextEntry
                while (e != null) {
                    val p = part(e.name.replace('\\', '/'))
                    if (!e.isDirectory && p != null && found.size < 200) found += Found(p, z.readBytes().also { require(it.size < 32 shl 20) })
                    e = z.nextEntry
                }
            }
        }
        install(found)
    }

    /** A folder of a PSP, of PPSSPP or of this app (the save folder itself or one above it). */
    fun importFolder(tree: Uri) = job {
        val cr = getApplication<Application>().contentResolver
        val found = mutableListOf<Found>()
        fun walk(id: String, path: String, depth: Int) {
            val u = DocumentsContract.buildChildDocumentsUriUsingTree(tree, id)
            cr.query(u, arrayOf(DocumentsContract.Document.COLUMN_DOCUMENT_ID, DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                DocumentsContract.Document.COLUMN_MIME_TYPE, DocumentsContract.Document.COLUMN_SIZE), null, null, null)?.use { c ->
                while (c.moveToNext()) {
                    val cid = c.getString(0); val n = c.getString(1) ?: continue
                    val p = if (path.isEmpty()) n else "$path/$n"
                    if (c.getString(2) == DocumentsContract.Document.MIME_TYPE_DIR) { if (depth < 4) walk(cid, p, depth + 1) }
                    else { val q = part(p); if (q != null && c.getLong(3) < (32 shl 20)) cr.openInputStream(DocumentsContract.buildDocumentUriUsingTree(tree, cid))?.use { found += Found(q, it.readBytes()) } }
                }
            }
        }
        val id = DocumentsContract.getTreeDocumentId(tree)
        val name = id.substringAfterLast('/').substringAfterLast(':')
        walk(id, if (name.startsWith("UCES01420")) name else "", 0)
        install(found)
    }
}
