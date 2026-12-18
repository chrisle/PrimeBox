// Command dual-os-helper is the loopback-only helper for the official EngineX
// "Dual OS Switch" Mod (#482). One static Go binary per architecture
// (linux/arm GOARM=7, linux/arm64), stdlib only, zero external runtime deps.
//
//	dual-os-helper serve|health|health-once|stop
package main

import (
	"bufio"
	"bytes"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"mime"
	"net"
	"net/textproto"
	"os"
	"os/signal"
	"path/filepath"
	"strconv"
	"strings"
	"syscall"
	"time"
)

const defaultAddr = "127.0.0.1:17847"

func helperAddr() string {
	if v := strings.TrimSpace(os.Getenv("ENGINEX_DUAL_OS_ADDR")); v != "" {
		return v
	}
	return defaultAddr
}

func stateDir() string {
	base := strings.TrimSpace(os.Getenv("ENGINEX_MOD_STATE"))
	if base == "" {
		base = "/data/enginex/mods-state"
	}
	base, _ = filepath.Abs(base)
	if r, err := filepath.EvalSymlinks(base); err == nil {
		base = r
	}
	return filepath.Join(base, "dual-os-switch")
}

func main() {
	os.Exit(run(os.Args[1:], os.Stderr))
}

func run(args []string, stderr io.Writer) int {
	fail := func(format string, a ...any) int {
		fmt.Fprintf(stderr, format+"\n", a...)
		return 1
	}
	cmd := "serve"
	if len(args) > 0 {
		cmd = args[0]
	}
	addr := helperAddr()
	sdir := stateDir()
	switch cmd {
	case "serve":
		if err := serve(addr, sdir); err != nil {
			return fail("%v", err)
		}
		return 0
	case "health-once":
		if !probeHealth(addr, 1) {
			return 1
		}
		return 0
	case "health":
		if !probeHealth(addr, 30) {
			return fail("dual-os-helper did not respond on %s", addr)
		}
		return 0
	case "stop":
		if err := stopHelper(filepath.Join(sdir, "helper.pid")); err != nil {
			return fail("%v", err)
		}
		return 0
	default:
		return fail("usage: dual-os-helper serve|health|health-once|stop")
	}
}

func probeHealth(addr string, tries int) bool {
	for i := 0; i < tries; i++ {
		c, err := net.DialTimeout("tcp", addr, 250*time.Millisecond)
		if err == nil {
			_ = c.SetDeadline(time.Now().Add(500 * time.Millisecond))
			_, _ = fmt.Fprintf(c, "GET /status HTTP/1.0\r\nHost: %s\r\n\r\n", addr)
			line, _ := bufio.NewReader(c).ReadString('\n')
			_ = c.Close()
			if strings.HasPrefix(line, "HTTP/1.0 200") || strings.HasPrefix(line, "HTTP/1.1 200") {
				return true
			}
		}
		if i+1 < tries {
			time.Sleep(100 * time.Millisecond)
		}
	}
	return false
}

func ownHelper(argv [][]byte) bool {
	hasBin, hasServe := false, false
	for _, a := range argv {
		s := string(a)
		if strings.HasPrefix(filepath.Base(s), "dual-os-helper") {
			hasBin = true
		}
		if s == "serve" {
			hasServe = true
		}
	}
	return hasBin && hasServe
}

func stopHelper(pidPath string) error {
	raw, err := os.ReadFile(pidPath)
	if err != nil {
		if errors.Is(err, os.ErrNotExist) {
			return nil
		}
		return err
	}
	pid, err := strconv.Atoi(strings.TrimSpace(string(raw)))
	if err != nil || pid <= 1 {
		_ = os.Remove(pidPath)
		return nil
	}
	proc := fmt.Sprintf("/proc/%d", pid)
	cmdline, err := os.ReadFile(proc + "/cmdline")
	if err == nil && ownHelper(bytes.Split(cmdline, []byte{0})) {
		_ = syscall.Kill(pid, syscall.SIGTERM)
		stopped := false
		for i := 0; i < 30; i++ {
			stat, serr := os.ReadFile(proc + "/stat")
			if serr != nil {
				stopped = true
				break
			}
			if _, rest, ok := strings.Cut(string(stat), ") "); ok && strings.HasPrefix(rest, "Z") {
				stopped = true
				break
			}
			time.Sleep(100 * time.Millisecond)
		}
		if !stopped {
			_ = syscall.Kill(pid, syscall.SIGKILL)
		}
	}
	if err := os.Remove(pidPath); err != nil && !errors.Is(err, os.ErrNotExist) {
		return err
	}
	return nil
}

