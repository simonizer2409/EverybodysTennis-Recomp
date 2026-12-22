package de.tennisrecomp.app

import android.view.Surface

/** The native game (libtennis.so). */
object Native {
    init { System.loadLibrary("tennis") }

    @JvmStatic external fun start(host: GameActivity, root: String, game: String, isoFd: Int, lang: Int, args: String)
    /** 0: the European disc UCES01420, 1: something else, 2: a CHD that cannot be read */
    @JvmStatic external fun checkDisc(fd: Int): Int
    @JvmStatic external fun surface(s: Surface?)
    @JvmStatic external fun hold(on: Boolean)
    @JvmStatic external fun pad(player: Int, buttons: Int, x: Int, y: Int)
    @JvmStatic external fun view(w: Int, h: Int)
    @JvmStatic external fun driver(path: String, draw: Int, flicker: Boolean)
    @JvmStatic external fun driverState(): Int
    @JvmStatic external fun fps(): Int
    @JvmStatic external fun fpsOut(): Int
    @JvmStatic external fun screen(hz: Float, nits: Float)
}

/** Buttons of the PSP. */
object Btn {
    const val SELECT = 0x1; const val START = 0x8; const val UP = 0x10; const val RIGHT = 0x20; const val DOWN = 0x40; const val LEFT = 0x80
    const val L = 0x100; const val R = 0x200; const val TRIANGLE = 0x1000; const val CIRCLE = 0x2000; const val CROSS = 0x4000; const val SQUARE = 0x8000
    /** not on the PSP: they switch between the PSP and the PS2 characters, elsewhere they are L / R */
    const val L2 = 0x10000; const val R2 = 0x20000
}
