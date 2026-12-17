import java.util.Properties

plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

// 发布签名的密钥信息放在 android/keystore.properties（已在 .gitignore 里，绝不入库）
val keystorePropsFile = rootProject.file("keystore.properties")
val keystoreProps = Properties()
if (keystorePropsFile.exists()) {
    keystorePropsFile.inputStream().use { stream -> keystoreProps.load(stream) }
}
val hasReleaseKey = keystorePropsFile.exists()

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

    signingConfigs {
        if (hasReleaseKey) {
            create("release") {
                storeFile = rootProject.file(keystoreProps.getProperty("storeFile"))
                storePassword = keystoreProps.getProperty("storePassword")
                keyAlias = keystoreProps.getProperty("keyAlias")
                keyPassword = keystoreProps.getProperty("keyPassword")
            }
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"))
            // 没有 keystore.properties 时退回未签名产物（app-release-unsigned.apk）
            signingConfig = if (hasReleaseKey) signingConfigs.getByName("release") else null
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