func serve(addr, sdir string) error {
	ln, err := net.Listen("tcp", addr)
	if err != nil {
		return err
	}
	_, port, _ := net.SplitHostPort(ln.Addr().String())
	feat, err := newController(sdir)
	if err != nil {
		_ = ln.Close()
		return err
	}
	sig := make(chan os.Signal, 1)
	signal.Notify(sig, syscall.SIGTERM, syscall.SIGINT)
	go func() {
		<-sig
		_ = ln.Close()
	}()
	h := httpHandler{port: port, ctrl: feat}
	for {
		conn, err := ln.Accept()
		if err != nil {
			if errors.Is(err, net.ErrClosed) {
				break
			}
			continue
		}
		// Handle each request in its own goroutine so status polls stay responsive
		// while a start/stop transition is in flight.
		go h.handle(conn)
	}
	feat.Close()
	return nil
}

type httpHandler struct {
	port string
	ctrl *controller
}

var httpStatusText = map[int]string{
	200: "OK",
	400: "Bad Request",
	403: "Forbidden",
	404: "Not Found",
	500: "Internal Server Error",
	501: "Not Implemented",
}

func writeJSON(w io.Writer, code int, value any) {
	if conn, ok := w.(net.Conn); ok {
		_ = conn.SetWriteDeadline(time.Now().Add(5 * time.Second))
	}
	blob, err := json.Marshal(value)
	if err != nil {
		code, blob = 500, []byte(`{"error":"unencodable status"}`)
	}
	fmt.Fprintf(w, "HTTP/1.0 %d %s\r\nContent-Type: application/json\r\nCache-Control: no-store\r\nContent-Length: %d\r\nConnection: close\r\n\r\n", code, httpStatusText[code], len(blob))
	_, _ = w.Write(blob)
}

func (h httpHandler) allowed(hdr textproto.MIMEHeader) bool {
	host := hdr.Get("Host")
	if host != "127.0.0.1:"+h.port && host != "localhost:"+h.port {
		return false
	}
	origin := hdr.Get("Origin")
	return origin == "" || origin == "null" || origin == "http://127.0.0.1:"+h.port || origin == "http://localhost:"+h.port
}

func (h httpHandler) handle(conn net.Conn) {
	defer conn.Close()
	_ = conn.SetReadDeadline(time.Now().Add(5 * time.Second))
	r := bufio.NewReader(conn)
	tp := textproto.NewReader(r)
	line, err := tp.ReadLine()
	if err != nil {
		return
	}
	parts := strings.Fields(line)
	if len(parts) != 3 {
		writeJSON(conn, 400, map[string]string{"error": "bad request line"})
		return
	}
	method, target := parts[0], parts[1]
	hdr, err := tp.ReadMIMEHeader()
	if err != nil {
		writeJSON(conn, 400, map[string]string{"error": "bad headers"})
		return
	}
	if !h.allowed(hdr) {
		writeJSON(conn, 403, map[string]string{"error": "local requests only"})
		return
	}
	switch method {
	case "GET":
		path, _, _ := strings.Cut(target, "?")
		path, _, _ = strings.Cut(path, "#")
		if path != "/status" {
			writeJSON(conn, 404, map[string]string{"error": "unknown endpoint"})
			return
		}
		writeJSON(conn, 200, h.ctrl.Status())
	case "POST":
		if target != "/action" {
			writeJSON(conn, 404, map[string]string{"error": "unknown endpoint"})
			return
		}
		size, err := strconv.Atoi(strings.TrimSpace(hdr.Get("Content-Length")))
		ctype, _, _ := mime.ParseMediaType(hdr.Get("Content-Type"))
		if hdr.Get("Content-Type") == "" {
			ctype = "text/plain"
		}
		if err != nil || size <= 0 || size > 65536 || ctype != "application/json" {
			writeJSON(conn, 400, map[string]string{"error": "expected a JSON body of 1..65536 bytes"})
			return
		}
		body := make([]byte, size)
		if _, err := io.ReadFull(r, body); err != nil {
			writeJSON(conn, 400, map[string]string{"error": err.Error()})
			return
		}
		var req actionRequest
		dec := json.NewDecoder(bytes.NewReader(body))
		dec.DisallowUnknownFields()
		if err := dec.Decode(&req); err != nil {
			writeJSON(conn, 400, map[string]string{"error": "invalid JSON request"})
			return
		}
		var trailing struct{}
		if err := dec.Decode(&trailing); !errors.Is(err, io.EOF) {
			writeJSON(conn, 400, map[string]string{"error": "invalid JSON request"})
			return
		}
		res, err := h.ctrl.Action(req)
		if err != nil {
			code := 500
			if errors.Is(err, errBadRequest) {
				code = 400
			}
			writeJSON(conn, code, map[string]string{"error": err.Error()})
			return
		}
		writeJSON(conn, 200, res)
	default:
		writeJSON(conn, 501, map[string]string{"error": "unsupported method"})
	}
}
