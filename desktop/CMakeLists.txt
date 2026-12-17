cmake_minimum_required(VERSION 3.16)

project(NtpClock LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network)

qt_add_executable(NtpClock WIN32
    main.cpp
    mainwindow.h
    mainwindow.cpp
    ntpclient.h
    ntpclient.cpp
    timesetter.h
    timesetter.cpp
    lang.h
    lang.cpp
    resources.qrc
)

# exe 自身的图标（资源管理器/任务栏看到的那个）
if(WIN32)
    enable_language(RC)
    target_sources(NtpClock PRIVATE app.rc)
endif()

target_link_libraries(NtpClock PRIVATE Qt6::Widgets Qt6::Network)

# 修改系统时间用到 SetSystemTime / AdjustTokenPrivileges
if(WIN32)
    target_link_libraries(NtpClock PRIVATE advapi32 user32)
endif()

# MinGW 下把 libstdc++/libgcc 静态链接，方便单独拷走 exe
if(MINGW)
    target_link_options(NtpClock PRIVATE -static-libgcc -static-libstdc++)
endif()

# Linux：装到 /usr/local/bin，并带上 .desktop 与图标（sudo cmake --install build）
if(UNIX AND NOT APPLE)
    install(TARGETS NtpClock RUNTIME DESTINATION bin)
    install(FILES app_icon.png DESTINATION share/icons/hicolor/256x256/apps RENAME clocksync.png)
    install(FILES linux/clocksync.desktop DESTINATION share/applications)
endif()
