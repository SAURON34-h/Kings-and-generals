plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

android {
    namespace = "com.strategosmaximum.app"
    compileSdk = 35
    ndkVersion = "27.0.12077973"

    defaultConfig {
        applicationId = "com.strategosmaximum.app"
        minSdk = 23
        targetSdk = 35
        versionCode = 1
        versionName = "0.1.0"

        ndk {
            abiFilters += setOf("armeabi-v7a", "arm64-v8a")
        }

        externalNativeBuild {
            cmake {
                cppFlags += listOf("-std=c++20")
            }
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    kotlinOptions {
        jvmTarget = "17"
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }
}

val generatePhoneStressMap by tasks.registering(Exec::class) {
    workingDir(rootProject.projectDir)
    commandLine(
        "python3",
        rootProject.file("tools/generate_stgmap01_phone_stress_map.py").absolutePath,
        "--output",
        layout.projectDirectory.file("src/main/assets/maps/stress_7000.stgmap").asFile.absolutePath
    )
}

val stgMap02AssetsRoot = layout.buildDirectory.dir("generated/stgmap02/assets")
val stgMap02PackageDir = layout.buildDirectory.dir(
    "generated/stgmap02/work/stress_7000_stgmap02"
)
android.sourceSets.getByName("main").assets.srcDir(stgMap02AssetsRoot)

val generatePhoneStressMap02 by tasks.registering(Exec::class) {
    workingDir(rootProject.projectDir)
    val packagePath = stgMap02PackageDir.get().asFile
    val assetsPath = stgMap02AssetsRoot.get().asFile
    outputs.dir(assetsPath)
    doFirst {
        packagePath.parentFile.mkdirs()
        assetsPath.mkdirs()
    }
    commandLine(
        "python3",
        rootProject.file("tools/generate_stgmap02_stress_fixture.py").absolutePath,
        "--output",
        packagePath.absolutePath
    )
    doLast {
        val destination = assetsPath.resolve("maps/stress_7000_stgmap02")
        destination.mkdirs()
        packagePath.copyRecursively(destination, overwrite = true)
    }
}

tasks.named("preBuild").configure {
    dependsOn(generatePhoneStressMap)
    dependsOn(generatePhoneStressMap02)
}
