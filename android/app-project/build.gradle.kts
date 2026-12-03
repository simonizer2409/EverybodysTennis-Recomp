plugins {
    id("com.android.application") version "9.5.3" apply false
    id("org.jetbrains.kotlin.plugin.compose") version "2.4.21" apply false
}

// Build-Ausgaben nicht im (OneDrive-)Projektordner ablegen
allprojects {
    layout.buildDirectory.set(file(System.getenv("LOCALAPPDATA") + "/TennisRecompAndroidBuild/" + project.name))
}
