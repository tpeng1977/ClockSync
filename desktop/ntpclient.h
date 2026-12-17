#ifndef NTPCLIENT_H
#define NTPCLIENT_H

#include <QElapsedTimer>
#include <QHostAddress>
#include <QObject>
#include <QStringList>

class QUdpSocket;
class QTimer;

// 极简 SNTP/NTP 客户端：
// 发一个 48 字节的 NTP 请求，用 T1~T4 四个时间戳算出本机时钟与服务器的偏差。
//
//   T1 本机发出请求的时刻
//   T2 服务器收到的时刻（应答报文 receive timestamp）
//   T3 服务器发出的时刻（应答报文 transmit timestamp）
//   T4 本机收到应答的时刻
//
//   offset = (T2 - T1 + T3 - T4) / 2      > 0 说明本机偏慢
//   delay  = (T4 - T1) - (T3 - T2)
//
// 本机侧的 T4 - T1 用单调时钟（QElapsedTimer）测量，避免系统时钟粒度影响精度。
class NtpClient : public QObject
{
    Q_OBJECT

public:
    explicit NtpClient(QObject *parent = nullptr);

    void setServers(const QStringList &servers);
    QStringList servers() const { return m_servers; }

    void requestTime();          // 依次尝试服务器列表，直到有一台应答
    bool isBusy() const { return m_busy; }
    void abort();

signals:
    void timeReceived(double offsetSec, double delaySec, const QString &server);
    void requestFailed(const QString &reason);

private:
    void tryNextServer();
    void sendQuery(const QHostAddress &address, const QString &server);
    void onReadyRead();
    void onTimeout();

    QUdpSocket *m_socket = nullptr;
    QTimer *m_timeoutTimer = nullptr;

    QStringList m_servers;
    int m_index = 0;             // 当前尝试到第几台服务器
    int m_generation = 0;        // 请求代号，用于丢弃过期的异步回调/应答

    bool m_busy = false;
    QString m_currentServer;
    double m_t1Unix = 0.0;       // 发送时刻（Unix 秒，含小数）
    quint64 m_cookie = 0;        // 写进报文里的随机值，用来确认应答属于本次请求
    QElapsedTimer m_elapsed;     // 单调时钟，用来量往返时延
};

#endif // NTPCLIENT_H
