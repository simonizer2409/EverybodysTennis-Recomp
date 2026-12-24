package de.tennisrecomp.app

import android.app.Activity
import android.app.AlertDialog
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Rect
import android.graphics.Typeface
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.Process
import android.text.InputFilter
import android.view.Gravity
import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.View
import android.view.WindowInsets
import android.view.WindowInsetsController
import android.view.WindowManager
import android.widget.EditText
import android.widget.FrameLayout
import android.widget.TextView
import android.widget.Toast
import java.io.File
import java.util.Locale
import java.util.concurrent.CountDownLatch
import kotlin.math.abs
import kotlin.math.roundToInt

/** The game's screen. Runs in a process of its own, so every start is a fresh one. */
class GameActivity : Activity(), SurfaceHolder.Callback {
    private lateinit var frame: FrameLayout
    private lateinit var surface: SurfaceView
    private lateinit var touch: TouchPad
    private lateinit var fpsText: TextView
    private lateinit var sign: TextView
    private lateinit var picker: ColourPicker
    private lateinit var prefs: Ini
    private val main = Handler(Looper.getMainLooper())
    private val pads = Array(2) { PadInput() }
    private val devices = mutableListOf<Int>()   // controllers in the order in which they were first used

    private var textures: TexturePacks? = null

    class PadInput { var keys = 0; var hat = 0; var x = 128; var y = 128; var trig = 0 }

    override fun onCreate(b: Bundle?) {
        super.onCreate(b)
        val root = Files.root(this)
        prefs = Ini(File(root, "tennis.ini"))
        if (Build.VERSION.SDK_INT >= 28) window.attributes.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        frame = FrameLayout(this)
        frame.setBackgroundColor(Color.BLACK)
        surface = SurfaceView(this)
        frame.addView(surface, FrameLayout.LayoutParams(-1, -1, Gravity.CENTER))
        sign = TextView(this).apply {
            setTextColor(Color.WHITE); typeface = Typeface.DEFAULT_BOLD; gravity = Gravity.CENTER; visibility = View.GONE
        }
        frame.addView(sign, FrameLayout.LayoutParams(-2, -2))
        picker = ColourPicker(this).apply { visibility = View.GONE }
        frame.addView(picker, FrameLayout.LayoutParams(-2, -2))
        touch = TouchPad(this, prefs) { buttons, x, y -> touchState(buttons, x, y) }
        frame.addView(touch, FrameLayout.LayoutParams(-1, -1))
        fpsText = TextView(this).apply { setTextColor(Color.WHITE); textSize = 14f; setShadowLayer(4f, 0f, 0f, Color.BLACK); setPadding(32, 12, 0, 0) }
        frame.addView(fpsText)
        fpsText.visibility = if (prefs.int("video", "showfps", 0) != 0) View.VISIBLE else View.GONE
        setContentView(frame)
        frame.addOnLayoutChangeListener { _, l, t, r, bt, _, _, _, _ -> place(r - l, bt - t) }
        surface.holder.addCallback(this)
        val lang = when (Locale.getDefault().language) { "fr" -> 2; "es" -> 3; "de" -> 4; "it" -> 5; else -> 1 }
        val fd = openIso()
        if (fd < 0) { fatal(getString(R.string.no_iso)); return }
        pickRate()
        val drv = if (prefs.int("video", "renderer", 1) != 0) Files.driver(this, prefs.str("video", "driver", "")) else null
        if (drv != null) { Files.driverTrial(this).writeText("1"); Native.driver(drv.path, prefs.int("video", "driverdraw", 0), prefs.int("video", "driverflicker", 0) != 0); watchDriver() }
        textures = intent.getStringExtra("textures")?.let { TexturePacks(this, Uri.parse(it)) }
        Native.start(this, root.path, Files.game(this), fd, lang, intent.getStringExtra("args") ?: "")
        main.post(object : Runnable { override fun run() { val out = Native.fpsOut(); fpsText.text = if (out > 0) "${Native.fps()} → $out fps" else if (out < 0) tr("${Native.fps()} fps (Zwischenbilder nicht möglich)", "${Native.fps()} fps (generated pictures not possible)") else "${Native.fps()} fps"; main.postDelayed(this, 500) } })
    }

    /** The driver works once pictures are shown. */
    private fun watchDriver() {
        main.postDelayed({
            if (Native.driverState() < 0) {
                Files.driverTrial(this).delete()
                Toast.makeText(this, tr("Der importierte Treiber läuft hier nicht. Es wird der Treiber des Handys benutzt.", "The imported driver does not work here. The phone's own driver is used."), Toast.LENGTH_LONG).show()
            } else if (Native.fps() > 0) Files.driverTrial(this).delete()
            else watchDriver()
        }, 500)
    }

