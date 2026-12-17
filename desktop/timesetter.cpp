#include "timesetter.h"
#include "lang.h"

#include <QtGlobal>

// ---------------------------------------------------------------------------
// Windows：SetSystemTime（step，一步到位）
// Linux / macOS：clock_settime(CLOCK_REALTIME, ...)
// 两者都要求提权：Windows 是管理员令牌 + SeSystemtimePrivilege，
// Linux 是 root 或进程带有 CAP_SYS_TIME 能力。
// ---------------------------------------------------------------------------

#ifdef Q_OS_WIN

#include <windows.h>

namespace {

QString systemMessage(DWORD code)
{
    wchar_t *buffer = nullptr;
    const DWORD len = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM
                                         | FORMAT_MESSAGE_IGNORE_INSERTS,
                                     nullptr, code, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                                     reinterpret_cast<wchar_t *>(&buffer), 0, nullptr);
    QString text = len ? QString::fromWCharArray(buffer, int(len)).trimmed()
                       : QStringLiteral("未知错误");
    if (buffer)
        LocalFree(buffer);
    return QStringLiteral("%1 (0x%2)").arg(text).arg(code, 0, 16);
}

// 权限不足的几个错误码统一翻译成一句人话
QString privilegeHint(DWORD code)
{
    if (code == ERROR_PRIVILEGE_NOT_HELD || code == ERROR_NOT_ALL_ASSIGNED
        || code == ERROR_ACCESS_DENIED)
        return L("需要以管理员身份运行才能修改系统时钟");
    return systemMessage(code);
}

// 打开指定特权：管理员令牌里的特权默认是关闭的，用之前必须显式启用
bool enablePrivilege(LPCWSTR name, DWORD *errorCode)
{
    *errorCode = ERROR_SUCCESS;

    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token)) {
        *errorCode = GetLastError();
        return false;
    }

    LUID luid{};
    if (!LookupPrivilegeValueW(nullptr, name, &luid)) {
        *errorCode = GetLastError();
        CloseHandle(token);
        return false;
    }

    TOKEN_PRIVILEGES tp{};
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Luid = luid;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

    SetLastError(ERROR_SUCCESS);
    const BOOL ok = AdjustTokenPrivileges(token, FALSE, &tp, sizeof(tp), nullptr, nullptr);
    const DWORD err = GetLastError();
    CloseHandle(token);

    if (!ok) {
        *errorCode = err;
        return false;
    }
    if (err == ERROR_NOT_ALL_ASSIGNED) {   // 调用成功但令牌里没有这项特权
        *errorCode = ERROR_PRIVILEGE_NOT_HELD;
        return false;
    }
    return true;
}

} // namespace

namespace TimeSetter {

bool isElevated()
{
    HANDLE token = nullptr;
    bool elevated = false;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        TOKEN_ELEVATION info{};
        DWORD size = sizeof(info);
        if (GetTokenInformation(token, TokenElevation, &info, size, &size))
            elevated = info.TokenIsElevated != 0;
        CloseHandle(token);
    }
    return elevated;
}

bool setSystemUtc(const QDateTime &utc, QString *error)
{
    DWORD code = ERROR_SUCCESS;
    if (!enablePrivilege(SE_SYSTEMTIME_NAME, &code)) {
        if (error)
            *error = privilegeHint(code);
        return false;
    }

    const QDateTime u = utc.toUTC();
    const QDate d = u.date();
    const QTime t = u.time();

    SYSTEMTIME st{};
    st.wYear = WORD(d.year());
    st.wMonth = WORD(d.month());
    st.wDay = WORD(d.day());
    st.wDayOfWeek = WORD(d.dayOfWeek() % 7);   // Qt: 周一=1…周日=7；Win32: 周日=0
    st.wHour = WORD(t.hour());
    st.wMinute = WORD(t.minute());
    st.wSecond = WORD(t.second());
    st.wMilliseconds = WORD(t.msec());

    if (!SetSystemTime(&st)) {
        if (error)
            *error = privilegeHint(GetLastError());
        return false;
    }
    return true;
}

} // namespace TimeSetter

#elif defined(Q_OS_LINUX) || defined(Q_OS_MACOS)

#include <cerrno>
#include <cstring>
#include <ctime>
#include <unistd.h>

#ifdef Q_OS_LINUX
#include <fstream>
#include <string>
#endif

namespace {

#ifdef Q_OS_LINUX
// /proc/self/status 的 CapEff 里第 25 位是 CAP_SYS_TIME：除了 sudo/root，
// 用 `sudo setcap cap_sys_time+ep ./NtpClock` 也能改时钟，所以认真查一下这项能力。
bool hasSysTimeCap()
{
    std::ifstream status("/proc/self/status");
    std::string line;
    while (std::getline(status, line)) {
        if (line.rfind("CapEff:", 0) != 0)
            continue;
        const std::string hex = line.substr(7);
        try {
            const unsigned long long caps = std::stoull(hex, nullptr, 16);
            return (caps & (1ULL << 25)) != 0;   // CAP_SYS_TIME = 25
        } catch (...) {
            return false;
        }
    }
    return false;
}
#endif

} // namespace

namespace TimeSetter {

bool isElevated()
{
    if (geteuid() == 0)
        return true;
#ifdef Q_OS_LINUX
    return hasSysTimeCap();
#else
    return false;
#endif
}

bool setSystemUtc(const QDateTime &utc, QString *error)
{
    const QDateTime u = utc.toUTC();

    timespec ts{};
    ts.tv_sec = static_cast<time_t>(u.toSecsSinceEpoch());
    ts.tv_nsec = static_cast<long>(u.time().msec()) * 1000000L;

    if (::clock_settime(CLOCK_REALTIME, &ts) != 0) {
        const int err = errno;
        if (error) {
            if (err == EPERM)
                *error = L("需要 root 权限（或 CAP_SYS_TIME 能力）才能修改系统时钟");
            else
                *error = QStringLiteral("%1 (errno %2)")
                                 .arg(QString::fromLocal8Bit(std::strerror(err)))
                                 .arg(err);
        }
        return false;
    }
    return true;
}

} // namespace TimeSetter

#else

namespace TimeSetter {

bool isElevated()
{
    return false;
}

bool setSystemUtc(const QDateTime &, QString *error)
{
    if (error)
        *error = L("当前平台未实现系统时间修改");
    return false;
}

} // namespace TimeSetter

#endif
