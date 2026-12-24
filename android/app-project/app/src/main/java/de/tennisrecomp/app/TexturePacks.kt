package de.tennisrecomp.app

import android.content.Context
import android.net.Uri
import android.os.ParcelFileDescriptor
import android.provider.DocumentsContract
import android.provider.DocumentsContract.Document

/** Texture packs as PPSSPP uses them, in a folder the user chose (texpack.inc reads them): the folder itself is a pack, or the folders in it are. */
class TexturePacks(context: Context, private val tree: Uri) {
    class Pack(val name: String, val id: String, val names: List<String>) { var files: Map<String, String>? = null }

    private val cr = context.contentResolver
    // files of the phone's storage and of SD cards: the id is the path, so there is no need to remember thousands of them
    private val byPath = tree.authority == "com.android.externalstorage.documents"

    private class Entry(val name: String, val id: String, val dir: Boolean)
    private fun list(id: String): List<Entry> {
        val r = mutableListOf<Entry>()
        cr.query(DocumentsContract.buildChildDocumentsUriUsingTree(tree, id), arrayOf(Document.COLUMN_DISPLAY_NAME, Document.COLUMN_DOCUMENT_ID, Document.COLUMN_MIME_TYPE), null, null, null)?.use { c ->
            while (c.moveToNext()) r += Entry(c.getString(0) ?: continue, c.getString(1), c.getString(2) == Document.MIME_TYPE_DIR)
        }
        return r
    }
    private fun child(id: String, name: String) = if (id.endsWith(":") || id.endsWith("/")) id + name else "$id/$name"
    private fun open(id: String): ParcelFileDescriptor? = try { cr.openFileDescriptor(DocumentsContract.buildDocumentUriUsingTree(tree, id), "r") } catch (_: Exception) { null }

    private fun pack(name: String, id: String, l: List<Entry> = list(id)): Pack? {
        val n = l.map { it.name }.filter { PICTURE.matches(it) }
        return if (n.isEmpty()) null else Pack(name, id, n).apply { if (!byPath) files = l.associate { it.name to it.id } }
    }
    private fun look(name: String, id: String): List<Pack> {
        val l = list(id)
        // as on Windows: the first folder by name wins if two packs have the same texture
        return listOfNotNull(pack(name, id, l)) + l.filter { it.dir && !it.name.startsWith(".") && (it.name == "UCES01420" || !GAME.matches(it.name)) }.sortedBy { it.name.lowercase() }.mapNotNull { pack(it.name, it.id) }
    }
    val packs: List<Pack> by lazy {
        val id = DocumentsContract.getTreeDocumentId(tree)
        val name = id.substringAfterLast('/').substringAfterLast(':').ifEmpty { "/" }
        look(name, id).ifEmpty { list(id).firstOrNull { it.dir && it.name.equals("textures", true) }?.let { look(it.name, it.id) } ?: emptyList() }.take(32)
    }
    /** textures in all packs */
    val count get() = packs.sumOf { it.names.size }

    fun file(pack: Int, name: String): Int {
        val p = packs.getOrNull(pack) ?: return -1
        val id = p.files?.let { it[name] ?: return -1 } ?: child(p.id, name)
        return open(id)?.detachFd() ?: -1
    }

    companion object {
        private val PICTURE = Regex("[0-9a-f]{24}\\.ktx2")     // checksums as in PPSSPP, see texpack.inc
        private val GAME = Regex("[A-Z]{4}[0-9]{5}")  // PPSSPP names the folders after the game; UCES01420 is this one
        /** the chosen folder, if the app may still read it */
        fun allowed(c: Context, uri: String?): Uri? = uri?.let { Uri.parse(it) }?.takeIf { u -> c.contentResolver.persistedUriPermissions.any { it.uri == u && it.isReadPermission } }
    }
}