    /** A screen refresh rate that fits the generated pictures. */
    private fun pickRate() {
        @Suppress("DEPRECATION") val d = windowManager.defaultDisplay
        var hz = d.refreshRate
        val fg = prefs.int("framegen", "on", 0)
        if (fg > 0 && Files.dll(this).exists()) {
            val want = minOf(30 shl fg, intArrayOf(60, 120, 240, 100000)[prefs.int("framegen", "limit", 0).coerceIn(0, 3)])
            val cur = d.mode
            val same = d.supportedModes.filter { it.physicalWidth == cur.physicalWidth && it.physicalHeight == cur.physicalHeight }
            val m = same.filter { it.refreshRate > want - 2 }.minByOrNull { it.refreshRate } ?: same.maxByOrNull { it.refreshRate }
            if (m != null) { hz = m.refreshRate; window.attributes = window.attributes.apply { preferredDisplayModeId = m.modeId } }
        }
        Native.screen(hz, Files.hdrNits(this))
    }

    private fun openIso(): Int {
        val uri = intent.getStringExtra("iso")
        return try {
            if (uri != null) contentResolver.openFileDescriptor(Uri.parse(uri), "r")!!.detachFd()
            else android.os.ParcelFileDescriptor.open(File(Files.root(this), "data/disc.iso"), android.os.ParcelFileDescriptor.MODE_READ_ONLY).detachFd()
        } catch (e: Exception) { -1 }
    }

    /** Size of the picture: the chosen format, whole multiples or the full screen. */
    private fun place(w: Int, h: Int) {
        if (w <= 0 || h <= 0) return
        val ar = floatArrayOf(480f / 272f, 1.6f, 1.5f, 4f / 3f, 19.5f / 9f)[prefs.int("video", "aspect", 0).coerceIn(0, 4)]
        var pw = w; var ph = h
        if (prefs.int("video", "scaling", 0) != 2) {
            ph = (w / ar).roundToInt()
            if (ph > h) { ph = h; pw = (h * ar).roundToInt() }
            val step = ph / 272
            if (prefs.int("video", "scaling", 0) == 1 && step > 0) { ph = 272 * step; pw = (ph * ar).roundToInt() }
        }
        val lp = surface.layoutParams as FrameLayout.LayoutParams
        if (lp.width != pw || lp.height != ph) { lp.width = pw; lp.height = ph; surface.post { surface.layoutParams = lp } }
        val ox = (w - pw) / 2; val oy = (h - ph) / 2
        (sign.layoutParams as FrameLayout.LayoutParams).apply {
            leftMargin = ox + pw * 146 / 480; topMargin = oy + ph * 4 / 272; width = pw * 92 / 480; height = ph * 25 / 272
        }
        sign.setTextSize(0, ph * 14f / 272f)
        (picker.layoutParams as FrameLayout.LayoutParams).apply {
            leftMargin = ox + pw * 92 / 480; topMargin = oy + ph * 150 / 272; width = pw * 296 / 480; height = ph * 92 / 272
        }
    }

    private fun hideBars() {
        if (Build.VERSION.SDK_INT >= 30) {
            window.setDecorFitsSystemWindows(false)
            window.insetsController?.let {
                it.systemBarsBehavior = WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
                it.hide(WindowInsets.Type.systemBars())
            }
        } else @Suppress("DEPRECATION") {
            window.decorView.systemUiVisibility = View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY or View.SYSTEM_UI_FLAG_FULLSCREEN or
                View.SYSTEM_UI_FLAG_HIDE_NAVIGATION or View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
        }
    }

    override fun onWindowFocusChanged(f: Boolean) { super.onWindowFocusChanged(f); if (f) hideBars() }
    override fun onResume() { super.onResume(); Native.hold(false) }
    override fun onPause() { Native.hold(true); super.onPause() }
    override fun onStop() { Files.driverTrial(this).delete(); super.onStop() }
    override fun onDestroy() { super.onDestroy(); if (isFinishing) Process.killProcess(Process.myPid()) }

    override fun surfaceCreated(h: SurfaceHolder) {}
    override fun surfaceChanged(h: SurfaceHolder, f: Int, w: Int, ht: Int) { Native.view(w, ht); if (!seen) { seen = true; Native.surface(h.surface) } }
    override fun surfaceDestroyed(h: SurfaceHolder) { seen = false; Native.surface(null) }
    private var seen = false

