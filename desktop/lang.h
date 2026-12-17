#ifndef LANG_H
#define LANG_H

#include <QDateTime>
#include <QString>

enum class Lang { Zh, En };

Lang currentLang();
void setCurrentLang(Lang lang);

// 取界面文案：zh 传中文原文，按当前语言返回中/英
QString L(const char *zh);

// 日期一行的本地化格式
QString localizedDate(const QDateTime &dt);

#endif // LANG_H
