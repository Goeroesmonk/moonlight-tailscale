#include "tailscalebridge.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QHostAddress>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QDeadlineTimer>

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
    return !a.isNull() && a.protocol() == QAbstractSocket::IPv4Protocol &&
           a.isInSubnet(QHostAddress("100.64.0.0"), 10);
}

QString TailscaleBridge::mapAddress(const QString& addr, uint16_t httpPort)
{
    if (!isEnabled() || !isTailnetAddress(addr)) {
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
#ifndef Q_OS_WIN
    exe = QCoreApplication::applicationDirPath() + "/tsbridge";
#endif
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
    m_Proc->start(exe, {"-statedir", stateDir, "-peer", peer, "-baseport", QString::number(httpPort)});
    if (!m_Proc->waitForStarted(5000)) {
        delete m_Proc; m_Proc = nullptr;
        return false;
    }

    // Allow time for interactive browser login on first run.
    QDeadlineTimer deadline(180000);
    QByteArray buf;
    bool openedUrl = false;
    while (!deadline.hasExpired()) {
        m_Proc->waitForReadyRead(500);
        buf += m_Proc->readAll();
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
            return true;
        }
        if (m_Proc->state() != QProcess::Running) break;
    }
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
