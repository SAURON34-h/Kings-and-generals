plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

dependencies {
    implementation("androidx.customview:customview:1.1.0")
    testImplementation("junit:junit:4.13.2")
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

val organicMapWork=layout.buildDirectory.dir("generated/organic-map/work")
val organicMapAssets=layout.buildDirectory.dir("generated/organic-map/assets")
android.sourceSets.getByName("main").assets.srcDir(organicMapAssets)
val generateOrganicMap by tasks.registering(Exec::class) {
 workingDir(rootProject.projectDir)
 val work=organicMapWork.get().asFile;val assets=organicMapAssets.get().asFile
 outputs.dir(assets);doFirst { work.mkdirs();assets.mkdirs() }
 commandLine("python3",rootProject.file("tools/generate_organic_400_map.py").absolutePath,"--output-dir",work.absolutePath)
 doLast {
  val source=work.resolve("organic_400_stgmap02");val destination=assets.resolve("maps/organic_400_stgmap02")
  destination.mkdirs();source.copyRecursively(destination,overwrite=true)
 }
}
val generatedLayerCatalog=organicMapAssets.map { it.file("maps/organic_400_stgmap02/layers.stglayer").asFile }
val generateLayerCatalog by tasks.registering(Exec::class) {
 dependsOn(generateOrganicMap)
 workingDir(rootProject.projectDir)
 val packageDir=organicMapAssets.get().file("maps/organic_400_stgmap02").asFile
 inputs.file(packageDir.resolve("map.stgmap2"))
 outputs.file(generatedLayerCatalog)
 commandLine(
  "python3",rootProject.file("tools/generate_stglayer_catalog.py").absolutePath,
  "--package-dir",packageDir.absolutePath,
  "--era-map-id","organic-400-v1"
 )
}
tasks.named("preBuild").configure { dependsOn(generateLayerCatalog) }
