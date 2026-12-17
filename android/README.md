# Android 端（Kotlin，无第三方依赖）

和桌面版同一套思路，但手机没有 root，改不了系统时间，于是改成**记一个补偿偏移量**：
界面上的时钟 = 本机系统时间 + 偏移量。偏移量存在 SharedPreferences，重启仍在。

完整说明见[根目录 README](../README.md)。这里只列常用命令与 Android 特有参数。

## 构建

```bash
echo "sdk.dir=/path/to/Android/Sdk" > local.properties
./gradlew assembleDebug      # 产物 app/build/outputs/apk/debug/ClockSync-1.0-debug.apk
./gradlew assembleRelease    # 发布包 app/build/outputs/apk/release/ClockSync-1.0-release.apk（需 keystore.properties）
./gradlew installDebug       # 装到已连接设备
```

JDK 17 + Android SDK（platform 34 / build-tools 34.0.0）。最低 Android 5.0，targetSdk 34，只申请网络权限。

包名 com.tpeng.clocksync，应用名 ClockSync（中英文都是这个名字），产物文件名为 ClockSync-<版本>-<变体>.apk，和项目同名。ssembleRelease 使用 ndroid/keystore.properties 里的私钥签名，该文件已被 .gitignore 排除，详见根 README「发布签名」。
工程刻意不依赖 AndroidX（`android.useAndroidX=false`），APK 只有几百 KB。

## 参数

```kotlin
FOLLOW_SECONDS = 20       // 自动跟随时每 20 秒测一次
FOLLOW_DEADBAND_MS = 5.0  // 与当前补偿相差 ≤5 ms 不动
FOLLOW_MAX_STEP_MS = 3.0  // 单次最多改 3 ms
LOG_LINES = 5             // 记录保留条数
```

## 界面元素

| 区域 | 内容 |
| --- | --- |
| 日期行 | 日期 + 时区（如 `UTC+08:00`），右上角语言开关 |
| 大字 | 补偿后的时间，`HH:mm:ss` + 三位毫秒（毫秒半号字） |
| 与 NTP 时差 | 最近一次测得的差值（绿 ≤20 ms、琥珀 ≤100 ms、红更大）+ 偏快/偏慢 + 校准时刻 |
| 三栏小字 | 系统时间（未补偿）/ 补偿偏移（当前值）/ 显示时间（已补偿） |
| 状态行 | 服务器、往返时延、测量时刻、倒计时、本次跟随调整量 |
| 记录 | 最近 5 条补偿改动，最新在上（按类型+数值存储，切换语言会跟着重绘） |

## 自动跟随在手机上做了什么

1. 测出本机相对标准时间的偏差 `target`；
2. 与当前补偿 `offset` 比较，差 ≤5 ms 什么都不做，状态行显示「容差内未调整」；
3. 超过 5 ms 就把 `offset` 朝 `target` 挪一小步，单次不超过 3 ms，并记一条：
   `06:26:36  偏快 40.6 ms  →  -3.0 ms   剩 37.6`

这是一个逐步逼近的过程，40 ms 的偏差按每 20 秒 3 ms 走，四分多钟才收敛。想一步到位点「强制对齐」（先测一次，弹窗确认后把 `offset` 直接设为实测值）。

其它：首次测量自动采用；长按「补偿偏移」清零；点服务器那一行可改列表；只在前台工作。

## 图标

`res/mipmap-*` 是传统图标（48/72/96/144/192），`mipmap-anydpi-v26/ic_launcher.xml` 是自适应图标：
纯色底 `#0B0F14` + 透明前景（图形占 62%，留足系统裁切的安全区），圆形/方形/圆角遮罩下都不会被切到。
