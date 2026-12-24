package de.tennisrecomp.app

import android.content.Intent
import android.graphics.Color
import android.os.Build
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.SystemBarStyle
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.viewModels
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.material3.ExperimentalMaterial3ExpressiveApi
import androidx.compose.material3.MaterialExpressiveTheme
import androidx.compose.material3.MotionScheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.dynamicDarkColorScheme
import androidx.compose.material3.dynamicLightColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.ui.platform.LocalContext
import de.tennisrecomp.app.ui.App

class MainActivity : ComponentActivity() {
    private val vm: LauncherVm by viewModels()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        // tests: adb shell am start ... --es args "--input ..."
        intent.getStringExtra("args")?.let { if (savedInstanceState == null) startGame(it) }
        setContent {
            val dark = isSystemInDarkTheme()
            DisposableEffect(dark) {
                val style = if (dark) SystemBarStyle.dark(Color.TRANSPARENT) else SystemBarStyle.light(Color.TRANSPARENT, Color.TRANSPARENT)
                enableEdgeToEdge(statusBarStyle = style, navigationBarStyle = style)
                onDispose { }
            }
            AppTheme(dark) { App(vm) { startGame("") } }
        }
    }

    override fun onResume() { super.onResume(); vm.refresh() }

    private fun startGame(args: String) {
        val i = Intent(this, GameActivity::class.java).putExtra("args", args)
        vm.isoUri()?.let { i.putExtra("iso", it.toString()); i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION) }
        vm.texUri()?.let { i.putExtra("textures", it.toString()); i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION) }
        startActivity(i)
    }
}

/* Material You: colours of the wallpaper (Android 12+), otherwise the Material colours */
@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun AppTheme(dark: Boolean, content: @Composable () -> Unit) {
    val ctx = LocalContext.current
    val scheme = when {
        Build.VERSION.SDK_INT >= 31 -> if (dark) dynamicDarkColorScheme(ctx) else dynamicLightColorScheme(ctx)
        dark -> darkColorScheme()
        else -> lightColorScheme()
    }
    MaterialExpressiveTheme(colorScheme = scheme, motionScheme = MotionScheme.expressive(), content = content)
}
