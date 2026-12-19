import org.jetbrains.kotlin.gradle.dsl.JvmTarget

plugins {
    alias(libs.plugins.android.application)
}

android {
    namespace = "com.rrgmc.highraven.v0"
    // 37, so that ACCESS_LOCAL_NETWORK applies.
    compileSdk = 37

    defaultConfig {
        applicationId = "com.rrgmc.highraven.v0"
        minSdk = 30
        targetSdk = 37
        versionName = "0.0.0"
        versionCode = 1
    }
    // With one's own key, the probe can be installed over one built on another computer.
    System.getenv("SIGNING_STORE_FILE")?.let { store ->
        signingConfigs.getByName("debug") {
            storeFile = file(store)
            storePassword = System.getenv("SIGNING_STORE_PASSWORD")
            keyAlias = System.getenv("SIGNING_KEY_ALIAS")
            keyPassword = System.getenv("SIGNING_KEY_PASSWORD")
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    lint {
        warningsAsErrors = true
        // The versions are pinned. The last three are about the look of an app that nobody keeps.
        disable += setOf(
            "OldTargetApi", "GradleDependency", "AndroidGradlePluginVersion", "NewerVersionAvailable",
            "SetTextI18n", "MissingApplicationIcon", "DataExtractionRules",
            // Not for a store: whether the exemption is needed is one of the questions.
            "BatteryLife", "UnusedAttribute",
        )
    }
}

kotlin {
    compilerOptions { jvmTarget = JvmTarget.JVM_17 }
}

dependencies {
    implementation(libs.okhttp)
    testImplementation(libs.junit)
}
