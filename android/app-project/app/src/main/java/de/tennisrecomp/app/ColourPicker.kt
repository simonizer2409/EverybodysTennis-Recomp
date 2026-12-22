package de.tennisrecomp.app

import android.content.Context
import android.graphics.Canvas
import android.graphics.LinearGradient
import android.graphics.Paint
import android.graphics.Shader
import android.graphics.Typeface
import android.view.View
import kotlin.math.min

/** The colours of Jun's costumes in the locker, drawn like in the Windows version (runtime/banner.inc). */
class ColourPicker(ctx: Context) : View(ctx) {
    private var type = 0; private var sel = 0; private var lang = 0
    private val fill = Paint(Paint.ANTI_ALIAS_FLAG)
    private val text = Paint(Paint.ANTI_ALIAS_FLAG).apply { textAlign = Paint.Align.CENTER; typeface = Typeface.DEFAULT_BOLD; strokeJoin = Paint.Join.ROUND }

    fun show(type: Int, sel: Int, lang: Int) { this.type = type.coerceIn(0, 1); this.sel = sel.coerceIn(0, 4); this.lang = lang.coerceIn(0, 4); invalidate() }

    private fun pill(c: Canvas, x: Float, y: Float, w: Float, h: Float, top: Long, bottom: Long) {
        fill.shader = LinearGradient(0f, y, 0f, y + h, top.toInt(), bottom.toInt(), Shader.TileMode.CLAMP)
        c.drawRoundRect(x, y, x + w, y + h, h / 2, h / 2, fill)
    }
    private fun disc(c: Canvas, x: Float, y: Float, r: Float, top: Int, bottom: Int) {
        fill.shader = LinearGradient(0f, y - r, 0f, y + r, top, bottom, Shader.TileMode.CLAMP)
        c.drawCircle(x, y, r, fill)
    }
    private fun shade(c: Long, k: Float): Int {
        fun ch(s: Int) = min(255f, ((c shr s) and 255) * k).toInt()
        return (255 shl 24) or (ch(16) shl 16) or (ch(8) shl 8) or ch(0)
    }
    private fun label(c: Canvas, t: String, x: Float, y: Float, wide: Float, size: Float, edge: Float) {
        text.textSize = size
        val w = text.measureText(t)
        if (w > wide) text.textSize = size * wide / w
        val by = y - (text.ascent() + text.descent()) / 2
        text.style = Paint.Style.STROKE; text.strokeWidth = edge; text.color = DARK.toInt()
        c.drawText(t, x, by, text)
        text.style = Paint.Style.FILL; text.color = -1
        c.drawText(t, x, by, text)
    }

    override fun onDraw(c: Canvas) {
        val w = width.toFloat(); val h = height.toFloat(); val u = h / 92f
        pill(c, 1.5f * u, 2 * u, w - 3 * u, h - 3 * u, 0x60000000, 0x60000000)
        pill(c, 0f, 0f, w - 3 * u, h - 3 * u, DARK, DARK)
        pill(c, 1.2f * u, 1.2f * u, w - 5.4f * u, h - 5.4f * u, 0xFFFFFFFF, 0xFFE4E8EE)
        pill(c, 3.4f * u, 3.4f * u, w - 9.8f * u, h - 9.8f * u, 0xFF3F8CF0, 0xFF1450B8)
        pill(c, 10 * u, 4.4f * u, w - 23 * u, 18 * u, 0x70FFFFFF, 0x08FFFFFF)
        label(c, TITLE[lang], (w - 3 * u) / 2, 15 * u, w * 0.8f, 14 * u, 2.2f * u)
        val step = (w - 63 * u) / 4; val cy = 46 * u
        for (i in 0..4) {
            val cx = 30 * u + i * step; val r = if (i == sel) 18.9f * u else 16 * u
            val main = COLOURS[type][i * 2]; val second = COLOURS[type][i * 2 + 1]
            disc(c, cx + 1.2f * u, cy + 1.6f * u, r + 2.6f * u, 0x50000000, 0x50000000)
            if (i == sel) disc(c, cx, cy, r + 4.6f * u, 0xFFFFF27A.toInt(), 0xFFF0A000.toInt())
            disc(c, cx, cy, r + 2.2f * u, -1, 0xFFD8DEE6.toInt())
            disc(c, cx, cy, r, shade(second, 1.15f), shade(second, 0.8f))
            disc(c, cx, cy, r * 0.62f, shade(main, 1.1f), shade(main, 0.85f))
            disc(c, cx - r * 0.25f, cy - r * 0.38f, r * 0.32f, 0x90FFFFFF.toInt(), 0x00FFFFFF)
        }
        label(c, NAMES[type][sel].split('|')[lang], w * 0.275f, 74 * u, w * 0.42f, 11.5f * u, 2 * u)
        label(c, "\u2715 OK   \u25CB " + BACK[lang], w * 0.735f, 74 * u, w * 0.42f, 9.5f * u, 1.8f * u)
    }

    private companion object {
        const val DARK = 0xFF0A2A7A
        // per costume: main and second colour of each version
        val COLOURS = arrayOf(
            longArrayOf(0xFFF4F4F4, 0xFF2448C8, 0xFF7ED87E, 0xFF2E9E3A, 0xFFF08A96, 0xFFD01828, 0xFFF8C020, 0xFFF07010, 0xFF262626, 0xFFF0C818),
            longArrayOf(0xFF9A8A18, 0xFFD02030, 0xFFE07C84, 0xFF3A5AA8, 0xFF26326E, 0xFFE070A8, 0xFF1E6A3E, 0xFFC8A830, 0xFF222222, 0xFFE8D040))
        // English, French, Spanish, German, Italian
        val TITLE = arrayOf("Choose a colour", "Choisir une couleur", "Elige un color", "Farbe wählen", "Scegli un colore")
        val BACK = arrayOf("Back", "Retour", "Volver", "Zurück", "Indietro")
        val NAMES = arrayOf(
            arrayOf("White|Blanc|Blanco|Weiß|Bianco", "Green|Vert|Verde|Grün|Verde", "Red|Rouge|Rojo|Rot|Rosso", "Yellow|Jaune|Amarillo|Gelb|Giallo", "Black|Noir|Negro|Schwarz|Nero"),
            arrayOf("Mustard|Moutarde|Mostaza|Senfgelb|Senape", "Pink|Rose|Rosa|Rosa|Rosa", "Navy|Bleu marine|Azul marino|Marineblau|Blu navy",
                "Dark green|Vert foncé|Verde oscuro|Dunkelgrün|Verde scuro", "Black|Noir|Negro|Schwarz|Nero"))
    }
}
