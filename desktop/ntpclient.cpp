#include "ntpclient.h"
#include "lang.h"

#include <QAbstractSocket>
#include <QDateTime>
#include <QHostInfo>
#include <QNetworkDatagram>
#include <QRandomGenerator>
#include <QTimer>
#include <QUdpSocket>

namespace {

constexpr int kNtpPort = 123;
constexpr int kNtpPacketSize = 48;          // NTP 报文固定 48 字节
constexpr int kTimeoutMs = 1500;            // 单台服务器超时
constexpr double kNtpEpochOffset = 2208988800.0; // 1900-01-01 → 1970-01-01 的秒数

inline void writeU32(char *p, quint32 v)
{
    p[0] = char((v >> 24) & 0xFF);
    p[1] = char((v >> 16) & 0xFF);
    p[2] = char((v >> 8) & 0xFF);
    p[3] = char(v & 0xFF);
}

inline void writeU64(char *p, quint64 v)
{
    writeU32(p, quint32(v >> 32));
    writeU32(p + 4, quint32(v & 0xFFFFFFFF));
}

inline quint32 readU32(const char *p)
{
    return (quint32(quint8(p[0])) << 24) | (quint32(quint8(p[1])) << 16)
         | (quint32(quint8(p[2])) << 8)  |  quint32(quint8(p[3]));
}

inline quint64 readU64(const char *p)
{
    return (quint64(readU32(p)) << 32) | quint64(readU32(p + 4));
}

} // namespace

NtpClient::NtpClient(QObject *parent)
    : QObject(parent)
    , m_socket(new QUdpSocket(this))
    , m_timeoutTimer(new QTimer(this))
{
    // 国内的服务器优先，海外服务器兜底；界面里可以改，改完写进 QSettings
    m_servers = {QStringLiteral("ntp.aliyun.com"),
                 QStringLiteral("ntp.tencent.com"),
                 QStringLiteral("ntp.ntsc.ac.cn"),
                 QStringLiteral("time.windows.com"),
                 QStringLiteral("cn.pool.ntp.org"),
                 QStringLiteral("pool.ntp.org")};

    m_timeoutTimer->setSingleShot(true);
    connect(m_timeoutTimer, &QTimer::timeout, this, &NtpClient::onTimeout);
    connect(m_socket, &QUdpSocket::readyRead, this, &NtpClient::onReadyRead);

    // 端口不可达（ICMP）等情况直接换下一台
    connect(m_socket, &QAbstractSocket::errorOccurred, this,
            [this](QAbstractSocket::SocketError) {
                if (m_busy)
                    tryNextServer();
            });
}

void NtpClient::setServers(const QStringList &servers)
{
    m_servers = servers;
}

void NtpClient::requestTime()
{
    if (m_busy)
        return;
    if (m_servers.isEmpty()) {
        emit requestFailed(L("没有可用的 NTP 服务器"));
        return;
    }

    m_busy = true;
    ++m_generation;
    m_index = 0;
    tryNextServer();
}

void NtpClient::abort()
{
    m_timeoutTimer->stop();
    m_busy = false;
    ++m_generation;
}

void NtpClient::tryNextServer()
{
    m_timeoutTimer->stop();

    if (m_index >= m_servers.size()) {
        m_busy = false;
        ++m_generation;
        emit requestFailed(L("所有 NTP 服务器均未应答，请检查网络或防火墙"));
        return;
    }

    const QString server = m_servers.at(m_index++);
    const int generation = m_generation;

    QHostInfo::lookupHost(server, this, [this, server, generation](const QHostInfo &info) {
        if (!m_busy || generation != m_generation)
            return;
        if (info.error() != QHostInfo::NoError || info.addresses().isEmpty()) {
            tryNextServer();
            return;
        }

        QHostAddress target;
        for (const QHostAddress &addr : info.addresses()) {
            if (addr.protocol() == QAbstractSocket::IPv4Protocol) {
                target = addr;
                break;
            }
        }
        if (target.isNull())
            target = info.addresses().first();

        sendQuery(target, server);
    });
}

void NtpClient::sendQuery(const QHostAddress &address, const QString &server)
{
    m_currentServer = server;

    QByteArray packet(kNtpPacketSize, '\0');
    packet[0] = char(0x23);   // LI = 0, Version = 4, Mode = 3（客户端）

    // 用随机值填 transmit 时间戳：服务器会把它原样回显到 originate 字段，
    // 我们据此确认应答是本次请求的（也能避免为零时间戳被某些服务器拒绝）。
    m_cookie = (quint64(QRandomGenerator::global()->generate()) << 32)
             |  quint64(QRandomGenerator::global()->generate());
    writeU64(packet.data() + 40, m_cookie);

    m_elapsed.start();
    m_t1Unix = double(QDateTime::currentMSecsSinceEpoch()) / 1000.0;

    m_socket->writeDatagram(packet, address, kNtpPort);
    m_timeoutTimer->start(kTimeoutMs);
}

void NtpClient::onReadyRead()
{
    while (m_socket->hasPendingDatagrams()) {
        const QNetworkDatagram datagram = m_socket->receiveDatagram();
        if (!m_busy || !m_timeoutTimer->isActive())
            continue;

        const QByteArray data = datagram.data();
        if (data.size() < kNtpPacketSize)
            continue;

        const quint8 flags = quint8(data.at(0));
        const quint8 leap = (flags >> 6) & 0x03;
        const quint8 mode = flags & 0x07;
        const quint8 stratum = quint8(data.at(1));

        if (leap == 3)          // 服务器自己都没同步，不能用
            continue;
        if (mode != 4 && mode != 5)   // 只接受 server / broadcast 应答
            continue;
        if (stratum == 0 || stratum > 15)  // 0 = Kiss-o'-Death
            continue;

        const quint64 originate = readU64(data.constData() + 24);
        if (originate != 0 && originate != m_cookie)
            continue;           // 上一次请求迟到的应答，丢弃

        const quint32 secRx = readU32(data.constData() + 32);
        const quint32 fracRx = readU32(data.constData() + 36);
        const quint32 secTx = readU32(data.constData() + 40);
        const quint32 fracTx = readU32(data.constData() + 44);
        if (secTx == 0)
            continue;

        const double delay = double(m_elapsed.nsecsElapsed()) / 1e9;   // T4 - T1，单调时钟
        const double t2 = double(secRx) + double(fracRx) / 4294967296.0 - kNtpEpochOffset;
        const double t3 = double(secTx) + double(fracTx) / 4294967296.0 - kNtpEpochOffset;

        // T4 由 T1 + delay 得到，这样就只用到了单调时钟的差值
        const double offset = (t2 + t3) / 2.0 - (m_t1Unix + delay / 2.0);

        m_timeoutTimer->stop();
        m_busy = false;
        ++m_generation;

        emit timeReceived(offset, delay, m_currentServer);
        return;
    }
}

void NtpClient::onTimeout()
{
    if (m_busy)
        tryNextServer();
}
