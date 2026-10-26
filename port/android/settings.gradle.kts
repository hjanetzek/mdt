// The Gradle build of MicroDexed-touch for Android: for Android Studio (open
// port/android). It wraps the same sources as tools/android-build.sh: the
// native code is built by CMake (CMakeLists.txt), see build.gradle.kts.
pluginManagement {
	repositories {
		google()
		mavenCentral()
		gradlePluginPortal()
	}
}

dependencyResolutionManagement {
	repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
	repositories {
		google()
		mavenCentral()
	}
}

rootProject.name = "MicroDexed-touch"
