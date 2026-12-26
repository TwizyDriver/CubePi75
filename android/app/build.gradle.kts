plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

android {
    namespace = "de.daniel.wuerfel"
    compileSdk = 34

    defaultConfig {
        applicationId = "de.daniel.wuerfel"
        minSdk = 26
        targetSdk = 34
        versionCode = 24
        versionName = "1.23"
    }

    buildTypes {
        release {
            isMinifyEnabled = false
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions {
        jvmTarget = "17"
    }
}
// keine Abhaengigkeiten: nur das Android-SDK selbst
