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
    /** the user's own copy, for generated pictures */
    fun dll(c: Context) = File(root(c), "Lossless.dll")
    /** Vulkan drivers of the user, a folder each; not on shared storage, code may not run from there */
    fun drivers(c: Context) = File(c.filesDir, "drivers").also { it.mkdirs() }
    /** there while a driver has not yet shown a picture: still there afterwards means it crashed */
    fun driverTrial(c: Context) = File(c.filesDir, "driver_trial")
    /** the library of an imported driver, null: the phone's own driver */
    fun driver(c: Context, id: String): File? {
        if (id.isEmpty() || '/' in id || id.startsWith(".")) return null
        val d = File(drivers(c), id)
        return try { File(d, File(d, "library.txt").readText().trim()).takeIf { it.isFile } } catch (_: Exception) { null }
    }
    /** Brightest light of the screen in nits, 0: no HDR10. */
    fun hdrNits(c: Context): Float {
        val d = (c.getSystemService(Context.DISPLAY_SERVICE) as android.hardware.display.DisplayManager).getDisplay(android.view.Display.DEFAULT_DISPLAY) ?: return 0f
        @Suppress("DEPRECATION") val h = d.hdrCapabilities ?: return 0f
        @Suppress("DEPRECATION") if (android.view.Display.HdrCapabilities.HDR_TYPE_HDR10 !in h.supportedHdrTypes) return 0f
        return if (h.desiredMaxLuminance > 100f) h.desiredMaxLuminance else 600f
    }
    fun image(c: Context) = File(root(c), "data/image.bin")
    /** Jun from the user's PS2 disc, if the setup put her into the app: unpacked once after every installation. The
     *  chosen costume (costume.txt) stays, and so does she when a later app comes without her. */
    fun unpackPs2(c: Context) {
        val dir = File(root(c), "ps2")
        val mark = File(dir, "unpacked.txt")
        try {
            val stamp = c.packageManager.getPackageInfo(c.packageName, 0).lastUpdateTime.toString()
            if (mark.exists() && mark.readText() == stamp) return
            val names = listOf("", "voice/").flatMap { s -> (c.assets.list("ps2/$s".trimEnd('/')) ?: emptyArray()).filter { '.' in it }.map { s + it } }
            if (names.isEmpty()) return
            for (n in names) {
                val f = File(dir, n)
                f.parentFile?.mkdirs()
                c.assets.open("ps2/$n").use { i -> f.outputStream().use { i.copyTo(it) } }
            }
            mark.writeText(stamp)
        } catch (e: Exception) { android.util.Log.e("tennis", "ps2: $e") }
    }
}
