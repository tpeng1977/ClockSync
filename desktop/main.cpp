#include "mainwindow.h"

#include <QApplication>
#include <QIcon>
#include <QStyleFactory>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("NtpClock"));
    QApplication::setApplicationDisplayName(QStringLiteral("NTP 校时时钟"));
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/app_icon.png")));   // 任务栏/窗口图标

    MainWindow window;
    window.show();

    return app.exec();
}
