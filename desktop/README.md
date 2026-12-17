# 桌面端（C++ / Qt 6，Windows + Linux）

同一份代码，两个平台只差 `timesetter.cpp` 里的一段：Windows 用 `SetSystemTime`，Linux 用 `clock_settime(CLOCK_REALTIME)`。

完整的构建、使用、原理说明见[根目录 README](../README.md)。这里只列常用命令。

## 构建

Windows（MSYS2 UCRT64）：

```powershell
$env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
      -DCMAKE_CXX_COMPILER=g++ -DCMAKE_PREFIX_PATH=C:/msys64/ucrt64
cmake --build build
```

Linux：

```bash
sudo apt install build-essential cmake qt6-base-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/NtpClock
```

## 拨时钟需要权限

| 平台 | 提权方式 |
| --- | --- |
| Windows | 右键 `NtpClock.exe` →「以管理员身份运行」 |
| Linux | `sudo ./build/NtpClock`，或 `sudo setcap cap_sys_time+ep ./build/NtpClock` |

没有权限时程序只测量、不碰时钟，并给出提示。

## 源码分工

| 文件 | 作用 |
| --- | --- |
| `main.cpp` | 入口：Fusion 风格、应用/窗口图标 |
| `mainwindow.h/.cpp` | 界面、10 ms 刷新、时差展示、强行对齐确认流程、自动跟随 |
| `ntpclient.h/.cpp` | 极简 SNTP 客户端（UDP 123，多服务器轮询，四时间戳算时差） |
| `timesetter.h/.cpp` | 拨系统时钟（Windows / Linux 双实现） |
| `lang.h/.cpp` | 中英文案对照表、本地化长日期 |
| `app.ico` / `app.rc` | exe 内嵌图标（windres） |
| `app_icon.png` / `resources.qrc` | 运行时窗口图标 |
| `linux/clocksync.desktop` | Linux 桌面入口（配 `cmake --install` 使用） |
