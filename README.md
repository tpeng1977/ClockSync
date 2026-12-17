# ClockSync · NTP 校时时钟

一个**能看见自己和标准时间差多少毫秒**的时钟：桌面端用 C++ / Qt 6，Android 端用 Kotlin 原生实现，同一套算法、同一种界面语言。

大字显示本机时间（秒以下 3 位毫秒、半号字），下面直接给出**与 NTP 的时差**，需要时可以一键把时钟拨准，或者打开「自动跟随」让它每 20 秒朝标准时间挪一点。

<p align="center">
  <img src="docs/icon.png" width="120" alt="ClockSync icon">
</p>

| Windows / Linux 桌面（中文） | Windows / Linux 桌面（English） |
| --- | --- |
| <img src="docs/desktop-zh.png" width="380"> | <img src="docs/desktop-en.png" width="380"> |

| Android（English，默认） | Android（中文） | 对齐确认弹窗 |
| --- | --- | --- |
| <img src="docs/android-en.png" width="230"> | <img src="docs/android-zh.png" width="230"> | <img src="docs/android-dialog.png" width="230"> |

---

## 目录

- [功能一览](#功能一览)
- [仓库结构](#仓库结构)
- [桌面端构建（Windows / Linux）](#桌面端构建windows--linux)
- [Android 端构建](#android-端构建)
- [使用说明](#使用说明)
- [原理](#原理)
- [三个平台「改时间」的差别](#三个平台改时间的差别)
- [常见问题](#常见问题)
- [已知限制](#已知限制)
- [许可](#许可)

## 功能一览

| 能力 | 桌面端（Windows / Linux） | Android |
| --- | --- | --- |
| 大字号时钟 + 3 位毫秒（毫秒半号字） | ✅ | ✅ |
| 与 NTP 的时差（毫秒 + 偏快/偏慢 + 颜色分级） | ✅ | ✅ |
| NTP 校准时间（本机时间 + 时差） | ✅ | ✅ |
| 多服务器、按顺序故障转移（单台 1.5 s 超时） | ✅ | ✅ |
| 强行对齐（step，一步到位，先弹窗确认） | ✅ 改系统时钟 | ✅ 改显示补偿量 |
| 自动跟随（每 20 s，死区 5 ms，单次 ≤ 3 ms） | ✅ 改系统时钟 | ✅ 改显示补偿量 |
| 跟随记录（最近 5 条，含每次实际调整量） | ✅ | ✅ |
| 三栏小字：时区 / 系统时钟 / 显示时间 | ✅ | ✅ |
| 中英双语切换 | ✅ 默认中文 | ✅ 默认英文 |
| 服务器列表可在界面里改、持久化 | ✅ QSettings | ✅ SharedPreferences |
| 图标 | 多尺寸 ICO + qrc | 自适应图标 + 传统 mipmap |

设计上有一条硬规则：**默认只测量，绝不动时钟**。拨钟要么你点「强行同步时钟」并确认，要么你主动勾选「自动跟随」。启动时会测一次，之后没有定时自动测量。

### 已验证的环境

| 平台 | 系统 / 工具链 | 结果 |
| --- | --- | --- |
| 桌面 | Windows 11 + MSYS2 UCRT64 + Qt 6.11 + Ninja | 编译、运行、NTP 测量、中英切换均通过 |
| 桌面 | Ubuntu 22.04 + Qt 6.2.4（系统包）+ GCC 11 | 编译、运行、NTP 测量通过，装 `sudo` 后可拨钟 |
| Android | 模拟器 API 34（x86_64）+ AGP 8.5.2 / Gradle 8.7 | 安装、测量、补偿、跟随记录、双语均通过 |

Qt 6.2 是最低要求（用到的 `QTimeZone`、`QNetworkDatagram` 等在 6.2 已稳定），更高版本同样可用。

## 仓库结构

```
ClockSync/
├── desktop/                  # C++ / Qt 6 桌面端（Windows + Linux 同一份代码）
│   ├── CMakeLists.txt
│   ├── main.cpp              # 入口：Fusion 风格、窗口图标
│   ├── mainwindow.h/.cpp     # 界面、10 ms 刷新、时差展示、拨钟确认流程
│   ├── ntpclient.h/.cpp      # 极简 SNTP 客户端（UDP 123）
│   ├── timesetter.h/.cpp     # 拨系统时钟：Windows SetSystemTime / Linux clock_settime
│   ├── lang.h/.cpp           # 中英文案对照表、本地化日期
│   ├── app.ico / app.rc      # exe 内嵌图标（Windows）
│   ├── app_icon.png / resources.qrc   # 运行时窗口图标
│   └── linux/clocksync.desktop        # Linux 桌面入口
├── android/                  # Kotlin 原生 App（Gradle 8.7 / AGP 8.5 / SDK 34）
│   └── app/src/main/
│       ├── java/com/tpeng/clocksync/MainActivity.kt   # 界面与补偿逻辑
│       ├── java/com/tpeng/clocksync/NtpClient.kt      # SNTP 客户端
│       └── res/…             # 布局、双语文案、自适应图标
├── docs/                     # 截图
├── LICENSE
└── README.md
```

## 桌面端构建（Windows / Linux）

依赖：CMake ≥ 3.16、C++17 编译器、Qt 6（Widgets + Network，6.2 以上均可）。

### Windows

**方式一：MSYS2 / MinGW（本项目一直在用，已验证）**

```powershell
# 安装依赖（已装过可跳过）
pacman -S --needed mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,qt6-base}

$env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH
cd desktop
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
      -DCMAKE_CXX_COMPILER=g++ -DCMAKE_PREFIX_PATH=C:/msys64/ucrt64
cmake --build build
.\build\NtpClock.exe
```

**方式二：Qt 官方安装包（MSVC 套件）**

```powershell
cd desktop
cmake -S . -B build -DCMAKE_PREFIX_PATH="C:/Qt/6.8.0/msvc2022_64"
cmake --build build --config Release
windeployqt --release build\NtpClock.exe    # 拷到别的机器时带上运行库
```

也可以直接用 Qt Creator 打开 `desktop/CMakeLists.txt`。

> 图标由 `app.rc` + `app.ico` 交给 `windres` 编进 exe，CMake 里已 `enable_language(RC)`；如果用 Visual Studio 生成器，同样有效。

### Linux

```bash
# Debian / Ubuntu
sudo apt install build-essential cmake qt6-base-dev

# Fedora
sudo dnf install gcc-c++ cmake qt6-qtbase-devel

# Arch
sudo pacman -S base-devel cmake qt6-base

cd desktop
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/NtpClock
```

装到系统里（可选）：

```bash
sudo cmake --install build      # 二进制 → /usr/local/bin，外加 .desktop 与图标
```

Wayland / X11 都能跑（走 Qt 默认平台插件）；无显示环境下可用 `QT_QPA_PLATFORM=offscreen ./build/NtpClock` 做冒烟测试。

代码和 Windows 端完全共用，界面也一致，只有拨钟那一步换成 `clock_settime(CLOCK_REALTIME)`。已在 Ubuntu 22.04 + Qt 6.2.4 上实测：编译通过、界面正常、NTP 时差能测到毫秒（实测 −0.7 ms / RTT 20.5 ms）。首次在某个发行版上跑如果发现三栏小字挤在一起，那是默认字体行高差异，窗口高度已按内容自适应，重编译即可。

要让「强行同步时钟」和「自动跟随」真正生效，需要系统时间权限，二选一：

```bash
sudo ./build/NtpClock                     # 直接用 root 跑
sudo setcap cap_sys_time+ep ./build/NtpClock   # 或只授予这一项能力，之后普通用户也能跑
```

没有权限时程序不会去碰时钟，只会在按钮上给出提示；「立即测量」任何权限都能用。

## Android 端构建

依赖：JDK 17、Android SDK（platform 34、build-tools 34.0.0）。工程带 Gradle Wrapper，不需要预装 Gradle。

```bash
cd android
echo "sdk.dir=/path/to/Android/Sdk" > local.properties     # Windows 例：sdk.dir=C\:\\Users\\you\\AppData\\Local\\Android\\Sdk
./gradlew assembleDebug                                     # 产物 app/build/outputs/apk/debug/ClockSync-1.0-debug.apk
./gradlew installDebug                                      # 直接装到已连接的设备
```

也可以用 Android Studio 打开 `android/` 目录。最低支持 Android 5.0（API 21），targetSdk 34，只申请 `INTERNET` 一项权限（不需要位置、存储、设备信息）。工程刻意不依赖 AndroidX（`android.useAndroidX=false`），debug 包约 950 KB，release 包约 750 KB。

### 发布签名

`assembleDebug` 出来的包带的是 Android 调试证书，只能自己装，不能上架。要出可发布的包，先做一次自己的密钥（**下面两个文件都要备份，丢了就无法覆盖升级已安装的 App**）：

```bash
keytool -genkeypair -v -keystore ~/.clocksync/clocksync-release.jks \
        -storetype PKCS12 -alias clocksync -keyalg RSA -keysize 4096 -validity 10000 \
        -dname "CN=Your Name, O=ClockSync, C=CN"
```

然后在 `android/` 下新建 `keystore.properties`（已列进 `.gitignore`，永远不会被提交）：

```properties
storeFile=/home/you/.clocksync/clocksync-release.jks
storePassword=你的密码
keyAlias=clocksync
keyPassword=你的密码
```

```bash
cd android
./gradlew assembleRelease      # 产物 app/build/outputs/apk/release/ClockSync-1.0-release.apk
./gradlew installRelease

# 核对签名确实生效
apksigner verify --print-certs app/build/outputs/apk/release/ClockSync-1.0-release.apk
```

没有 `keystore.properties` 时 `assembleRelease` 仍可跑，只产出未签名的 `app-release-unsigned.apk`，方便 CI 里先编译再离线签名。Windows 上 `storeFile` 写绝对路径时用正斜杠，如 `C:/Users/you/.clocksync/clocksync-release.jks`。

## 使用说明

界面从上到下就五层，每层只说一件事：

1. **日期行**：`2026年12月17日 星期四` + 时区（桌面端显示 `UTC+08:00 中国标准时间`，Android 显示 `UTC+08:00`）；右上角是语言开关（中文界面显示 `EN`，英文界面显示 `中文`）。
2. **大时钟**：`HH:mm:ss` + 三位毫秒，毫秒用一半字号。
3. **时差结论**：`与 NTP 时差 +5.3 ms 本机偏慢`，绿（< 1 ms / ≤ 20 ms）→ 琥珀（≤ 100 ms）→ 红（更大）；下面一行 `NTP 校准时间`＝本机时间 + 时差。
4. **小字明细**：三栏 `时区 / 系统时钟 / 显示时间`，再一行状态 `服务器 · 往返时延 · 测量时刻 · 距离下次跟随的秒数`。
5. **记录与操作**：自动跟随记录（最近 5 条）、服务器列表、`自动跟随` 开关、`强行同步时钟` / `立即测量` 两个按钮。

### 三个按钮/开关分别做什么

| 操作 | 触发方式 | 步长 / 阈值 | 要不要确认 |
| --- | --- | --- | --- |
| 立即测量 | 点一次测一次 | 不动时钟 | 不需要 |
| 强行同步时钟 | 手动按钮 | 一次到位，残余误差 ≈ ±RTT/2 | 弹窗确认才执行 |
| 自动跟随 | 勾选后每 20 秒 | 差 ≤ 5 ms 不动；超过则单次挪 ≤ 3 ms | 勾选即授权，不弹窗 |

自动跟随的每一次实际调整都会写进记录，格式：

```
12:52:41   偏快 7.0 ms  →  -5.0 ms   剩 2.0
```

意思是：本机比标准时间快 7.0 ms，这次把时间往回挪 5.0 ms（达到单次上限），挪完预计还剩 2.0 ms 偏差。容差内没动的情况不记录，避免刷屏。

### 几个使用建议

- **偏差几百毫秒时先用「强行同步时钟」**。3 ms / 20 s 的收敛速度，300 ms 要半小时以上才追平，中间一直处于偏慢状态。
- **5 ms 死区 + 3 ms 步长会在死区边缘小幅来回**：差 6 ms 挪 3 ms 剩 3 ms 进死区停下，下次漂到 6 ms 再挪一次。稳定后表现为 ±3 ms 的周期跳动，是设计使然。想更稳可以把 `kFollowDeadbandMs` 调到 10 以上。
- **跟随精度受往返时延限制**：测量本身有 ±RTT/2 的不确定度，国内服务器 30~60 ms 对应 ±15~30 ms，所以别指望压到 1 ms 以内。
- **Android 没有 root**，所以那里的「对齐」改的是**本程序显示用的补偿量**，系统时钟、闹钟、其它 App 不受影响；长按「补偿偏移」可清零。

### 服务器列表

默认 `ntp.aliyun.com, ntp.tencent.com, ntp.ntsc.ac.cn, time.windows.com, cn.pool.ntp.org`（桌面端还多一个 `pool.ntp.org`）。逗号/空格/分号分隔，按顺序尝试，单台 1.5 s 超时就换下一台。桌面端改服务器那一行，Android 端点那一行文字，保存后立即生效。

## 原理

### 时差怎么算

| 符号 | 含义 | 来源 |
| --- | --- | --- |
| T1 | 本机发出请求 | 系统时钟 |
| T2 | 服务器收到 | 应答报文 receive timestamp（字节 32..39） |
| T3 | 服务器发出 | 应答报文 transmit timestamp（字节 40..47） |
| T4 | 本机收到应答 | T1 + 单调时钟测得的往返耗时 |

\[
\text{offset} = \frac{(T_2 - T_1) + (T_3 - T_4)}{2}, \qquad
\text{delay} = (T_4 - T_1) - (T_3 - T_2)
\]

- `offset > 0` 表示本机比标准时间**慢**，界面显示「本机偏慢」；
- 精度上限约为 `delay / 2`（假设来回路径对称），所以界面把往返时延一并给出来；
- 报文是 48 字节标准 SNTP：请求把 64 位随机数以 transmit 时间戳发出去，服务器回显到 originate 字段，只有回显匹配才认这条应答，可过滤迟到的旧包；
- 还会校验 mode（4/5）、stratum（0 是 Kiss-o'-Death）、leap 指示（3 表示服务器自己没同步）；
- `T4 - T1` 用单调时钟（`QElapsedTimer` / `System.nanoTime`）测，系统时钟只取 `T1` 一个点，避免 Windows 15.6 ms 时间戳粒度把结果算毛。

### 各 NTP 服务器之间差多少

同一分钟内从本机测四台：

| 服务器 | 测得的偏移 |
| --- | --- |
| ntp.aliyun.com | +345.2 / +346.6 / +348.0 ms |
| time.windows.com | +345.3 / +328.6 / +334.7 ms |
| cn.pool.ntp.org | +328.7 / +331.7 / +330.1 ms |
| ntp.tencent.com | 三次都超时 |

服务器互差 1~15 ms，这个量级主要来自「你到各服务器的单程时延不对称 + 本机取时粒度」，不是服务器时钟差这么多：可信的公共 NTP 服务器自身与 UTC 通常只差几毫秒，国内几台之间往往在 1~2 ms 内。

### 为什么有时时差会到几百毫秒

同一台机器实测：`w32tm /query /status` 显示上次同步于 08:14:59、来源 `time.windows.com`、**根散布 8.14 s、根延迟 116 ms**——这种质量的源没法用于精细校准。两个原因叠加：

1. 上一次同步拿到的源质量太差，w32time 自己也不再信任它，只能让时钟自由运行；
2. 笔记本晶振有几十 ppm 漂移，跑几十分钟就能积累几十到几百毫秒。

所以才需要「强行同步」这种直接对齐的手段。

## 三个平台「改时间」的差别

| | Windows | Linux | Android |
| --- | --- | --- | --- |
| 接口 | `SetSystemTime` | `clock_settime(CLOCK_REALTIME)` | 无（未 root 改不了） |
| 行为 | step，瞬间跳变 | step，瞬间跳变 | 只改显示用的补偿量 |
| 权限 | 管理员令牌 + `SeSystemtimePrivilege` | root 或 `CAP_SYS_TIME` | 不需要 |
| 代码位置 | `desktop/timesetter.cpp` 的 `Q_OS_WIN` 分支 | 同文件 `Q_OS_LINUX` 分支 | `MainActivity.kt` 的 `offsetMs` |

`TimeSetter::isElevated()` 在 Linux 上除了 `geteuid() == 0`，还会读 `/proc/self/status` 的 `CapEff` 检查第 25 位（CAP_SYS_TIME），所以用 `setcap` 授过权的普通用户也会被正确识别。

与 Windows 自带的 w32time 相比：

| | w32time | 本程序的「强行同步时钟」 |
| --- | --- | --- |
| 方式 | 缓慢调节速率（slew） | 直接跳变（step） |
| 见效 | 几分钟到几十分钟 | 立即 |
| 精度 | 取决于源质量与调节速率 | 约等于测量精度，即 ±往返时延/2 |

## 常见问题

**Q：显示「所有 NTP 服务器均未应答」？**
A：UDP 123 出站被防火墙/公司网络挡了。换个网络，或在服务器列表里换成能通的地址；也可先用 `w32tm /stripchart /computer:ntp.aliyun.com`（Windows）、`chronyc sources`（Linux）验证。

**Q：点了「强行同步时钟」但时间没变？**
A：看状态行。Windows 需要「以管理员身份运行」；Linux 需要 `sudo` 或 `setcap cap_sys_time+ep`。程序不会偷偷去改，没权限时只提示。

**Q：Android 上为什么改不了系统时间？**
A：从 Android 8 起，未 root 的 App 无法 `settimeofday`。所以这里记一个补偿量，只影响本程序画出来的时钟。

**Q：毫秒数会跳号？**
A：界面刷新是 10 ms 定时器（Android 20 ms），不是硬实时；显示值始终取自系统时钟，不会累积误差，偶尔跳过某个毫秒值是正常的。

**Q：`QDateTime::toString("...zz")` 为什么不用？**
A：在 Qt 6 + 中文 locale 下 `zz` 会输出三位毫秒而不是两位百分秒，所以时间串都是一位一位手工拼的（`formatMillis()`）。

## 已知限制

- 桌面的「硬件时钟」一栏取的是系统时钟的 UTC 值——用户态读不到 CMOS RTC，所以它和系统时间同源，不是独立的第三个时钟。
- 自动跟随的精度被往返时延锁死（±RTT/2），RTT 300 ms 时连 20 ms 级的判断都不可靠。
- Android 端只在前台工作：切到后台系统会停掉计时器，回来重新计时；没有做常驻服务。
- 补偿量以 `System.currentTimeMillis()` 为基准，系统时间被网络重新校准时，显示时间会跟着跳一下，下一次测量重新收敛。

## 许可

MIT，见 [LICENSE](LICENSE)。

---

## English summary

**ClockSync** is a clock that shows *how far it is from standard time*, in milliseconds.

- **Desktop (C++ / Qt 6, Windows + Linux)** — big `HH:mm:ss.mmm` display (milliseconds at half size), live NTP offset with colour grading, multi-server failover, "Measure now", "Force sync" (step the system clock after confirmation), and "Auto-follow" (every 20 s, ±5 ms dead band, max 3 ms per step). Bilingual UI (Chinese default, switchable to English). Stepping the clock needs Administrator on Windows, `root` / `CAP_SYS_TIME` on Linux.
- **Android (Kotlin)** — same algorithms and layout, but since a non-root app cannot change the system clock it keeps an *offset* and renders `system time + offset`. Long-press the offset to clear it. English by default, switchable to Chinese.

Build: `cd desktop && cmake -S . -B build && cmake --build build` (needs Qt 6 Widgets + Network), `cd android && ./gradlew assembleDebug` (JDK 17, SDK 34).

NTP offset is computed from the standard four timestamps: `offset = ((T2-T1) + (T3-T4)) / 2`, with sub-millisecond round-trip measured on a monotonic clock. Licensed under MIT.
