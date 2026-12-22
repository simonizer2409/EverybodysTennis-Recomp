package de.tennisrecomp.app

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path
import android.view.MotionEvent
import android.view.View
import kotlin.math.atan2
import kotlin.math.hypot
import kotlin.math.min
import kotlin.math.roundToInt

/** On-screen controls: stick and d-pad on the left, buttons on the right. Fades away while a controller is used. */
class TouchPad(ctx: Context, ini: Ini, private val out: (Int, Int, Int) -> Unit) : View(ctx) {
    private val on = ini.int("touch", "show", 1) != 0
    private val size = ini.int("touch", "size", 100) / 100f
    private val alphaBase = ini.int("touch", "opacity", 45) * 255 / 100
    private var hidden = false

    private class Key(val bit: Int, val label: String) { var x = 0f; var y = 0f; var rx = 0f; var ry = 0f }
    private val keys = listOf(
        Key(Btn.TRIANGLE, "T"), Key(Btn.CIRCLE, "C"), Key(Btn.CROSS, "X"), Key(Btn.SQUARE, "S"),
        Key(Btn.L, "L"), Key(Btn.R, "R"), Key(Btn.SELECT, "SELECT"), Key(Btn.START, "START"))
    /** only in the character select, with Jun: 1 leads to the PS2 characters, 2 back to the PSP ones */
    private val rosterKey = Key(Btn.R2, "PS2")
    var roster = 0; set(v) { if (field != v) { field = v; invalidate() } }
    private val shownKeys get() = if (roster != 0) keys + rosterKey else keys
    private var sx = 0f; private var sy = 0f; private var sr = 0f   // stick
    private var dx = 0f; private var dy = 0f; private var dr = 0f   // d-pad
    private val held = HashMap<Int, Int>()      // pointer -> key bits
    private var stickId = -1; private var stX = 0f; private var stY = 0f
    private var padId = -1; private var padBits = 0

