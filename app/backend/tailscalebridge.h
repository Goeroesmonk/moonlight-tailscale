#pragma once

#include <QString>
#include <QProcess>
#include <QMutex>

// Runs tsbridge.exe (an embedded userspace Tailscale node: no TUN driver, no
// admin rights) and maps tailnet peer addresses to 127.0.0.1 forwarders that
// preserve port numbers. Enabled via QSettings "tailscale/enabled" or the
// MOONLIGHT_TAILSCALE=1 environment variable. Auth key: "tailscale/authkey"
// or TS_AUTHKEY; without one, a login URL is opened in the browser.
class TailscaleBridge
{
public:
    static TailscaleBridge* instance();

    // Returns the address to actually connect to. Unchanged unless Tailscale
    // mode is on and addr is a tailnet address (100.64.0.0/10, *.ts.net).
    QString mapAddress(const QString& addr, uint16_t httpPort);

    static bool isTailnetAddress(const QString& addr);
    static bool isWireGuardAddress(const QString& addr);
    static bool useWireGuard();
    bool isEnabled() const;
    void stop();

private:
    bool ensureStarted(const QString& peer, uint16_t httpPort);

    QProcess* m_Proc = nullptr;
    QString m_Peer;
    uint16_t m_Port = 0;
    QMutex m_Lock;
};
