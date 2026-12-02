package main

import (
	"bufio"
	"context"
	"encoding/base64"
	"encoding/hex"
	"fmt"
	"net"
	"net/netip"
	"os"
	"strconv"
	"strings"
	"time"

	"golang.zx2c4.com/wireguard/conn"
	"golang.zx2c4.com/wireguard/device"
	"golang.zx2c4.com/wireguard/tun/netstack"
)

type dialer func(ctx context.Context, network, addr string) (net.Conn, error)

func b64hex(s string) (string, error) {
	b, err := base64.StdEncoding.DecodeString(strings.TrimSpace(s))
	if err != nil || len(b) != 32 {
		return "", fmt.Errorf("invalid key")
	}
	return hex.EncodeToString(b), nil
}

// startWireGuard brings up a userspace WireGuard tunnel (no TUN driver, no admin)
// from a standard wg-quick style .conf file.
func startWireGuard(path string) (dialer, func(), error) {
	f, err := os.Open(path)
	if err != nil {
		return nil, nil, err
	}
	defer f.Close()

	var addrs, dns []netip.Addr
	mtu := 1280
	var uapi strings.Builder
	section := ""
	sc := bufio.NewScanner(f)
	for sc.Scan() {
		line := strings.TrimSpace(strings.TrimPrefix(sc.Text(), "\ufeff"))
		if i := strings.Index(line, "#"); i >= 0 {
			line = strings.TrimSpace(line[:i])
		}
		if line == "" {
			continue
		}
		if strings.HasPrefix(line, "[") {
			section = strings.ToLower(strings.Trim(line, "[] "))
			if section == "peer" {
				uapi.WriteString("") // peers appended below as they are encountered
			}
			continue
		}
		k, v, ok := strings.Cut(line, "=")
		if !ok {
			continue
		}
		k, v = strings.ToLower(strings.TrimSpace(k)), strings.TrimSpace(v)
		switch section {
		case "interface":
			switch k {
			case "privatekey":
				h, err := b64hex(v)
				if err != nil {
					return nil, nil, fmt.Errorf("PrivateKey: %w", err)
				}
				uapi.WriteString("private_key=" + h + "\n")
			case "address":
				for _, a := range strings.Split(v, ",") {
					p, err := netip.ParsePrefix(strings.TrimSpace(a))
					if err != nil {
						ip, err2 := netip.ParseAddr(strings.TrimSpace(a))
						if err2 != nil {
							return nil, nil, fmt.Errorf("Address: %w", err)
						}
						addrs = append(addrs, ip)
						continue
					}
					addrs = append(addrs, p.Addr())
				}
			case "dns":
				for _, a := range strings.Split(v, ",") {
					if ip, err := netip.ParseAddr(strings.TrimSpace(a)); err == nil {
						dns = append(dns, ip)
					}
				}
			case "mtu":
				if n, err := strconv.Atoi(v); err == nil {
					mtu = n
				}
			}
		case "peer":
			switch k {
			case "publickey":
				h, err := b64hex(v)
				if err != nil {
					return nil, nil, fmt.Errorf("PublicKey: %w", err)
				}
				uapi.WriteString("public_key=" + h + "\n")
			case "presharedkey":
				h, err := b64hex(v)
				if err != nil {
					return nil, nil, fmt.Errorf("PresharedKey: %w", err)
				}
				uapi.WriteString("preshared_key=" + h + "\n")
			case "endpoint":
				ua, err := net.ResolveUDPAddr("udp", v)
				if err != nil {
					return nil, nil, fmt.Errorf("Endpoint %q: %w", v, err)
				}
				uapi.WriteString("endpoint=" + ua.String() + "\n")
			case "allowedips":
				for _, a := range strings.Split(v, ",") {
					uapi.WriteString("allowed_ip=" + strings.TrimSpace(a) + "\n")
				}
			case "persistentkeepalive":
				uapi.WriteString("persistent_keepalive_interval=" + v + "\n")
			}
		}
	}
	if len(addrs) == 0 {
		return nil, nil, fmt.Errorf("config has no [Interface] Address")
	}
	if len(dns) == 0 {
		dns = []netip.Addr{netip.MustParseAddr("1.1.1.1")}
	}

	tun, tnet, err := netstack.CreateNetTUN(addrs, dns, mtu)
	if err != nil {
		return nil, nil, err
	}
	logger := &device.Logger{
		Verbosef: func(f string, a ...any) { say("WG "+f, a...) },
		Errorf:   func(f string, a ...any) { say("WG ERROR "+f, a...) },
	}
	dev := device.NewDevice(tun, conn.NewDefaultBind(), logger)
	if err := dev.IpcSet(uapi.String()); err != nil {
		dev.Close()
		return nil, nil, err
	}
	if err := dev.Up(); err != nil {
		dev.Close()
		return nil, nil, err
	}
	go watchHandshake(dev)
	return tnet.DialContext, dev.Close, nil
}

// watchHandshake reports whether the tunnel actually completed a handshake.
func watchHandshake(dev *device.Device) {
	for i := 0; i < 60; i++ {
		time.Sleep(time.Second)
		st, err := dev.IpcGet()
		if err != nil {
			continue
		}
		for _, l := range strings.Split(st, "\n") {
			if strings.HasPrefix(l, "last_handshake_time_sec=") && strings.TrimPrefix(l, "last_handshake_time_sec=") != "0" {
				say("LOG WireGuard handshake OK after %ds", i+1)
				return
			}
		}
	}
	say("LOG WireGuard NO handshake after 60s: endpoint unreachable (UDP port blocked?), wrong keys, or server not answering")
}
