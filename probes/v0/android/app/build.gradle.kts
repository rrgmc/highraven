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
            "BatteryLife",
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
