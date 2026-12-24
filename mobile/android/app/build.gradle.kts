import org.jetbrains.kotlin.gradle.dsl.JvmTarget

plugins {
    alias(libs.plugins.android.application)
    alias(libs.plugins.kotlin.compose)
}

// The release passes the version of its tag, -PappVersion=X.Y.Z. It is never written here.
val appVersion = (findProperty("appVersion") as String?) ?: "0.0.0"
val (major, minor, patch) = appVersion.substringBefore('-').split('.').map { it.toInt() }

// The code that Android compares: it installs an equal or a higher one over the app, and refuses a
// lower one. So the prereleases of a version and the version itself, which share a code, install over
// each other, and a later version over all of them. packaging/check.sh computes it too.
require(minor < 100 && patch < 100) { "$appVersion would get the code of another version" }
val appVersionCode = major * 10_000 + minor * 100 + patch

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
        versionCode = maxOf(1, appVersionCode)
    }

    // With a key in SIGNING_*, a release build is signed with it, else with the debug key. With
    // -Punsigned it is not signed: the release does that in a job of its own (packaging/sign.sh).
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
            signingConfig = when {
                project.hasProperty("unsigned") -> null
                else -> releaseSigning ?: signingConfigs.getByName("debug")
            }
            // R8 stays off: nothing tests the shrunk app, and a class that it takes away by mistake
            // only fails on the phone.
            isMinifyEnabled = false
        }
    }

    buildFeatures { compose = true }

    // The tests of the screens run on the JVM too, with the app's own strings.
    testOptions {
        unitTests.isIncludeAndroidResources = true
        // OpenJDK 21.0.2 on an Apple chip can crash while it compiles this loop of Compose ("Field too big
        // for insn"), in about one run of four. It is interpreted instead.
        unitTests.all {
            it.jvmArgs(
                "-XX:CompileCommand=quiet",
                "-XX:CompileCommand=exclude,androidx.compose.runtime.Recomposer\$runRecomposeAndApplyChanges\$2::invokeSuspend*",
            )
        }
    }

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

/** What the app shows under Licenses. */
@CacheableTask
abstract class CopyLicenses : DefaultTask() {
    @get:InputFile
    @get:PathSensitive(PathSensitivity.NONE)
    abstract val own: RegularFileProperty

    @get:InputFiles
    @get:PathSensitive(PathSensitivity.NAME_ONLY)
    abstract val others: ConfigurableFileCollection

    @get:OutputDirectory
    abstract val assets: DirectoryProperty

    @TaskAction
    fun copy() {
        val folder = assets.get().asFile.resolve("licenses")
        folder.deleteRecursively()
        own.get().asFile.copyTo(folder.resolve("High Raven.txt"))
        others.forEach { it.copyTo(folder.resolve(it.name)) }
    }
}

val copyLicenses = tasks.register<CopyLicenses>("copyLicenses") {
    own = rootProject.file("../../LICENSE")
    others.from(rootProject.fileTree("../../licenses/android"), rootProject.file("../../licenses/icons.txt"))
}

/** The icons that a pill can have, which the desktop has too. */
@CacheableTask
abstract class CopyIcons : DefaultTask() {
    @get:InputFile
    @get:PathSensitive(PathSensitivity.NONE)
    abstract val icons: RegularFileProperty

    @get:OutputDirectory
    abstract val assets: DirectoryProperty

    @TaskAction
    fun copy() {
        icons.get().asFile.copyTo(assets.get().asFile.resolve("icons.tsv"), overwrite = true)
    }
}

val copyIcons = tasks.register<CopyIcons>("copyIcons") { icons = rootProject.file("../../resources/icons/icons.tsv") }
androidComponents.onVariants {
    it.sources.assets?.addGeneratedSourceDirectory(copyLicenses, CopyLicenses::assets)
    it.sources.assets?.addGeneratedSourceDirectory(copyIcons, CopyIcons::assets)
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
