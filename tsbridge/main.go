// tsbridge: userspace Tailscale node (no admin, no TUN) that exposes a
// tailnet peer's Moonlight/Sunshine ports on 127.0.0.1 with identical port numbers.
package main

import (
	"context"
	"flag"
	"fmt"
	"io"
	"net"
	"os"
	"sync"
	"time"

	"tailscale.com/tsnet"
)

func say(f string, a ...any) { fmt.Printf(f+"\n", a...) }

func main() {
	stateDir := flag.String("statedir", "", "state directory")
	hostname := flag.String("hostname", "moonlight-qt", "tailnet hostname")
	peer := flag.String("peer", "", "tailnet peer IP or MagicDNS name")
	wgconf := flag.String("wgconf", "", "WireGuard .conf file (use plain WireGuard instead of Tailscale)")
	base := flag.Int("baseport", 47989, "host HTTP base port")
	flag.Parse()
	if *peer == "" || (*stateDir == "" && *wgconf == "") {
		fmt.Fprintln(os.Stderr, "usage: tsbridge (-statedir D | -wgconf FILE) -peer HOST [-baseport 47989]")
		os.Exit(2)
	}
	var dial dialer
	if *wgconf != "" {
		d, closeFn, err := startWireGuard(*wgconf)
		if err != nil {
			say("ERROR wireguard: %v", err)
			os.Exit(1)
		}
		defer closeFn()
		dial = d
		say("LOG WireGuard tunnel up")
	} else {
		s := &tsnet.Server{Dir: *stateDir, Hostname: *hostname, AuthKey: os.Getenv("TS_AUTHKEY"),
			UserLogf: func(f string, a ...any) { say("LOG "+f, a...) }}
		defer s.Close()
		ctx, cancel := context.WithTimeout(context.Background(), 5*time.Minute)
		if _, err := s.Up(ctx); err != nil {
			say("ERROR %v", err)
			os.Exit(1)
		}
		cancel()
		dial = s.Dial
	}

	// Port layout relative to HTTP port (default 47989): https -5, video +9,
	// control +10, audio +11, mic +13, rtsp 48010 (= base+21).
	tcp := []int{*base - 5, *base, *base + 21}
	udp := []int{*base + 9, *base + 10, *base + 11, *base + 13}
	for _, p := range tcp {
		go forwardTCP(dial, *peer, p)
	}
	for _, p := range udp {
		go forwardUDP(dial, *peer, p)
	}
	time.Sleep(300 * time.Millisecond)
	say("READY")
	io.Copy(io.Discard, os.Stdin) // exit when parent closes stdin
}

func forwardTCP(dial dialer, peer string, port int) {
	l, err := net.Listen("tcp", fmt.Sprintf("127.0.0.1:%d", port))
	if err != nil {
		say("ERROR listen tcp %d: %v", port, err)
		return
	}
	for {
		c, err := l.Accept()
		if err != nil {
			return
		}
		go func() {
			defer c.Close()
			ctx, cancel := context.WithTimeout(context.Background(), 4*time.Second)
			r, err := dial(ctx, "tcp", fmt.Sprintf("%s:%d", peer, port))
			cancel()
			if err != nil {
				say("LOG tcp dial %s:%d failed: %v", peer, port, err)
				return
			}
			defer r.Close()
			go io.Copy(r, c)
			io.Copy(c, r)
		}()
	}
}

func forwardUDP(dial dialer, peer string, port int) {
	pc, err := net.ListenPacket("udp", fmt.Sprintf("127.0.0.1:%d", port))
	if err != nil {
		say("ERROR listen udp %d: %v", port, err)
		return
	}
	var mu sync.Mutex
	conns := map[string]net.Conn{}
	buf := make([]byte, 65535)
	for {
		n, src, err := pc.ReadFrom(buf)
		if err != nil {
			return
		}
		mu.Lock()
		rc := conns[src.String()]
		if rc == nil {
			rc, err = dial(context.Background(), "udp", fmt.Sprintf("%s:%d", peer, port))
			if err != nil {
				mu.Unlock()
				continue
			}
			conns[src.String()] = rc
			go func(rc net.Conn, src net.Addr) {
				b := make([]byte, 65535)
				for {
					rc.SetReadDeadline(time.Now().Add(2 * time.Minute))
					n, err := rc.Read(b)
					if err != nil {
						mu.Lock()
						delete(conns, src.String())
						mu.Unlock()
						rc.Close()
						return
					}
					pc.WriteTo(b[:n], src)
				}
			}(rc, src)
		}
		mu.Unlock()
		rc.Write(buf[:n])
	}
}