    private val fill = Paint(Paint.ANTI_ALIAS_FLAG)
    private val line = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE }
    private val text = Paint(Paint.ANTI_ALIAS_FLAG).apply { textAlign = Paint.Align.CENTER; isFakeBoldText = true }

    fun padUsed() { if (!hidden) { hidden = true; post { invalidate() } } }

    override fun onSizeChanged(w: Int, h: Int, ow: Int, oh: Int) {
        val u = min(w, h) / 100f * size
        val m = 5 * u
        val bx = w - m - 22 * u; val by = h - m - 22 * u; val d = 14 * u
        fun set(i: Int, x: Float, y: Float, rx: Float, ry: Float) { keys[i].x = x; keys[i].y = y; keys[i].rx = rx; keys[i].ry = ry }
        set(0, bx, by - d, 8.5f * u, 8.5f * u); set(1, bx + d, by, 8.5f * u, 8.5f * u)
        set(2, bx, by + d, 8.5f * u, 8.5f * u); set(3, bx - d, by, 8.5f * u, 8.5f * u)
        set(4, m + 14 * u, 10 * u, 13 * u, 6 * u); set(5, w - m - 14 * u, 10 * u, 13 * u, 6 * u)
        set(6, w / 2f - 12 * u, h - 6 * u, 9 * u, 4 * u); set(7, w / 2f + 12 * u, h - 6 * u, 9 * u, 4 * u)
        // over the free place right of the picture's title and the player sign
        rosterKey.x = w / 2f + min(w, h) * 0.24f; rosterKey.y = 7 * u; rosterKey.rx = 11 * u; rosterKey.ry = 5 * u
        sr = 15 * u; sx = m + sr + 3 * u; sy = h - m - sr - 1 * u
        dr = 13 * u; dx = m + sr + 3 * u; dy = sy - sr - dr - 5 * u
        line.strokeWidth = 0.5f * u
        text.textSize = 5f * u
        // dark edge, so that the controls stay visible on bright pictures
        line.setShadowLayer(0.9f * u, 0f, 0f, Color.BLACK); text.setShadowLayer(0.9f * u, 0f, 0f, Color.BLACK)
    }

    private fun send() {
        var b = padBits
        for (v in held.values) b = b or v
        out(b, (128 + stX * 127).roundToInt().coerceIn(0, 255), (128 + stY * 127).roundToInt().coerceIn(0, 255))
    }

    private fun keysAt(x: Float, y: Float): Int {
        var b = 0
        for (k in shownKeys) { val a = (x - k.x) / (k.rx * 1.25f); val c = (y - k.y) / (k.ry * 1.25f); if (a * a + c * c <= 1f) b = b or k.bit }
        return b
    }

    private fun stick(x: Float, y: Float) {
        var a = (x - sx) / sr; var c = (y - sy) / sr
        val l = hypot(a, c)
        if (l > 1f) { a /= l; c /= l }
        if (l < 0.12f) { a = 0f; c = 0f }
        stX = a; stY = c
    }

    private fun dpad(x: Float, y: Float): Int {
        val a = x - dx; val c = y - dy
        if (hypot(a, c) < dr * 0.25f) return 0
        val ang = ((Math.toDegrees(atan2(c, a).toDouble()) + 360 + 22.5) % 360 / 45).toInt()
        return when (ang) {
            0 -> Btn.RIGHT; 1 -> Btn.RIGHT or Btn.DOWN; 2 -> Btn.DOWN; 3 -> Btn.DOWN or Btn.LEFT
            4 -> Btn.LEFT; 5 -> Btn.LEFT or Btn.UP; 6 -> Btn.UP; else -> Btn.UP or Btn.RIGHT
        }
    }

    override fun onTouchEvent(e: MotionEvent): Boolean {
        if (!on) return false
        if (hidden) { hidden = false; invalidate() }
        val i = e.actionIndex; val id = e.getPointerId(i)
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> {
                val x = e.getX(i); val y = e.getY(i)
                val k = keysAt(x, y)
                if (k != 0) held[id] = k
                else if (hypot(x - sx, y - sy) < sr * 1.25f && stickId < 0) { stickId = id; stick(x, y) }
                else if (hypot(x - dx, y - dy) < dr * 1.25f && padId < 0) { padId = id; padBits = dpad(x, y) }
            }
            MotionEvent.ACTION_MOVE -> for (n in 0 until e.pointerCount) {
                val pid = e.getPointerId(n); val x = e.getX(n); val y = e.getY(n)
                if (pid == stickId) stick(x, y) else if (pid == padId) padBits = dpad(x, y) else if (pid in held) held[pid] = keysAt(x, y)
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP -> {
                held.remove(id)
                if (id == stickId) { stickId = -1; stX = 0f; stY = 0f }
                if (id == padId) { padId = -1; padBits = 0 }
            }
            MotionEvent.ACTION_CANCEL -> { held.clear(); stickId = -1; padId = -1; padBits = 0; stX = 0f; stY = 0f }
        }
        send()
        invalidate()
        return true
    }

    override fun onDraw(c: Canvas) {
        if (!on || hidden) return
        var b = padBits
        for (v in held.values) b = b or v
        fun paint(down: Boolean) { fill.color = if (down) Color.argb(alphaBase, 255, 255, 255) else Color.argb(alphaBase * 2 / 3, 0, 0, 0); line.color = Color.argb((alphaBase * 1.6f).toInt().coerceAtMost(255), 255, 255, 255) }
        paint(stickId >= 0)
        c.drawCircle(sx, sy, sr, line)
        c.drawCircle(sx + stX * sr * 0.6f, sy + stY * sr * 0.6f, sr * 0.45f, fill)
        c.drawCircle(sx + stX * sr * 0.6f, sy + stY * sr * 0.6f, sr * 0.45f, line)
        // d-pad
        val bits = intArrayOf(Btn.RIGHT, Btn.DOWN, Btn.LEFT, Btn.UP)
        for (k in 0..3) {
            c.save()
            c.rotate(90f * k, dx, dy)
            paint(padBits and bits[k] != 0)
            val p = Path().apply {
                moveTo(dx + dr * 0.22f, dy); lineTo(dx + dr * 0.42f, dy - dr * 0.24f); lineTo(dx + dr, dy - dr * 0.24f)
                lineTo(dx + dr, dy + dr * 0.24f); lineTo(dx + dr * 0.42f, dy + dr * 0.24f); close()
            }
            c.drawPath(p, fill); c.drawPath(p, line)
            c.restore()
        }
        for (k in shownKeys) {
            paint(b and k.bit != 0)
            if (k.label.length > 1 || k.bit == Btn.L || k.bit == Btn.R) {
                c.drawRoundRect(k.x - k.rx, k.y - k.ry, k.x + k.rx, k.y + k.ry, k.ry, k.ry, fill)
                c.drawRoundRect(k.x - k.rx, k.y - k.ry, k.x + k.rx, k.y + k.ry, k.ry, k.ry, line)
                text.color = line.color
                val ts = text.textSize
                if (k.label.length > 3) text.textSize = ts * 0.62f
                c.drawText(if (k === rosterKey) (if (roster == 2) "PSP" else "PS2") else k.label, k.x, k.y - (text.ascent() + text.descent()) / 2, text)
                text.textSize = ts
                continue
            }
            c.drawCircle(k.x, k.y, k.rx, fill); c.drawCircle(k.x, k.y, k.rx, line)
            val r = k.rx * 0.45f
            val sw = line.strokeWidth
            line.strokeWidth = sw * 2
            when (k.bit) {
                Btn.CIRCLE -> c.drawCircle(k.x, k.y, r, line)
                Btn.CROSS -> { c.drawLine(k.x - r, k.y - r, k.x + r, k.y + r, line); c.drawLine(k.x - r, k.y + r, k.x + r, k.y - r, line) }
                Btn.SQUARE -> c.drawRect(k.x - r, k.y - r, k.x + r, k.y + r, line)
                else -> c.drawPath(Path().apply { moveTo(k.x, k.y - r * 1.1f); lineTo(k.x + r * 1.1f, k.y + r * 0.8f); lineTo(k.x - r * 1.1f, k.y + r * 0.8f); close() }, line)
            }
            line.strokeWidth = sw
        }
    }
}
