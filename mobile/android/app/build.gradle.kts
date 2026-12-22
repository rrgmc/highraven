import org.jetbrains.kotlin.gradle.dsl.JvmTarget

plugins {
    alias(libs.plugins.android.application)
    alias(libs.plugins.kotlin.compose)
}

// The release passes the version of its tag, -PappVersion=X.Y.Z. It is never written here.
val appVersion = (findProperty("appVersion") as String?) ?: "0.0.0"
val (major, minor, patch) = appVersion.substringBefore('-').split('.').map { it.toInt() }

android {
    namespace = "com.rangelreale.highraven"
    // 37, so that the permission for the local network (ACCESS_LOCAL_NETWORK) applies.
    compileSdk = 37

    defaultConfig {
        applicationId = "com.rangelreale.highraven"
        minSdk = 34
        targetSdk = 37
        versionName = appVersion
        // At least 1, which 0.0.0 would not give.
        versionCode = maxOf(1, major * 10_000 + minor * 100 + patch)
    }

    // Only the release has the key. Any other release build is signed with the debug key.
    val releaseSigning = System.getenv("SIGNING_STORE_FILE")?.takeIf { it.isNotEmpty() }?.let { store ->
        signingConfigs.create("release") {
            storeFile = file(store)
            storePassword = System.getenv("SIGNING_STORE_PASSWORD")
            keyAlias = System.getenv("SIGNING_KEY_ALIAS")
            keyPassword = System.getenv("SIGNING_KEY_PASSWORD")
        }
    }
    buildTypes {
        release {
            signingConfig = releaseSigning ?: signingConfigs.getByName("debug")
        }
    }

    buildFeatures { compose = true }

    // The tests of the screens run on the JVM too, with the app's own strings.
    testOptions { unitTests.isIncludeAndroidResources = true }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    lint {
        warningsAsErrors = true
        // The versions are pinned on purpose.
        disable += setOf(
            "OldTargetApi", "GradleDependency", "AndroidGradlePluginVersion", "NewerVersionAvailable",
        )
    }
}

kotlin {
    compilerOptions {
        jvmTarget = JvmTarget.JVM_17
        allWarningsAsErrors = true
    }
}

// The cases that the C++ tests run too. As an input, so that a changed case runs the tests again.
val sharedCases = rootProject.file("../../tests/cases")
tasks.withType<Test>().configureEach {
    inputs.files(fileTree(sharedCases))
        .withPropertyName("sharedCases")
        .withPathSensitivity(PathSensitivity.RELATIVE)
    systemProperty("highraven.cases", sharedCases.path)
}

dependencies {
    implementation(platform(libs.androidx.compose.bom))
    implementation(libs.androidx.activity.compose)
    implementation(libs.androidx.camera.camera2)
    implementation(libs.androidx.camera.compose)
    implementation(libs.androidx.camera.lifecycle)
    implementation(libs.androidx.compose.material3)
    implementation(libs.androidx.compose.ui)
    implementation(libs.androidx.compose.ui.tooling.preview)
    implementation(libs.androidx.lifecycle.process)
    implementation(libs.androidx.lifecycle.runtime.compose)
    implementation(libs.kotlinx.coroutines.android)
    // JSON as a tree alone, read by hand: so without the plugin of the compiler.
    implementation(libs.kotlinx.serialization.json)
    implementation(libs.okhttp)
    implementation(libs.zxing.core)
    debugImplementation(libs.androidx.compose.ui.tooling)
    debugImplementation(libs.androidx.compose.ui.test.manifest)
    testImplementation(platform(libs.androidx.compose.bom))
    testImplementation(libs.androidx.compose.ui.test.junit4)
    testImplementation(libs.junit)
    testImplementation(libs.okhttp.mockwebserver)
    testImplementation(libs.okhttp.tls)
    testImplementation(libs.robolectric)
}
