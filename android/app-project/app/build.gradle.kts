plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.plugin.compose")
}

// Die App enthaelt keinen Spielcode und keine Spieldaten: sie uebersetzt das Spiel auf dem Handy (runtime/translate.c).

android {
    namespace = "de.tennisrecomp.app"
    // aktuelle Compose-/Material-3-Bibliotheken verlangen Android 17 QPR (API 37.1) zum Kompilieren
    compileSdk {
        version = release(37) { minorApiLevel = 1 }
    }

    defaultConfig {
        applicationId = "de.tennisrecomp.app"
        minSdk = 29
        targetSdk = 36
        versionCode = 10
        versionName = "1.0"
        ndk { abiFilters += "arm64-v8a" }
    }

    signingConfigs {
        // eigener Signaturschluessel (app.jks im Projektordner, von bauen.ps1 angelegt). Nicht loeschen:
        // ohne ihn lassen sich Updates nur nach Deinstallation einspielen.
        create("release") {
            storeFile = rootProject.file("app.jks")
            storePassword = "tennisrecomp"
            keyAlias = "tennisrecomp"
            keyPassword = "tennisrecomp"
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"), "proguard-rules.pro")
            signingConfig = signingConfigs.getByName("release")
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    buildFeatures { compose = true }
    packaging { jniLibs { useLegacyPackaging = true } }
}

dependencies {
    val bom = platform("androidx.compose:compose-bom:2026.11.01")
    implementation(bom)
    implementation("androidx.compose.material3:material3")
    implementation("androidx.compose.ui:ui")
    implementation("androidx.compose.material:material-icons-extended:1.7.8")
    implementation("androidx.activity:activity-compose:1.13.0")
    implementation("androidx.lifecycle:lifecycle-viewmodel-compose:2.11.1")
    implementation("androidx.core:core-ktx:1.19.1")
    // Bausteine nach Bedarf (siehe references/bausteine.md):
    // implementation("io.coil-kt.coil3:coil-compose:3.6.3")            // Bilder aus URL/Datei
    // implementation("io.coil-kt.coil3:coil-network-okhttp:3.6.3")
    // implementation("com.squareup.okhttp3:okhttp:5.5.1")               // Netzwerk
    // implementation("org.jsoup:jsoup:1.24.1")                          // HTML auslesen
    // implementation("androidx.work:work-runtime-ktx:2.12.0")           // taegliche Hintergrundaufgabe
    // implementation("androidx.glance:glance-appwidget:1.2.0")          // Widget
    // implementation("androidx.glance:glance-material3:1.2.0")
}
