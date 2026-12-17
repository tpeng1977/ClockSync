#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QDateTime>
#include <QMainWindow>
#include <QStringList>

class QCheckBox;
class QFrame;
class QLabel;
class QLineEdit;
class QPushButton;
class QTimer;
class NtpClient;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

private slots:
    void tick();                 // 10 ms 刷新一次时钟（百分秒）
    void onSecond();             // 1 s 刷新状态与倒计时
    void startSync();
    void startForceSync();       // 强行同步：测完立刻把系统时钟拨过去
    void applyServerList();
    void onTimeReceived(double offsetSec, double delaySec, const QString &server);
    void onRequestFailed(const QString &reason);

private:
    void buildUi();
    void retranslateUi();        // 中/英切换后重刷所有文案
    void updateOffsetView();
    void updateStatusView();
    void confirmForceSync();      // 拨钟前弹窗确认
    void performSystemClockSet();
    void applyFollowNudge();      // 自动跟随：每次最多挪 3 ms，5 ms 内不动
    void updateFollowLog();

    QLabel *m_clockLabel = nullptr;
    QLabel *m_dateLabel = nullptr;
    QLabel *m_offsetLabel = nullptr;
    QLabel *m_correctedLabel = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_forceNoteLabel = nullptr;
    QLabel *m_tzValue = nullptr;      // 时区
    QLabel *m_hwValue = nullptr;      // 硬件时钟（UTC）
    QLabel *m_showValue = nullptr;    // 显示时间（本地）
    QLabel *m_logLabel = nullptr;     // 自动跟随的调整记录
    QLabel *m_capTz = nullptr;        // 小字区三栏的栏名
    QLabel *m_capHw = nullptr;
    QLabel *m_capShow = nullptr;
    QLabel *m_logCaption = nullptr;
    QLabel *m_serverCaption = nullptr;
    QLineEdit *m_serverEdit = nullptr;
    QPushButton *m_syncButton = nullptr;
    QPushButton *m_forceButton = nullptr;
    QCheckBox *m_followBox = nullptr;
    QPushButton *m_langButton = nullptr;   // 右上角中/英切换

    QTimer *m_tickTimer = nullptr;
    QTimer *m_secondTimer = nullptr;
    NtpClient *m_ntp = nullptr;

    double m_offsetSec = 0.0;    // 本机 - 标准时间，负数表示本机快了
    double m_delaySec = 0.0;     // 往返时延
    bool m_hasOffset = false;
    QString m_server;
    QDateTime m_lastSync;
    QString m_failText;

    QString m_lastClockText;
    QString m_lastCorrectedText;
    QString m_forceNote;         // 强行同步 / 自动跟随的结果提示（为空表示没做过）
    QStringList m_followLog;     // 自动跟随每次的调整量，最新在最上面
    bool m_forcePending = false; // 本次同步结果要不要立刻拨钟
    bool m_followPending = false;// 本次同步结果要不要做自动跟随微调
    int m_secondsToNext = 60;
};

#endif // MAINWINDOW_H
