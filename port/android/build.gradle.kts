// build.gradle.kts - MicroDexed-touch for Android with Gradle (Android Studio).
// The same app as tools/android-build.sh, from the same files:
//  - native code: CMakeLists.txt (host/core/HostCore.cmake and the Android
//    front end), built by Gradle's CMake per ABI
//  - MDTActivity: java/, resources: res/ and the generated icon
//    (tools/android-icon.py), assets: the SD card image
//    (tools/android-sdimage.sh), both generated before the build
//  - version: MDT's firmware version and the port's commit count
// Output in build/gradle (build/ itself belongs to tools/android-build.sh).
// Release signing: MDT_KEYSTORE, MDT_KEY_ALIAS, MDT_KEYSTORE_PASS (MDT_KEY_PASS).

plugins {
	id("com.android.application") version "9.4.1"
}

val port = projectDir.parentFile
val generated = layout.buildDirectory.dir("generated/mdt")
layout.buildDirectory.set(file("build/gradle"))

// MDT's firmware version (platformio.ini) and the port's commit count
val firmwareVersion = file("${port}/../MicroDexed-touch/platformio.ini").readLines()
	.firstOrNull { it.startsWith("firmware_version") }?.substringAfter("=")?.trim() ?: "0"
val commitCount = providers.exec {
	commandLine("git", "-C", port.path, "rev-list", "--count", "HEAD")
}.standardOutput.asText.get().trim().toInt()

android {
	namespace = "org.mdtport.microdexedtouch"
	compileSdk = 37
	ndkVersion = "30.0.16248370"

	defaultConfig {
		applicationId = "org.mdtport.microdexedtouch"
		minSdk = 29
		targetSdk = 35		// 36+: Back always finishes the activity (predictive back)
		versionCode = commitCount
		versionName = "$firmwareVersion-android"

		ndk {
			abiFilters += listOf("arm64-v8a", "x86_64")
		}
		externalNativeBuild {
			cmake {
				// optimized also in the debug build: MDT renders audio in real time
				arguments += "-DCMAKE_BUILD_TYPE=RelWithDebInfo"
			}
		}
	}

	externalNativeBuild {
		cmake {
			path = file("CMakeLists.txt")
			version = "4.1.2"
		}
	}

	sourceSets {
		getByName("main") {
			manifest.srcFile("AndroidManifest.xml")
			java.directories.add("java")
			res.directories.add("res")
			res.directories.add(generated.get().dir("res").asFile.path)
			assets.directories.add(generated.get().dir("assets").asFile.path)
		}
	}

	signingConfigs {
		create("release") {
			val keystore = System.getenv("MDT_KEYSTORE")
			if (keystore != null) {
				storeFile = file(keystore)
				keyAlias = System.getenv("MDT_KEY_ALIAS")
				storePassword = System.getenv("MDT_KEYSTORE_PASS")
				keyPassword = System.getenv("MDT_KEY_PASS") ?: System.getenv("MDT_KEYSTORE_PASS")
			}
		}
	}

	buildTypes {
		getByName("release") {
			isMinifyEnabled = false
			signingConfig = if (System.getenv("MDT_KEYSTORE") != null)
				signingConfigs.getByName("release") else signingConfigs.getByName("debug")
		}
	}

	compileOptions {
		sourceCompatibility = JavaVersion.VERSION_11
		targetCompatibility = JavaVersion.VERSION_11
	}

	packaging {
		jniLibs {
			useLegacyPackaging = false	// mapped from the APK, uncompressed
		}
	}
}

// the icon and the SD card image, before the build
val generateMdtFiles = tasks.register<Exec>("generateMdtFiles") {
	val res = generated.get().dir("res").asFile
	val assets = generated.get().dir("assets").asFile
	outputs.dir(generated)
	inputs.dir("${port}/../MicroDexed-touch/addon/SD")
	inputs.file("${port}/tools/android-icon.py")
	commandLine("sh", "-c",
		"python3 '${port}/tools/android-icon.py' '${res}' && " +
		"'${port}/tools/android-sdimage.sh' '${assets}/sd.img'")
}
tasks.named("preBuild") {
	dependsOn(generateMdtFiles)
}