    @Deprecated("Deprecated in Java")
    override fun onBackPressed() {
        Native.hold(true)
        AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert)
            .setTitle(R.string.pause)
            .setItems(arrayOf(getString(R.string.resume), getString(R.string.to_launcher))) { _, i -> if (i == 1) finish() else Native.hold(false) }
            .setOnCancelListener { Native.hold(false) }
            .show()
    }

    // ------------------------------------------------------------ input
    private var touchB = 0; private var touchX = 128; private var touchY = 128
    private fun touchState(b: Int, x: Int, y: Int) { touchB = b; touchX = x; touchY = y; send(0) }

    private fun send(p: Int) {
        val d = pads[p]
        var b = d.keys or d.hat or d.trig
        var x = d.x; var y = d.y
        if (p == 0) { b = b or touchB; if (touchX != 128 || touchY != 128) { x = touchX; y = touchY } }
        Native.pad(p, b, x, y)
    }

    /** Which player a device belongs to: the first controller is player 1, the second player 2. */
    private fun playerOf(dev: InputDevice?): Int {
        val id = dev?.id ?: return 0
        val pad = dev.sources and InputDevice.SOURCE_GAMEPAD == InputDevice.SOURCE_GAMEPAD || dev.sources and InputDevice.SOURCE_JOYSTICK == InputDevice.SOURCE_JOYSTICK
        if (!pad) return 0
        if (id !in devices) devices.add(id)
        val i = devices.indexOf(id)
        // with touch for player 1 the first controller can be player 2
        return if (prefs.int("input", "firstpad", 1) == 2) (1 - i).coerceIn(0, 1) else i.coerceIn(0, 1)
    }

    private fun keyBit(code: Int): Int = when (code) {
        KeyEvent.KEYCODE_BUTTON_A, KeyEvent.KEYCODE_K, KeyEvent.KEYCODE_SPACE -> Btn.CROSS
        KeyEvent.KEYCODE_BUTTON_B, KeyEvent.KEYCODE_L -> Btn.CIRCLE
        KeyEvent.KEYCODE_BUTTON_X, KeyEvent.KEYCODE_J -> Btn.SQUARE
        KeyEvent.KEYCODE_BUTTON_Y, KeyEvent.KEYCODE_I -> Btn.TRIANGLE
        KeyEvent.KEYCODE_BUTTON_L1, KeyEvent.KEYCODE_Q -> Btn.L
        KeyEvent.KEYCODE_BUTTON_L2, KeyEvent.KEYCODE_PAGE_UP -> Btn.L2
        KeyEvent.KEYCODE_BUTTON_R1, KeyEvent.KEYCODE_E -> Btn.R
        KeyEvent.KEYCODE_BUTTON_R2, KeyEvent.KEYCODE_PAGE_DOWN -> Btn.R2
        KeyEvent.KEYCODE_BUTTON_START, KeyEvent.KEYCODE_ENTER -> Btn.START
        KeyEvent.KEYCODE_BUTTON_SELECT, KeyEvent.KEYCODE_DEL -> Btn.SELECT
        KeyEvent.KEYCODE_DPAD_UP, KeyEvent.KEYCODE_W -> Btn.UP
        KeyEvent.KEYCODE_DPAD_DOWN, KeyEvent.KEYCODE_S -> Btn.DOWN
        KeyEvent.KEYCODE_DPAD_LEFT, KeyEvent.KEYCODE_A -> Btn.LEFT
        KeyEvent.KEYCODE_DPAD_RIGHT, KeyEvent.KEYCODE_D -> Btn.RIGHT
        else -> 0
    }

    override fun dispatchKeyEvent(e: KeyEvent): Boolean {
        val bit = keyBit(e.keyCode)
        if (bit == 0) return super.dispatchKeyEvent(e)
        val p = playerOf(e.device)
        if (e.action == KeyEvent.ACTION_DOWN) pads[p].keys = pads[p].keys or bit else pads[p].keys = pads[p].keys and bit.inv()
        touch.padUsed()
        send(p)
        return true
    }

    override fun dispatchGenericMotionEvent(e: MotionEvent): Boolean {
        if (e.source and InputDevice.SOURCE_JOYSTICK != InputDevice.SOURCE_JOYSTICK || e.action != MotionEvent.ACTION_MOVE) return super.dispatchGenericMotionEvent(e)
        val p = playerOf(e.device)
        val d = pads[p]
        fun ax(a: Int): Int { val v = e.getAxisValue(a); return if (abs(v) < 0.15f) 128 else (128 + v * 127).roundToInt().coerceIn(0, 255) }
        d.x = ax(MotionEvent.AXIS_X); d.y = ax(MotionEvent.AXIS_Y)
        val hx = e.getAxisValue(MotionEvent.AXIS_HAT_X); val hy = e.getAxisValue(MotionEvent.AXIS_HAT_Y)
        d.hat = (if (hx < -0.5f) Btn.LEFT else if (hx > 0.5f) Btn.RIGHT else 0) or (if (hy < -0.5f) Btn.UP else if (hy > 0.5f) Btn.DOWN else 0)
        val l = maxOf(e.getAxisValue(MotionEvent.AXIS_LTRIGGER), e.getAxisValue(MotionEvent.AXIS_BRAKE))
        val r = maxOf(e.getAxisValue(MotionEvent.AXIS_RTRIGGER), e.getAxisValue(MotionEvent.AXIS_GAS))
        d.trig = (if (l > 0.4f) Btn.L2 else 0) or (if (r > 0.4f) Btn.R2 else 0)
        if (d.x != 128 || d.y != 128 || d.hat != 0) touch.padUsed()
        send(p)
        return true
    }

    // ------------------------------------------------------------ called by the game (its helper thread)
    @Suppress("unused")
    fun glyph(px: Int, code: Int, out: IntArray): ByteArray {
        val p = Paint(Paint.ANTI_ALIAS_FLAG).apply { textSize = px.toFloat(); typeface = Typeface.SANS_SERIF }
        val s = String(Character.toChars(if (Character.isValidCodePoint(code) && code >= 32) code else 32))
        val r = Rect()
        p.getTextBounds(s, 0, s.length, r)
        val fm = p.fontMetricsInt
        val w = r.width(); val h = r.height()
        out[0] = w; out[1] = h; out[2] = r.left; out[3] = -r.top; out[4] = p.measureText(s).roundToInt()
        out[5] = -fm.ascent; out[6] = fm.descent; out[7] = px + px / 4
        if (w <= 0 || h <= 0) return ByteArray(0)
        val bm = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
        p.color = Color.WHITE
        Canvas(bm).drawText(s, -r.left.toFloat(), -r.top.toFloat(), p)
        val px2 = IntArray(w * h)
        bm.getPixels(px2, 0, w, 0, 0, w, h)
        return ByteArray(w * h) { (px2[it] ushr 24).toByte() }
    }

    @Suppress("unused")
    fun askText(text: String, limit: Int): String? {
        val done = CountDownLatch(1)
        var result: String? = null
        runOnUiThread {
            val edit = EditText(this).apply { setText(text); filters = arrayOf(InputFilter.LengthFilter(limit)); isSingleLine = true; setSelection(text.length.coerceAtMost(limit)) }
            AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert).setTitle(R.string.enter_text).setView(edit)
                .setPositiveButton(android.R.string.ok) { _, _ -> result = edit.text.toString() }
                .setNegativeButton(android.R.string.cancel, null)
                .setOnDismissListener { done.countDown(); hideBars() }.show()
            edit.requestFocus()
        }
        done.await()
        return result
    }

    /** Folders with texture packs in the one the user chose, null: none chosen (threads of texpack.inc). */
    @Suppress("unused")
    fun packs(): Array<String>? = textures?.packs?.map { it.name }?.toTypedArray()

    /** The pictures in such a pack, one name in a line. */
    @Suppress("unused")
    fun packNames(folder: Int): String? = textures?.packs?.getOrNull(folder)?.names?.joinToString("\n")

    /** A file of such a pack: file descriptor, -1 if it is not there. */
    @Suppress("unused")
    fun packFile(folder: Int, name: String): Int = textures?.file(folder, name) ?: -1

    @Suppress("unused")
    fun fatal(text: String) = runOnUiThread {
        AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert).setTitle(R.string.app_name).setMessage(text).setCancelable(false)
            .setPositiveButton(android.R.string.ok) { _, _ -> finish() }.show()
    }

    /** Over the picture: whose turn it is in the character select (0: no sign), the touch button for the PS2 characters
     *  (roster, see TouchPad) and the colours of Jun's costume (pick: 0 none, else 1 + costume * 5 + colour).
     *  lang: the game's language, 0 English, 1 French, 2 Spanish, 3 German, 4 Italian. */
    @Suppress("unused")
    fun overlay(player: Int, lang: Int, roster: Int, pick: Int) = runOnUiThread {
        touch.roster = roster
        picker.visibility = if (pick == 0) View.GONE else View.VISIBLE
        if (pick != 0) picker.show((pick - 1) / 5, (pick - 1) % 5, lang)
        sign.visibility = if (player == 0) View.GONE else View.VISIBLE
        if (player != 0) {
            sign.text = arrayOf("Player", "Joueur", "Jugador", "Spieler", "Giocatore")[lang.coerceIn(0, 4)] + " " + player
            sign.background = android.graphics.drawable.GradientDrawable().apply {
                cornerRadius = 999f
                colors = if (player == 1) intArrayOf(0xFFF0404C.toInt(), 0xFFC0101E.toInt()) else intArrayOf(0xFF3F8CF0.toInt(), 0xFF1450B8.toInt())
                setStroke(4, Color.WHITE)
            }
        }
    }
}
