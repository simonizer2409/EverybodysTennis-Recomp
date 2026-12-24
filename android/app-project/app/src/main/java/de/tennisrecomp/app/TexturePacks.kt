package de.tennisrecomp.app

import android.content.Context
import android.net.Uri
import android.os.ParcelFileDescriptor
import android.provider.DocumentsContract
import android.provider.DocumentsContract.Document

/** Texture packs in a folder the user chose (texpack.inc reads them): the folder itself is a pack, or the folders in it are. */
class TexturePacks(context: Context, private val tree: Uri) {
    class Pack(val name: String, val id: String, val size: Long) { var files: Map<String, String>? = null }

    private val cr = context.contentResolver
    // files of the phone's storage and of SD cards: the id is the path, so no folder with thousands of files is listed
    private val byPath = tree.authority == "com.android.externalstorage.documents"

    private class Entry(val name: String, val id: String, val dir: Boolean, val size: Long)
    private fun list(id: String): List<Entry> {
        val r = mutableListOf<Entry>()
        cr.query(DocumentsContract.buildChildDocumentsUriUsingTree(tree, id), arrayOf(Document.COLUMN_DISPLAY_NAME, Document.COLUMN_DOCUMENT_ID, Document.COLUMN_MIME_TYPE, Document.COLUMN_SIZE), null, null, null)?.use { c ->
            while (c.moveToNext()) r += Entry(c.getString(0) ?: continue, c.getString(1), c.getString(2) == Document.MIME_TYPE_DIR, if (c.isNull(3)) 0 else c.getLong(3))
        }
        return r
    }
    private fun child(id: String, name: String) = if (id.endsWith(":") || id.endsWith("/")) id + name else "$id/$name"
    private fun open(id: String): ParcelFileDescriptor? = try { cr.openFileDescriptor(DocumentsContract.buildDocumentUriUsingTree(tree, id), "r") } catch (_: Exception) { null }

    private fun pack(name: String, id: String, known: List<Entry>? = null): Pack? {
        if (byPath) return open(child(id, INDEX))?.use { Pack(name, id, it.statSize) }
        val l = known ?: list(id)
        val x = l.firstOrNull { it.name == INDEX } ?: return null
        return Pack(name, id, x.size).apply { files = l.associate { it.name to it.id } }
    }
    private fun look(name: String, id: String): List<Pack> {
        val l = list(id)
        // as on Windows: the first folder by name wins if two packs have the same texture
        return listOfNotNull(pack(name, id, l)) + l.filter { it.dir && !it.name.startsWith(".") }.sortedBy { it.name.lowercase() }.mapNotNull { pack(it.name, it.id) }
    }
    val packs: List<Pack> by lazy {
        val id = DocumentsContract.getTreeDocumentId(tree)
        val name = id.substringAfterLast('/').substringAfterLast(':').ifEmpty { "/" }
        look(name, id).ifEmpty { list(id).firstOrNull { it.dir && it.name.equals("textures", true) }?.let { look(it.name, it.id) } ?: emptyList() }.take(32)
    }
    /** textures in all packs: 76 bytes each in index.hd2 */
    val count get() = packs.sumOf { it.size / 76 }.toInt()

    fun file(pack: Int, name: String): Int {
        val p = packs.getOrNull(pack) ?: return -1
        val id = p.files?.let { it[name] ?: return -1 } ?: child(p.id, name)
        return open(id)?.detachFd() ?: -1
    }

    companion object {
        const val INDEX = "index.hd2"
        /** the chosen folder, if the app may still read it */
        fun allowed(c: Context, uri: String?): Uri? = uri?.let { Uri.parse(it) }?.takeIf { u -> c.contentResolver.persistedUriPermissions.any { it.uri == u && it.isReadPermission } }
    }
}