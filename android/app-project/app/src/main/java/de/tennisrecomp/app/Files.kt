package de.tennisrecomp.app

import android.content.Context
import java.io.File

/** tennis.ini: the same file and keys as in the Windows version. */
class Ini(private val file: File) {
    private val sec = LinkedHashMap<String, LinkedHashMap<String, String>>()
    init { load() }
    fun load() {
        sec.clear()
        var s = ""
        if (file.exists()) file.readLines().forEach {
            val l = it.trim()
            if (l.startsWith("[")) s = l.trim('[', ']')
            else if ('=' in l) sec.getOrPut(s) { LinkedHashMap() }[l.substringBefore('=').trim()] = l.substringAfter('=').trim()
        }
    }
    fun str(s: String, k: String, d: String) = sec[s]?.get(k) ?: d
    fun int(s: String, k: String, d: Int) = sec[s]?.get(k)?.toIntOrNull() ?: d
    fun put(s: String, k: String, v: Any) { sec.getOrPut(s) { LinkedHashMap() }[k] = v.toString(); save() }
    private fun save() {
        val t = StringBuilder()
        sec.forEach { (n, m) -> t.append("[").append(n).append("]\n"); m.forEach { (k, v) -> t.append(k).append("=").append(v).append("\n") } }
        file.parentFile?.mkdirs()
        val tmp = File(file.path + ".tmp")
        tmp.writeText(t.toString())
        tmp.renameTo(file)
    }
}

object Files {
    /** settings, saves, log and the prepared game data */
    fun root(c: Context): File = (c.getExternalFilesDir(null) ?: c.filesDir).also { File(it, "data").mkdirs() }
    /** the translated game: built on this phone, otherwise one that came with the app */
    fun game(c: Context): String {
        val own = File(c.filesDir, "game/libgame.so")
        return if (own.exists()) own.path else "libgame.so"
    }
    fun image(c: Context) = File(root(c), "data/image.bin")
}
