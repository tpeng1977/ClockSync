#ifndef TIMESETTER_H
#define TIMESETTER_H

#include <QDateTime>
#include <QString>

// 直接把系统时钟「拨到」指定 UTC 时刻（step，而不是像 w32time 那样缓慢调节）。
// Windows 下需要管理员权限（SeSystemtimePrivilege）；非 Windows 平台仅做占位。
namespace TimeSetter {

// 当前进程是否以管理员身份运行
bool isElevated();

// 设置系统时钟。成功返回 true；失败时 error 里是原因。
bool setSystemUtc(const QDateTime &utc, QString *error = nullptr);

} // namespace TimeSetter

#endif // TIMESETTER_H
