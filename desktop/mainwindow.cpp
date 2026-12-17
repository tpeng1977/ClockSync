#include "mainwindow.h"
#include "ntpclient.h"
#include "timesetter.h"
#include "lang.h"

#include <QCheckBox>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QTime>
#include <QTimeZone>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <cmath>

namespace {


// 自动跟随：每 20 秒看一次，差得超过 5 ms 才动，单次最多挪 3 ms
constexpr int kFollowSeconds = 20;
constexpr double kFollowMaxStepMs = 3.0;
constexpr double kFollowDeadbandMs = 5.0;
constexpr int kFollowLogLines = 5;      // 界面里最多列几条调整记录

const char *kGreen  = "#43d17a";
const char *kAmber  = "#f0b429";
const char *kRed    = "#ef5350";
const char *kDim    = "#6f7d92";

constexpr int kBigPx = 82;      // 时针字号
constexpr int kSmallPx = 41;    // 秒以下 3 位毫秒的字号（一半）

// HH:mm:ss.cc —— 百分之一秒。
// 注意：不要用 QDateTime::toString("...zz")，在部分 Qt 版本 + 中文 locale 下
// "zz" 会输出毫秒（三位），这里手工拼接，位数自己说了算。
QString formatHms(const QTime &t)
{
    return QStringLiteral("%1:%2:%3")
            .arg(t.hour(), 2, 10, QLatin1Char('0'))
            .arg(t.minute(), 2, 10, QLatin1Char('0'))
            .arg(t.second(), 2, 10, QLatin1Char('0'));
}

QString formatMillis(const QDateTime &dt)
{
    return QStringLiteral("%1.%2")
            .arg(formatHms(dt.time()))
            .arg(dt.time().msec(), 3, 10, QLatin1Char('0'));
}

// 主时钟用富文本：整秒部分大字号，秒以下 3 位毫秒用一半字号
QString clockHtml(const QDateTime &dt)
{
    return QStringLiteral("%1<span style=\"font-size:%2px;\">.%3</span>")
            .arg(formatHms(dt.time()))
            .arg(kSmallPx)
            .arg(dt.time().msec(), 3, 10, QLatin1Char('0'));
}

// 时区小字：UTC+08:00 中国标准时间
QString tzDescription()
{
    const QTimeZone tz = QTimeZone::systemTimeZone();
    const QDateTime now = QDateTime::currentDateTime();
    const int offset = tz.offsetFromUtc(now);
    const int absOffset = qAbs(offset);

    QString text = QStringLiteral("UTC%1%2:%3")
                           .arg(offset >= 0 ? QStringLiteral("+") : QStringLiteral("-"))
                           .arg(absOffset / 3600, 2, 10, QLatin1Char('0'))
                           .arg((absOffset % 3600) / 60, 2, 10, QLatin1Char('0'));

    QString name;
    if (currentLang() == Lang::En) {
        name = tz.displayName(now, QTimeZone::LongName,
                              QLocale(QLocale::English, QLocale::UnitedStates));
    } else {
        name = tz.displayName(now, QTimeZone::LongName);
    }
    if (name.isEmpty() || name.contains(QStringLiteral("UTC")))
        name = tz.id();
    if (!name.isEmpty())
        text += QStringLiteral("  ") + name;
    if (tz.isDaylightTime(now))
        text += L("（夏令时）");
    return text;
}

QString monoFamily()
{
    const QStringList prefer = {
        QStringLiteral("Consolas"),
        QStringLiteral("Cascadia Mono"),
        QStringLiteral("DejaVu Sans Mono"),
        QStringLiteral("Liberation Mono"),
        QStringLiteral("Menlo"),
        QStringLiteral("Courier New"),
    };
    const QStringList all = QFontDatabase::families();
    for (const QString &name : prefer) {
        for (const QString &family : all) {
            if (family.compare(name, Qt::CaseInsensitive) == 0)
                return family;
        }
    }
    return QStringLiteral("monospace");
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    m_ntp = new NtpClient(this);
    connect(m_ntp, &NtpClient::timeReceived, this, &MainWindow::onTimeReceived);
    connect(m_ntp, &NtpClient::requestFailed, this, &MainWindow::onRequestFailed);

    // 服务器列表与自动同步开关都持久化，下次启动沿用
    QSettings settings;
    setCurrentLang(settings.value(QStringLiteral("ui/lang"), QStringLiteral("zh")).toString()
                           == QLatin1String("en") ? Lang::En : Lang::Zh);
    const QStringList savedServers = settings.value(QStringLiteral("ntp/servers")).toStringList();
    if (!savedServers.isEmpty())
        m_ntp->setServers(savedServers);

    buildUi();
    if (settings.value(QStringLiteral("ntp/follow"), false).toBool() && TimeSetter::isElevated())
        m_followBox->setChecked(true);

    m_tickTimer = new QTimer(this);
    m_tickTimer->setTimerType(Qt::PreciseTimer);   // 需要 10 ms 级别的精度
    m_tickTimer->setInterval(10);
    connect(m_tickTimer, &QTimer::timeout, this, &MainWindow::tick);
    m_tickTimer->start();

    m_secondTimer = new QTimer(this);
    m_secondTimer->setInterval(1000);
    connect(m_secondTimer, &QTimer::timeout, this, &MainWindow::onSecond);
    m_secondTimer->start();

    m_secondsToNext = kFollowSeconds;
    retranslateUi();
    m_tzValue->setText(tzDescription());
    updateFollowLog();
    tick();
    updateOffsetView();
    updateStatusView();

    QTimer::singleShot(300, this, &MainWindow::startSync);   // 启动后先同步一次
}

void MainWindow::buildUi()
{
    setWindowTitle(L("NTP 校时时钟"));
    setMinimumWidth(760);

    setStyleSheet(QStringLiteral(R"(
        QWidget            { background:#0e1117; }
        QLabel             { color:#c8d2e0; }
        QPushButton        { background:#1b2330; color:#d8e2f0; border:1px solid #2b3648;
                             border-radius:6px; padding:7px 18px; }
        QPushButton:hover  { background:#243043; }
        QPushButton:disabled { color:#5c6878; border-color:#1e2735; }
        QCheckBox          { color:#8f9db2; spacing:6px; }
        QLineEdit          { background:#151b26; color:#9fb0c7; border:1px solid #232c3c;
                             border-radius:5px; padding:4px 8px; }
        QFrame#logFrame    { background:#121821; border:1px solid #1e2735; border-radius:6px; }
    )"));

    auto *central = new QWidget(this);
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(30, 22, 30, 18);
    root->setSpacing(8);

    // 日期
    m_dateLabel = new QLabel(central);
    m_dateLabel->setAlignment(Qt::AlignCenter);
    QFont dateFont = m_dateLabel->font();
    dateFont.setPixelSize(15);
    m_dateLabel->setFont(dateFont);
    m_dateLabel->setStyleSheet(QStringLiteral("color:#6f7d92;"));

    // 主时钟：HH:mm:ss 大字号 + .mmm 半字号（富文本，基线自动对齐）
    m_clockLabel = new QLabel(central);
    m_clockLabel->setTextFormat(Qt::RichText);
    QFont clockFont(monoFamily());
    clockFont.setStyleHint(QFont::Monospace);
    clockFont.setPixelSize(kBigPx);
    clockFont.setWeight(QFont::DemiBold);
    m_clockLabel->setFont(clockFont);
    m_clockLabel->setAlignment(Qt::AlignCenter);
    m_clockLabel->setStyleSheet(QStringLiteral("color:#3ad2ff;"));
    // 等宽字体 + 预留宽度，数字跳动时不会引起布局抖动
    QFont smallFont = clockFont;
    smallFont.setPixelSize(kSmallPx);
    const int textWidth = QFontMetrics(clockFont).horizontalAdvance(QStringLiteral("88:88:88"))
                        + QFontMetrics(smallFont).horizontalAdvance(QStringLiteral(".888"));
    m_clockLabel->setMinimumWidth(textWidth + 24);

    // 分隔线
    auto *line = new QFrame(central);
    line->setFrameShape(QFrame::HLine);
    line->setStyleSheet(QStringLiteral("color:#1e2634;"));
    line->setFixedHeight(1);

    // 与 NTP 的差值
    m_offsetLabel = new QLabel(central);
    m_offsetLabel->setAlignment(Qt::AlignCenter);
    QFont offsetFont(monoFamily());
    offsetFont.setPixelSize(27);
    offsetFont.setWeight(QFont::Medium);
    m_offsetLabel->setFont(offsetFont);

    // NTP 校准后的时间
    m_correctedLabel = new QLabel(central);
    m_correctedLabel->setAlignment(Qt::AlignCenter);
    QFont correctedFont(monoFamily());
    correctedFont.setPixelSize(20);
    m_correctedLabel->setFont(correctedFont);
    m_correctedLabel->setStyleSheet(QStringLiteral("color:#9fb0c7;"));

    // 状态行
    m_statusLabel = new QLabel(central);
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setAlignment(Qt::AlignCenter);
    QFont statusFont = m_statusLabel->font();
    statusFont.setPixelSize(12);
    m_statusLabel->setFont(statusFont);
    m_statusLabel->setStyleSheet(QStringLiteral("color:#6f7d92;"));

    // 强行同步结果提示
    m_forceNoteLabel = new QLabel(central);
    m_forceNoteLabel->setWordWrap(true);
    m_forceNoteLabel->setAlignment(Qt::AlignCenter);
    QFont noteFont = m_forceNoteLabel->font();
    noteFont.setPixelSize(12);
    m_forceNoteLabel->setFont(noteFont);
    m_forceNoteLabel->setStyleSheet(QStringLiteral("color:%1;").arg(kGreen));
    m_forceNoteLabel->hide();

    // 小字信息区：时区 / 硬件时钟 / 显示时间
    auto *infoRow = new QHBoxLayout;
    infoRow->setContentsMargins(0, 4, 0, 0);
    infoRow->setSpacing(0);

    auto makeColumn = [central](QLabel **captionOut, QLabel **valueOut) {
        auto *column = new QVBoxLayout;
        column->setContentsMargins(0, 0, 0, 0);
        column->setSpacing(6);

        auto *cap = new QLabel(central);
        cap->setAlignment(Qt::AlignCenter);
        QFont capFont = cap->font();
        capFont.setPixelSize(10);
        cap->setFont(capFont);
        cap->setStyleSheet(QStringLiteral("color:#71809a;"));

        auto *value = new QLabel(QStringLiteral("—"), central);
        value->setAlignment(Qt::AlignCenter);
        QFont valueFont(monoFamily());
        valueFont.setPixelSize(12);
        value->setFont(valueFont);
        value->setStyleSheet(QStringLiteral("color:#9fb0c7;"));

        column->addWidget(cap);
        column->addWidget(value);
        *captionOut = cap;
        *valueOut = value;
        return column;
    };

    auto *tzColumn = makeColumn(&m_capTz, &m_tzValue);
    auto *hwColumn = makeColumn(&m_capHw, &m_hwValue);
    auto *showColumn = makeColumn(&m_capShow, &m_showValue);

    auto makeSeparator = [central] {
        auto *sep = new QFrame(central);
        sep->setFrameShape(QFrame::VLine);
        sep->setFixedWidth(1);
        sep->setStyleSheet(QStringLiteral("color:#1c2432;"));
        return sep;
    };

    infoRow->addLayout(tzColumn, 4);
    infoRow->addWidget(makeSeparator());
    infoRow->addLayout(hwColumn, 4);
    infoRow->addWidget(makeSeparator());
    infoRow->addLayout(showColumn, 3);

    // 自动跟随的调整记录
    auto *logFrame = new QFrame(central);
    logFrame->setObjectName(QStringLiteral("logFrame"));
    auto *logLayout = new QVBoxLayout(logFrame);
    logLayout->setContentsMargins(10, 6, 10, 7);
    logLayout->setSpacing(2);

    auto *logCaption = new QLabel(logFrame);
    m_logCaption = logCaption;
    QFont logCapFont = logCaption->font();
    logCapFont.setPixelSize(10);
    logCaption->setFont(logCapFont);
    logCaption->setStyleSheet(QStringLiteral("color:#5b6678; background:transparent;"));

    m_logLabel = new QLabel(logFrame);
    QFont logFont(monoFamily());
    logFont.setPixelSize(11);
    m_logLabel->setFont(logFont);
    m_logLabel->setStyleSheet(QStringLiteral("color:#8ea0b8; background:transparent;"));
    m_logLabel->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    // 预留固定行高，出现调整记录时版面不会跳
    m_logLabel->setMinimumHeight(QFontMetrics(logFont).height() * kFollowLogLines);

    logLayout->addWidget(logCaption);
    logLayout->addWidget(m_logLabel);

    // 服务器列表（第一个连不上就用后面的，逗号分隔）
    auto *serverRow = new QHBoxLayout;
    serverRow->setContentsMargins(0, 0, 0, 0);
    serverRow->setSpacing(8);
    auto *serverCaption = new QLabel(central);
    m_serverCaption = serverCaption;
    QFont captionFont = serverCaption->font();
    captionFont.setPixelSize(12);
    serverCaption->setFont(captionFont);
    serverCaption->setStyleSheet(QStringLiteral("color:#6f7d92;"));
    m_serverEdit = new QLineEdit(central);
    m_serverEdit->setFont(captionFont);
    m_serverEdit->setToolTip(L("按顺序尝试，前一个超时就换下一个；支持逗号或空格分隔"));
    m_serverEdit->setText(m_ntp->servers().join(QStringLiteral(", ")));
    connect(m_serverEdit, &QLineEdit::editingFinished, this, &MainWindow::applyServerList);
    serverRow->addWidget(serverCaption);
    serverRow->addWidget(m_serverEdit, 1);

    // 按钮行
    m_syncButton = new QPushButton(L("立即测量"), central);
    connect(m_syncButton, &QPushButton::clicked, this, &MainWindow::startSync);

    m_forceButton = new QPushButton(L("强行同步时钟"), central);
    m_forceButton->setToolTip(L("测量一次后直接把系统时钟拨到标准时间（不再是缓慢调节），需要系统时间权限"));
    connect(m_forceButton, &QPushButton::clicked, this, &MainWindow::startForceSync);


    m_followBox = new QCheckBox(L("自动跟随"), central);
    m_followBox->setToolTip(L("每 %1 秒测量一次：误差超过 %2 ms 才微调，单次最多挪 %3 ms；需要系统时间权限")
                            .arg(kFollowSeconds)
                            .arg(kFollowDeadbandMs, 0, 'f', 0)
                            .arg(kFollowMaxStepMs, 0, 'f', 0));
    connect(m_followBox, &QCheckBox::toggled, this, [this](bool on) {
        if (on && !TimeSetter::isElevated()) {
            QMessageBox::information(
                this, L("需要系统时间权限"),
                L("自动跟随需要微调系统时钟，请提权后重新运行：Windows 用「以管理员身份运行」，Linux 用 sudo 或 setcap。\n\n"
                   "（「立即测量」不受影响，只测量、不改系统时间。）"));
            const QSignalBlocker blocker(m_followBox);
            m_followBox->setChecked(false);
            return;
        }
        QSettings().setValue(QStringLiteral("ntp/follow"), on);
    m_secondsToNext = kFollowSeconds;
        m_forceNote.clear();
        m_forceNoteLabel->hide();
        updateStatusView();
    });

    auto *bottom = new QHBoxLayout;
    bottom->setContentsMargins(0, 0, 0, 0);
    bottom->addWidget(m_followBox);
    bottom->addStretch(1);
    bottom->addWidget(m_forceButton);
    bottom->addWidget(m_syncButton);

    // 右上角：语言切换（点击在中/英之间换）
    auto *topRow = new QHBoxLayout;
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->addStretch(1);
    m_langButton = new QPushButton(central);
    m_langButton->setFlat(true);
    m_langButton->setCursor(Qt::PointingHandCursor);
    m_langButton->setFocusPolicy(Qt::NoFocus);
    m_langButton->setStyleSheet(QStringLiteral(
        "QPushButton { background:transparent; color:#5b6678; border:none; padding:0 2px; font-size:12px; }"
        "QPushButton:hover { color:#9fb0c7; }"));
    connect(m_langButton, &QPushButton::clicked, this, [this] {
        const Lang next = (currentLang() == Lang::Zh) ? Lang::En : Lang::Zh;
        setCurrentLang(next);
        QSettings().setValue(QStringLiteral("ui/lang"),
                             next == Lang::En ? QStringLiteral("en") : QStringLiteral("zh"));
        retranslateUi();
    });
    topRow->addWidget(m_langButton);

    root->addLayout(topRow);
    root->addWidget(m_dateLabel);
    root->addWidget(m_clockLabel, 1);
    root->addWidget(line);
    root->addSpacing(4);
    root->addWidget(m_offsetLabel);
    root->addWidget(m_correctedLabel);
    root->addSpacing(6);
    root->addWidget(m_forceNoteLabel);
    root->addWidget(m_statusLabel);
    root->addSpacing(4);
    root->addLayout(infoRow);
    root->addSpacing(8);
    root->addWidget(logFrame);
    root->addSpacing(6);
    root->addLayout(serverRow);
    root->addSpacing(4);
    root->addLayout(bottom);

    setCentralWidget(central);

    // 窗口高度按内容实际需要给足：各平台默认字体（Windows Segoe UI / Linux DejaVu）
    // 行高不同，写死 660 在 Linux 上会把三栏小字挤成两行贴在一起。
    const int needH = qMax(660, minimumSizeHint().height());
    setMinimumSize(760, needH);
    resize(760, needH);
}

// 语言切换后把界面上的静态文案全部重刷一遍
void MainWindow::retranslateUi()
{
    setWindowTitle(L("NTP 校时时钟"));
    m_langButton->setText(currentLang() == Lang::Zh ? QStringLiteral("EN") : QStringLiteral("中文"));
    m_langButton->setToolTip(currentLang() == Lang::Zh ? QStringLiteral("Switch to English")
                                                       : QStringLiteral("切换到中文"));

    m_capTz->setText(L("时区"));
    m_capHw->setText(L("硬件时钟 UTC"));
    m_capShow->setText(L("显示时间 本地"));
    m_logCaption->setText(L("自动跟随记录"));
    m_serverCaption->setText(L("服务器"));

    m_serverEdit->setToolTip(L("按顺序尝试，前一个超时就换下一个；支持逗号或空格分隔"));
    m_syncButton->setText(L("立即测量"));
    m_forceButton->setText(L("强行同步时钟"));
    m_forceButton->setToolTip(L("测量一次后直接把系统时钟拨到标准时间（不再是缓慢调节），需要系统时间权限"));
    m_followBox->setText(L("自动跟随"));
    m_followBox->setToolTip(L("每 %1 秒测量一次：误差超过 %2 ms 才微调，单次最多挪 %3 ms；需要系统时间权限")
                                .arg(kFollowSeconds)
                                .arg(kFollowDeadbandMs, 0, 'f', 0)
                                .arg(kFollowMaxStepMs, 0, 'f', 0));

    m_forceNote.clear();
    m_forceNoteLabel->hide();
    m_lastClockText.clear();
    m_lastCorrectedText.clear();
    m_dateLabel->clear();
    updateFollowLog();
    updateOffsetView();
    updateStatusView();
    tick();
}

void MainWindow::tick()
{
    const QDateTime now = QDateTime::currentDateTime();

    const QString clockText = clockHtml(now);
    if (clockText != m_lastClockText) {
        m_lastClockText = clockText;
        m_clockLabel->setText(clockText);
    }

    const QString dateText = localizedDate(now);
    if (m_dateLabel->text() != dateText)
        m_dateLabel->setText(dateText);

    // 小字信息区：显示时间（本地）与硬件时钟（UTC）
    const QString shownText = formatMillis(now);
    if (m_showValue->text() != shownText)
        m_showValue->setText(shownText);

    const QDateTime utc = now.toUTC();
    const QString hardwareText =
            QStringLiteral("%1 %2").arg(utc.date().toString(QStringLiteral("yyyy-MM-dd")),
                                        formatMillis(utc));
    if (m_hwValue->text() != hardwareText)
        m_hwValue->setText(hardwareText);

    if (m_hasOffset) {
        const qint64 correctedMs = now.toMSecsSinceEpoch() + qRound64(m_offsetSec * 1000.0);
        const QString correctedText = formatMillis(QDateTime::fromMSecsSinceEpoch(correctedMs));
        if (correctedText != m_lastCorrectedText) {
            m_lastCorrectedText = correctedText;
            m_correctedLabel->setText(L("NTP 校准时间   %1").arg(correctedText));
        }
    }
}

void MainWindow::onSecond()
{
    // 只有「自动跟随」会周期性测量；其余情况完全靠手动点「立即测量」
    if (m_followBox->isChecked()) {
        if (--m_secondsToNext <= 0) {
            m_secondsToNext = kFollowSeconds;
            m_followPending = true;
            startSync();
        }
    }

    const QString tzText = tzDescription();
    if (m_tzValue->text() != tzText)
        m_tzValue->setText(tzText);

    updateStatusView();
}

void MainWindow::startSync()
{
    if (m_ntp->isBusy())
        return;

    m_failText.clear();
    m_syncButton->setEnabled(false);
    m_statusLabel->setStyleSheet(QStringLiteral("color:%1;").arg(kDim));
    if (m_forcePending)
        m_statusLabel->setText(L("正在为强行对齐测量时差 …"));
    else if (m_followPending)
        m_statusLabel->setText(L("正在为自动跟随测量时差 …"));
    else
        m_statusLabel->setText(L("正在测量与标准时间的时差 …"));
    m_ntp->requestTime();
}

void MainWindow::startForceSync()
{
    if (m_ntp->isBusy())
        return;

    // 先测一次，拿着真实数字再去问用户 / 要权限
    m_forcePending = true;
    m_forceNote.clear();
    m_forceNoteLabel->hide();
    startSync();
}

void MainWindow::applyServerList()
{
    QStringList servers;
    const QStringList parts =
            m_serverEdit->text().split(QRegularExpression(QStringLiteral("[\\s,;]+")), Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty())
            servers << trimmed;
    }

    if (servers.isEmpty()) {   // 清空则还原
        m_serverEdit->setText(m_ntp->servers().join(QStringLiteral(", ")));
        return;
    }
    if (servers == m_ntp->servers()) {
        m_serverEdit->setText(servers.join(QStringLiteral(", ")));
        return;
    }

    m_ntp->setServers(servers);
    QSettings().setValue(QStringLiteral("ntp/servers"), servers);
    m_serverEdit->setText(servers.join(QStringLiteral(", ")));
    startSync();
}

void MainWindow::onTimeReceived(double offsetSec, double delaySec, const QString &server)
{
    m_offsetSec = offsetSec;
    m_delaySec = delaySec;
    m_server = server;
    m_lastSync = QDateTime::currentDateTime();
    m_hasOffset = true;
    m_failText.clear();
    m_secondsToNext = kFollowSeconds;

    m_syncButton->setEnabled(true);

    const bool force = m_forcePending;
    const bool follow = m_followPending;
    m_forcePending = false;
    m_followPending = false;

    updateOffsetView();
    updateStatusView();
    tick();

    if (force)
        confirmForceSync();
    else if (follow)
        applyFollowNudge();
}

// 自动跟随：误差在 5 ms 以内不动；超过就朝标准时间挪，但一次最多 3 ms
void MainWindow::applyFollowNudge()
{
    const double ms = m_offsetSec * 1000.0;
    const double absMs = std::fabs(ms);

    if (absMs <= kFollowDeadbandMs) {
        m_forceNote = L("自动跟随：误差 %1 ms，在 %2 ms 容差内，未调整")
                              .arg(QString::number(absMs, 'f', 1),
                                   QString::number(kFollowDeadbandMs, 'f', 0));
        m_forceNoteLabel->setStyleSheet(QStringLiteral("color:%1;").arg(kDim));
        m_forceNoteLabel->setText(m_forceNote);
        m_forceNoteLabel->show();
        return;
    }

    double stepMs = ms;
    if (stepMs > kFollowMaxStepMs)
        stepMs = kFollowMaxStepMs;
    else if (stepMs < -kFollowMaxStepMs)
        stepMs = -kFollowMaxStepMs;

    const QDateTime target = QDateTime::currentDateTimeUtc().addMSecs(qRound64(stepMs));
    QString error;
    if (!TimeSetter::setSystemUtc(target, &error)) {
        m_forceNote = L("自动跟随已停止：%1").arg(error);
        m_forceNoteLabel->setStyleSheet(QStringLiteral("color:%1;").arg(kRed));
        m_forceNoteLabel->setText(m_forceNote);
        m_forceNoteLabel->show();
        {
            const QSignalBlocker blocker(m_followBox);
            m_followBox->setChecked(false);
        }
        updateStatusView();
        return;
    }

    m_forceNote = L("自动跟随：本机偏%1 %2 ms，本次挪 %3%4 ms，剩余约 %5 ms")
                          .arg(ms > 0 ? L("慢") : L("快"),
                               QString::number(absMs, 'f', 1),
                               stepMs >= 0 ? QStringLiteral("+") : QStringLiteral("-"),
                               QString::number(std::fabs(stepMs), 'f', 1),
                               QString::number(std::fabs(ms - stepMs), 'f', 1));
    m_forceNoteLabel->setStyleSheet(QStringLiteral("color:%1;").arg(kGreen));
    m_forceNoteLabel->setText(m_forceNote);
    m_forceNoteLabel->show();

    // 每一次的实际调整量都记下来
    m_followLog.prepend(QStringLiteral("%1   偏%2 %3 ms  →  %4%5 ms   剩 %6")
                                .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")),
                                     ms > 0 ? L("慢") : L("快"),
                                     QString::number(absMs, 'f', 1),
                                     stepMs >= 0 ? QStringLiteral("+") : QStringLiteral("-"),
                                     QString::number(std::fabs(stepMs), 'f', 1),
                                     QString::number(std::fabs(ms - stepMs), 'f', 1)));
    while (m_followLog.size() > kFollowLogLines)
        m_followLog.removeLast();
    updateFollowLog();

    // 先在界面上按「已经挪过」估算，0.4 秒后再实测确认
    m_offsetSec = (ms - stepMs) / 1000.0;
    m_lastCorrectedText.clear();
    updateOffsetView();
    QTimer::singleShot(400, this, &MainWindow::startSync);
}

void MainWindow::updateFollowLog()
{
    if (m_followLog.isEmpty())
        m_logLabel->setText(L("暂无调整（勾选「自动跟随」后，每次微调都会列在这里）"));
    else
        m_logLabel->setText(m_followLog.join(QLatin1Char('\n')));
}

// 拨钟前先让用户确认：说清当前差多少、能做到的最小差距（≈往返时延的一半）、拨完是跳变
void MainWindow::confirmForceSync()
{
    const double ms = m_offsetSec * 1000.0;
    const double halfRtt = m_delaySec * 500.0;
    const QDateTime target = QDateTime::currentDateTimeUtc().addMSecs(qRound64(ms));

    const QString state = L("本机比标准时间%1 %2 ms")
                              .arg(ms >= 0 ? L("慢") : L("快"),
                                   QString::number(std::fabs(ms), 'f', 1));

    if (!TimeSetter::isElevated()) {
        QMessageBox::information(
            this, L("需要系统时间权限"),
            L("%1。\n\n直接拨系统时钟需要系统时间权限：\n"
               "· Windows：关掉本程序，右键 NtpClock.exe →「以管理员身份运行」；\n"
               "· Linux：用 sudo 启动，或 sudo setcap cap_sys_time+ep ./NtpClock。\n"
               "然后回到程序点「强行同步时钟」。\n\n"
               "「立即测量」只测量、不改系统时间，任何权限都能用。").arg(state));
        m_statusLabel->setText(L("未拨钟：缺少系统时间权限"));
        return;
    }

    const QString text = L(
        "%1。\n"
        "往返时延 %2 ms，因此测量精度（也就是能对齐到的最小差距）约为 ±%3 ms。\n\n"
        "确认后会把系统时钟直接跳到 %4，不再像 Windows 那样缓慢调节。\n"
        "时钟会瞬间跳变，正在计时或录制的程序可能受影响。")
        .arg(state,
             QString::number(m_delaySec * 1000.0, 'f', 1),
             QString::number(halfRtt, 'f', 1),
             target.toLocalTime().toString(QStringLiteral("HH:mm:ss.zzz")));

    QMessageBox box(this);
    box.setWindowTitle(L("确认强行对齐"));
    box.setIcon(QMessageBox::Question);
    box.setText(text);
    QPushButton *acceptButton = box.addButton(L("对齐到标准时间"), QMessageBox::AcceptRole);
    box.addButton(L("取消"), QMessageBox::RejectRole);
    box.exec();

    if (box.clickedButton() == acceptButton) {
        performSystemClockSet();
    } else {
        m_forceNote.clear();
        m_forceNoteLabel->hide();
        m_statusLabel->setText(L("已取消强行对齐，系统时钟未改动"));
    }
}

void MainWindow::performSystemClockSet()
{
    // 拨钟目标：当前本机时间 + 刚测出的时差。
    // 直接用刚测完的 offset，中间只隔了不到 1 ms，不再重新计时。
    const QDateTime target =
            QDateTime::currentDateTimeUtc().addMSecs(qRound64(m_offsetSec * 1000.0));

    QString error;
    if (TimeSetter::setSystemUtc(target, &error)) {
        const double beforeMs = m_offsetSec * 1000.0;
        m_forceNote = L("系统时钟已强行对齐：%1 UTC，本次修正 %2%3 ms")
                              .arg(target.toString(QStringLiteral("HH:mm:ss.zzz")),
                                   beforeMs >= 0 ? QStringLiteral("+") : QStringLiteral("-"),
                                   QString::number(std::fabs(beforeMs), 'f', 1));
        m_forceNoteLabel->setStyleSheet(QStringLiteral("color:%1;").arg(kGreen));
        m_offsetSec = 0.0;
        m_hasOffset = false;         // 等复核结果再显示新的时差
        m_lastCorrectedText.clear();
        updateOffsetView();
        // 0.4 秒后复核一次，确认残余误差
        QTimer::singleShot(400, this, &MainWindow::startSync);
    } else {
        m_forceNote = L("拨钟失败：%1").arg(error);
        m_forceNoteLabel->setStyleSheet(QStringLiteral("color:%1;").arg(kRed));
    }

    m_forceNoteLabel->setText(m_forceNote);
    m_forceNoteLabel->show();
    updateStatusView();
}

void MainWindow::onRequestFailed(const QString &reason)
{
    m_syncButton->setEnabled(true);
    m_forcePending = false;
    m_followPending = false;
    m_failText = L("测量失败：%1").arg(reason);
    m_secondsToNext = kFollowSeconds;
    updateStatusView();
}

void MainWindow::updateOffsetView()
{
    if (!m_hasOffset) {
        m_offsetLabel->setText(L("与 NTP 时差   —"));
        m_offsetLabel->setStyleSheet(QStringLiteral("color:%1;").arg(kDim));
        m_correctedLabel->setText(L("NTP 校准时间   --:--:--.--"));
        return;
    }

    const double ms = m_offsetSec * 1000.0;
    const double absMs = std::fabs(ms);

    QString note;
    const char *color = kGreen;
    if (absMs < 1.0) {
        note = L("基本一致");
    } else if (absMs <= 20.0) {
        note = ms > 0 ? L("本机偏慢") : L("本机偏快");
    } else if (absMs <= 100.0) {
        note = ms > 0 ? L("本机偏慢") : L("本机偏快");
        color = kAmber;
    } else {
        note = ms > 0 ? L("本机偏慢") : L("本机偏快");
        color = kRed;
    }

    m_offsetLabel->setText(L("与 NTP 时差   %1%2 ms   %3")
                           .arg(ms >= 0 ? QStringLiteral("+") : QStringLiteral("-"),
                                QString::number(absMs, 'f', 1),
                                note));
    m_offsetLabel->setStyleSheet(QStringLiteral("color:%1;").arg(QLatin1String(color)));

    m_lastCorrectedText.clear();   // 让下一次 tick 立即刷新校准时间
}

void MainWindow::updateStatusView()
{
    if (!m_failText.isEmpty()) {
        QString text = m_failText;
        if (m_followBox->isChecked())
            text += L("   %1 秒后重试").arg(m_secondsToNext);
        m_statusLabel->setStyleSheet(QStringLiteral("color:%1;").arg(kRed));
        m_statusLabel->setText(text);
        return;
    }

    m_statusLabel->setStyleSheet(QStringLiteral("color:%1;").arg(kDim));

    if (!m_hasOffset) {
        m_statusLabel->setText(L("正在等待 NTP 应答 …"));
        return;
    }

    QString text = L("服务器 %1   ·   往返时延 %2 ms   ·   %3 测量")
                       .arg(m_server,
                            QString::number(m_delaySec * 1000.0, 'f', 1),
                            m_lastSync.toString(QStringLiteral("HH:mm:ss")));
    if (m_followBox->isChecked())
        text += L("   ·   跟随中，%1 秒后再校").arg(m_secondsToNext);

    m_statusLabel->setText(text);
}
