#include "lang.h"

#include <QDateTime>
#include <QHash>
#include <QLocale>

namespace {

Lang g_lang = Lang::Zh;

const QHash<QString, QString> &englishTable()
{
    static const QHash<QString, QString> table = [] {
        QHash<QString, QString> m;
        // —— 窗口与栏目名 ——
        m.insert(QStringLiteral("NTP 校时时钟"), QStringLiteral("NTP Clock"));
        m.insert(QStringLiteral("时区"), QStringLiteral("Time zone"));
        m.insert(QStringLiteral("硬件时钟 UTC"), QStringLiteral("HW clock UTC"));
        m.insert(QStringLiteral("显示时间 本地"), QStringLiteral("Shown (local)"));
        m.insert(QStringLiteral("自动跟随记录"), QStringLiteral("Auto-follow log"));
        m.insert(QStringLiteral("服务器"), QStringLiteral("Servers"));
        m.insert(QStringLiteral("按顺序尝试，前一个超时就换下一个；支持逗号或空格分隔"),
                 QStringLiteral("Tried in order, next one on timeout. Comma or space separated."));
        m.insert(QStringLiteral("（夏令时）"), QStringLiteral(" (DST)"));

        // —— 按钮与开关 ——
        m.insert(QStringLiteral("立即测量"), QStringLiteral("Measure now"));
        m.insert(QStringLiteral("强行同步时钟"), QStringLiteral("Force sync"));
        m.insert(QStringLiteral("测量一次后直接把系统时钟拨到标准时间（不再是缓慢调节），需要系统时间权限"),
                 QStringLiteral("Measure once, then step the system clock to standard time. Needs system-time privilege."));
        m.insert(QStringLiteral("自动跟随"), QStringLiteral("Auto-follow"));
        m.insert(QStringLiteral("每 %1 秒测量一次：误差超过 %2 ms 才微调，单次最多挪 %3 ms；需要系统时间权限"),
                 QStringLiteral("Measures every %1 s; nudges only when off by more than %2 ms, at most %3 ms per step. Needs system-time privilege."));
        m.insert(QStringLiteral("中文"), QStringLiteral("中文"));
        m.insert(QStringLiteral("EN"), QStringLiteral("EN"));

        // —— 权限提示 ——
        m.insert(QStringLiteral("需要系统时间权限"), QStringLiteral("System-time privilege required"));
        m.insert(QStringLiteral("自动跟随需要微调系统时钟，请提权后重新运行：Windows 用「以管理员身份运行」，Linux 用 sudo 或 setcap。\n\n"
                                "（「立即测量」不受影响，只测量、不改系统时间。）"),
                 QStringLiteral("Auto-follow adjusts the system clock. Restart with privilege: on Windows \"Run as administrator\", "
                                "on Linux use sudo or setcap.\n\n(\"Measure now\" is unaffected: it only measures.)"));
        m.insert(QStringLiteral("%1。\n\n直接拨系统时钟需要系统时间权限：\n"
                                "· Windows：关掉本程序，右键 NtpClock.exe →「以管理员身份运行」；\n"
                                "· Linux：用 sudo 启动，或 sudo setcap cap_sys_time+ep ./NtpClock。\n"
                                "然后回到程序点「强行同步时钟」。\n\n"
                                "「立即测量」只测量、不改系统时间，任何权限都能用。"),
                 QStringLiteral("%1.\n\nStepping the system clock needs system-time privilege:\n"
                                "· Windows: close this program, right-click NtpClock.exe → \"Run as administrator\";\n"
                                "· Linux: start it with sudo, or sudo setcap cap_sys_time+ep ./NtpClock.\n"
                                "Then press \"Force sync\" again.\n\n"
                                "\"Measure now\" only measures and needs no special rights."));
        m.insert(QStringLiteral("未拨钟：缺少系统时间权限"),
                 QStringLiteral("Clock not changed: privilege required"));

        // —— 状态与差值 ——
        m.insert(QStringLiteral("NTP 校准时间   %1"), QStringLiteral("NTP time   %1"));
        m.insert(QStringLiteral("NTP 校准时间   --:--:--.--"), QStringLiteral("NTP time   --:--:--.--"));
        m.insert(QStringLiteral("与 NTP 时差   —"), QStringLiteral("Offset from NTP   —"));
        m.insert(QStringLiteral("与 NTP 时差   %1%2 ms   %3"), QStringLiteral("Offset from NTP   %1%2 ms   %3"));
        m.insert(QStringLiteral("基本一致"), QStringLiteral("in sync"));
        m.insert(QStringLiteral("本机偏慢"), QStringLiteral("clock slow"));
        m.insert(QStringLiteral("本机偏快"), QStringLiteral("clock fast"));
        m.insert(QStringLiteral("正在测量与标准时间的时差 …"), QStringLiteral("Measuring offset from standard time …"));
        m.insert(QStringLiteral("正在为强行对齐测量时差 …"), QStringLiteral("Measuring before force sync …"));
        m.insert(QStringLiteral("正在为自动跟随测量时差 …"), QStringLiteral("Measuring for auto-follow …"));
        m.insert(QStringLiteral("正在等待 NTP 应答 …"), QStringLiteral("Waiting for NTP reply …"));
        m.insert(QStringLiteral("服务器 %1   ·   往返时延 %2 ms   ·   %3 测量"),
                 QStringLiteral("Server %1   ·   round trip %2 ms   ·   measured %3"));
        m.insert(QStringLiteral("   ·   跟随中，%1 秒后再校"),
                 QStringLiteral("   ·   following, next in %1 s"));
        m.insert(QStringLiteral("   ·   %1 秒后重新测量"),
                 QStringLiteral("   ·   re-measure in %1 s"));
        m.insert(QStringLiteral("   %1 秒后重试"), QStringLiteral("   retry in %1 s"));
        m.insert(QStringLiteral("测量失败：%1"), QStringLiteral("Measurement failed: %1"));

        // —— 自动跟随 ——
        m.insert(QStringLiteral("自动跟随：误差 %1 ms，在 %2 ms 容差内，未调整"),
                 QStringLiteral("Auto-follow: off by %1 ms, within %2 ms tolerance, no change"));
        m.insert(QStringLiteral("自动跟随已停止：%1"), QStringLiteral("Auto-follow stopped: %1"));
        m.insert(QStringLiteral("自动跟随：本机偏%1 %2 ms，本次挪 %3%4 ms，剩余约 %5 ms"),
                 QStringLiteral("Auto-follow: clock %1 by %2 ms, stepped %3%4 ms, about %5 ms left"));
        m.insert(QStringLiteral("慢"), QStringLiteral("slow"));
        m.insert(QStringLiteral("快"), QStringLiteral("fast"));
        m.insert(QStringLiteral("%1   偏%2 %3 ms  →  %4%5 ms   剩 %6"),
                 QStringLiteral("%1   %2 by %3 ms  →  %4%5 ms   left %6"));
        m.insert(QStringLiteral("暂无调整（勾选「自动跟随」后，每次微调都会列在这里）"),
                 QStringLiteral("No adjustments yet (each nudge shows up here once auto-follow is on)"));

        // —— 强行同步 ——
        m.insert(QStringLiteral("本机比标准时间%1 %2 ms"), QStringLiteral("Local clock is %1 by %2 ms"));
        m.insert(QStringLiteral("%1。\n"
                                "往返时延 %2 ms，因此测量精度（也就是能对齐到的最小差距）约为 ±%3 ms。\n\n"
                                "确认后会把系统时钟直接跳到 %4，不再像 Windows 那样缓慢调节。\n"
                                "时钟会瞬间跳变，正在计时或录制的程序可能受影响。"),
                 QStringLiteral("%1.\n"
                                "Round-trip delay %2 ms, so the measurement accuracy (the smallest gap we can align to) is about ±%3 ms.\n\n"
                                "The system clock will jump straight to %4 instead of being slewed slowly like Windows does.\n"
                                "Time jumps instantly; apps that are timing or recording may be affected."));
        m.insert(QStringLiteral("确认强行对齐"), QStringLiteral("Confirm force sync"));
        m.insert(QStringLiteral("对齐到标准时间"), QStringLiteral("Align to standard time"));
        m.insert(QStringLiteral("取消"), QStringLiteral("Cancel"));
        m.insert(QStringLiteral("已取消强行对齐，系统时钟未改动"),
                 QStringLiteral("Force sync cancelled, clock untouched"));
        m.insert(QStringLiteral("系统时钟已强行对齐：%1 UTC，本次修正 %2%3 ms"),
                 QStringLiteral("System clock aligned: %1 UTC, corrected %2%3 ms"));
        m.insert(QStringLiteral("拨钟失败：%1"), QStringLiteral("Clock change failed: %1"));

        // —— 底层错误 ——
        m.insert(QStringLiteral("未知错误"), QStringLiteral("unknown error"));
        m.insert(QStringLiteral("需要以管理员身份运行才能修改系统时钟"),
                 QStringLiteral("Running as administrator is required to change the system clock"));
        m.insert(QStringLiteral("需要 root 权限（或 CAP_SYS_TIME 能力）才能修改系统时钟"),
                 QStringLiteral("Root (or the CAP_SYS_TIME capability) is required to change the system clock"));
        m.insert(QStringLiteral("当前平台未实现系统时间修改"),
                 QStringLiteral("Changing system time is not implemented on this platform"));
        m.insert(QStringLiteral("没有可用的 NTP 服务器"), QStringLiteral("No NTP servers available"));
        m.insert(QStringLiteral("所有 NTP 服务器均未应答，请检查网络或防火墙"),
                 QStringLiteral("No NTP server replied, check the network or firewall"));
        return m;
    }();
    return table;
}

} // namespace

Lang currentLang()
{
    return g_lang;
}

void setCurrentLang(Lang lang)
{
    g_lang = lang;
}

QString L(const char *zh)
{
    const QString key = QString::fromUtf8(zh);
    if (g_lang == Lang::Zh)
        return key;
    return englishTable().value(key, key);
}

QString localizedDate(const QDateTime &dt)
{
    if (g_lang == Lang::Zh) {
        static const QLocale cn(QLocale::Chinese, QLocale::China);
        return cn.toString(dt, QStringLiteral("yyyy 年 M 月 d 日   dddd"));
    }
    static const QLocale en(QLocale::English, QLocale::UnitedStates);
    return en.toString(dt, QStringLiteral("dddd, MMMM d, yyyy"));
}
