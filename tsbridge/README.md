# tsbridge

Userspace Tailscale node used by this Moonlight fork. No admin rights, no TUN driver.

Build (Go 1.22+): `go build -ldflags "-s -w" -o tsbridge.exe .` and place `tsbridge.exe`
next to `Moonlight.exe`.

Enable: set env `MOONLIGHT_TAILSCALE=1`, or registry/QSettings `tailscale/enabled=true`
(and optionally `tailscale/authkey`). On first run without an auth key a Tailscale
login page opens in your browser. Add the host by its tailnet IP (100.x.y.z) or `*.ts.net` name.

Limitation: ports are forwarded 1:1 on 127.0.0.1, so one tailnet host at a time and
no local Sunshine on the same ports.
