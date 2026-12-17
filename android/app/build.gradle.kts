plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

android {
    namespace = "com.tpeng.clocksync"
    compileSdk = 34

    defaultConfig {
        applicationId = "com.tpeng.clocksync"
        minSdk = 21
        targetSdk = 34
        versionCode = 1
        versionName = "1.0"
        // 输出文件名与项目名一致：ClockSync-1.0-debug.apk / ClockSync-1.0-release.apk
        setProperty("archivesBaseName", "ClockSync-$versionName")
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"))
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
