#include "tailscalebridge.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QHostAddress>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QDeadlineTimer>
#include <QDebug>
#include <QFile>

TailscaleBridge* TailscaleBridge::instance()
{
    static TailscaleBridge s;
    return &s;
}

bool TailscaleBridge::isEnabled() const
{
    return qEnvironmentVariableIntValue("MOONLIGHT_TAILSCALE") == 1 ||
           QSettings().value("tailscale/enabled", false).toBool();
}

bool TailscaleBridge::isTailnetAddress(const QString& addr)
{
    if (addr.endsWith(".ts.net", Qt::CaseInsensitive)) {
        return true;
    }
    QHostAddress a(addr);
    if (!a.isNull()) {
        return a.protocol() == QAbstractSocket::IPv4Protocol &&
               a.isInSubnet(QHostAddress("100.64.0.0"), 10);
    }
    // Bare MagicDNS short name such as "hd-pc-thomas" (no dots, not an IP literal)
    return !addr.contains('.') && !addr.contains(':');
}

bool TailscaleBridge::useWireGuard()
{
    return QSettings().value("tailscale/mode", "tailscale").toString() == "wireguard";
}

// True if addr is an IP inside a non-default AllowedIPs range of the WireGuard config.
bool TailscaleBridge::isWireGuardAddress(const QString& addr)
{
    QHostAddress a(addr);
    if (a.isNull()) {
        return false;
    }
    QFile f(QSettings().value("tailscale/wgconf").toString());
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }
    while (!f.atEnd()) {
        QString line = QString::fromUtf8(f.readLine()).section('#', 0, 0).trimmed();
        if (!line.startsWith("allowedips", Qt::CaseInsensitive)) continue;
        for (const QString& part : line.section('=', 1).split(',')) {
            QPair<QHostAddress, int> net = QHostAddress::parseSubnet(part.trimmed());
            if (net.second > 0 && a.isInSubnet(net)) {
                return true;
            }
        }
    }
    return false;
}

QString TailscaleBridge::mapAddress(const QString& addr, uint16_t httpPort)
{
    bool wg = useWireGuard();
    if (!isEnabled() || !(wg ? isWireGuardAddress(addr) : isTailnetAddress(addr))) {
        qInfo() << "Tailscale: not mapping" << addr << "(enabled:" << isEnabled()
                << ", tailnet address:" << isTailnetAddress(addr) << ")";
        return addr;
    }
    return ensureStarted(addr, httpPort) ? QStringLiteral("127.0.0.1") : addr;
}

bool TailscaleBridge::ensureStarted(const QString& peer, uint16_t httpPort)
{
    QMutexLocker locker(&m_Lock);

    if (m_Proc && m_Proc->state() == QProcess::Running && m_Peer == peer && m_Port == httpPort) {
        return true;
    }
    stop();

    QString exe = QCoreApplication::applicationDirPath() + "/tsbridge.exe";
    QString stateDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/tailscale";
    QDir().mkpath(stateDir);

    m_Proc = new QProcess();
    m_Proc->setProcessChannelMode(QProcess::MergedChannels);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    QString key = QSettings().value("tailscale/authkey").toString();
    if (!key.isEmpty()) {
        env.insert("TS_AUTHKEY", key);
    }
    m_Proc->setProcessEnvironment(env);
    qInfo() << "Tailscale: starting" << exe << "for peer" << peer << "state dir" << stateDir;
    QStringList args = {"-statedir", stateDir, "-peer", peer, "-baseport", QString::number(httpPort)};
    if (useWireGuard()) {
        args << "-wgconf" << QSettings().value("tailscale/wgconf").toString();
    }
    m_Proc->start(exe, args);
    if (!m_Proc->waitForStarted(5000)) {
        qWarning() << "Tailscale: failed to start" << exe << "-" << m_Proc->errorString()
                   << "(is tsbridge.exe next to Moonlight.exe?)";
        delete m_Proc; m_Proc = nullptr;
        return false;
    }

    // Allow time for interactive browser login on first run.
    QDeadlineTimer deadline(180000);
    QByteArray buf;
    bool openedUrl = false;
    while (!deadline.hasExpired()) {
        m_Proc->waitForReadyRead(500);
        QByteArray chunk = m_Proc->readAll();
        if (!chunk.isEmpty()) {
            qInfo().noquote() << "Tailscale:" << QString::fromUtf8(chunk).trimmed();
        }
        buf += chunk;
        if (!openedUrl) {
            int i = buf.indexOf("https://login.tailscale.com/");
            if (i >= 0) {
                int j = i;
                while (j < buf.size() && !isspace((unsigned char)buf[j])) j++;
                QDesktopServices::openUrl(QUrl(QString::fromUtf8(buf.mid(i, j - i))));
                openedUrl = true;
            }
        }
        if (buf.contains("READY")) {
            m_Peer = peer; m_Port = httpPort;
            qInfo() << "Tailscale: bridge ready, using 127.0.0.1 for" << peer;
            return true;
        }
        if (m_Proc->state() != QProcess::Running) break;
    }
    qWarning() << "Tailscale: bridge did not become ready (timed out or exited); output was:"
               << QString::fromUtf8(buf).trimmed();
    delete m_Proc; m_Proc = nullptr;
    return false;
}

void TailscaleBridge::stop()
{
    if (m_Proc) {
        m_Proc->closeWriteChannel(); // tsbridge exits when stdin closes
        if (!m_Proc->waitForFinished(2000)) m_Proc->kill();
        delete m_Proc;
        m_Proc = nullptr;
    }
}
