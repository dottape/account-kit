plugins {
    id("com.android.library") version "9.0.1"
}

android {
    namespace = "dev.dottape.account"
    compileSdk = 36
    defaultConfig {
        minSdk = 26
        testInstrumentationRunner = "dev.dottape.account.AccountCheck"
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}

// Compile tracked files directly so diagnostics refer to the public sources.
tasks.withType<org.jetbrains.kotlin.gradle.tasks.KotlinCompile>().configureEach {
    when (name) {
        "compileDebugKotlin", "compileReleaseKotlin" -> source(file("../AccountKit.kt"))
        "compileDebugAndroidTestKotlin" -> source(file("../AccountCheck.kt"))
    }
}
