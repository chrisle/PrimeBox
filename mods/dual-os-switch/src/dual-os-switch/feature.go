package main

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"strconv"
	"strings"
	"sync"
	"syscall"
	"time"
	"unicode/utf8"
)

const (
	defaultRKBDir           = "/data/enginex/rkb"
	defaultRunDir           = "/run/enginex"
	defaultSwitchBin        = "/usr/local/bin/enginex-rkb-switch"
	defaultBootAskSec       = 10
	defaultBootAutoDelaySec = 5
	switchActionTimeout     = 45 * time.Second
)

var errBadRequest = errors.New("bad request")

func badReq(format string, a ...any) error {
	return fmt.Errorf("%w: %s", errBadRequest, fmt.Sprintf(format, a...))
}

type config struct {
	BootMode       string `json:"bootMode"`
	BootTimeoutSec int    `json:"bootTimeoutSec,omitempty"`
	BootModel      string `json:"bootModel,omitempty"`
}

type statusResponse struct {
	ModEnabled        bool   `json:"modEnabled"`
	Installed         bool   `json:"installed"`
	Active            bool   `json:"active"`
	Target            string `json:"target"`
	Name              string `json:"name"`
	BootMode          string `json:"bootMode"`
	BootPromptPending bool   `json:"bootPromptPending"`
	BootCountdownSec  int    `json:"bootCountdownSec"`
	BootAutoPending   bool   `json:"bootAutoPending"`
	ValidationError   string `json:"validationError,omitempty"`
	LastError         string `json:"lastError,omitempty"`
	RuntimeDir        string `json:"runtimeDir"`
	HasStopHook       bool   `json:"hasStopHook"`
	// 1.1.0 additions (ignored by 1.0.0 clients).
	Models        []runtimeModel `json:"models"`
	SelectedModel string         `json:"selectedModel"`
	BootModel     string         `json:"bootModel"`
}

type claimPromptResponse struct {
	Show         bool           `json:"show"`
	Name         string         `json:"name"`
	Target       string         `json:"target"`
	CountdownSec int            `json:"countdownSec"`
	Models       []runtimeModel `json:"models,omitempty"`
	BootModel    string         `json:"bootModel,omitempty"`
}

type actionRequest struct {
	Action   string `json:"action"`
	BootMode string `json:"bootMode,omitempty"`
	Model    string `json:"model,omitempty"`
}

type controller struct {
	stateDir  string
	rkbDir    string
	runDir    string
	switchBin string
	runner    func(ctx context.Context, arg string) ([]byte, error)
	autoDelay time.Duration

	mu        sync.Mutex
	actionMu  sync.Mutex
	cfg       config
	lastError string
	autoTimer *time.Timer
	autoLive  bool
	closed    bool
}

func envOr(key, fallback string) string {
	if v := strings.TrimSpace(os.Getenv(key)); v != "" {
		return v
	}
	return fallback
}

func newController(stateDir string) (*controller, error) {
	delaySec := defaultBootAutoDelaySec
	if raw := strings.TrimSpace(os.Getenv("ENGINEX_DUAL_OS_BOOT_DELAY_SEC")); raw != "" {
		if n, err := strconv.Atoi(raw); err == nil && n >= 0 && n <= 60 {
			delaySec = n
		}
	}
	c := &controller{
		stateDir:  stateDir,
		rkbDir:    envOr("ENGINEX_RKB_DIR", defaultRKBDir),
		runDir:    envOr("ENGINEX_RKB_RUN_DIR", defaultRunDir),
		switchBin: envOr("ENGINEX_RKB_SWITCH_BIN", defaultSwitchBin),
		autoDelay: time.Duration(delaySec) * time.Second,
		cfg:       config{BootMode: "enginex", BootTimeoutSec: defaultBootAskSec},
	}
	c.loadConfig()
	c.maybeScheduleBootAuto()
	return c, nil
}

func (c *controller) Close() {
	c.mu.Lock()
	c.closed = true
	if c.autoTimer != nil {
		c.autoTimer.Stop()
		c.autoTimer = nil
	}
	c.autoLive = false
	c.mu.Unlock()
}

func (c *controller) configPath() string {
	return filepath.Join(c.stateDir, "config.json")
}

func (c *controller) activeMarker() string {
	return filepath.Join(c.runDir, "rkb-active")
}

func (c *controller) bootSeenMarker() string {
	return filepath.Join(c.runDir, "dual-os-boot-seen")
}

func (c *controller) bootAttemptedMarker() string {
	return filepath.Join(c.runDir, "dual-os-boot-attempted")
}

func normalizeBootMode(m string) string {
	switch strings.TrimSpace(m) {
	case "enginex", "ask", "runtime":
		return strings.TrimSpace(m)
	default:
		return "enginex"
	}
}

func (c *controller) loadConfig() {
	raw, err := os.ReadFile(c.configPath())
	if err != nil {
		return
	}
	var loaded config
	if json.Unmarshal(raw, &loaded) != nil {
		return
	}
	c.cfg.BootMode = normalizeBootMode(loaded.BootMode)
	c.cfg.BootModel = normalizeModelID(loaded.BootModel)
	if loaded.BootTimeoutSec >= 5 && loaded.BootTimeoutSec <= 30 {
		c.cfg.BootTimeoutSec = loaded.BootTimeoutSec
	} else {
		c.cfg.BootTimeoutSec = defaultBootAskSec
	}
}

func (c *controller) saveConfigLocked() error {
	if err := os.MkdirAll(c.stateDir, 0755); err != nil {
		return err
	}
	blob, err := json.MarshalIndent(c.cfg, "", "  ")
	if err != nil {
		return err
	}
	blob = append(blob, '\n')
	tmp := c.configPath() + ".tmp"
	if err := os.WriteFile(tmp, blob, 0600); err != nil {
		return err
	}
	return os.Rename(tmp, c.configPath())
}

func (c *controller) markBootFile(path string) {
	if err := os.MkdirAll(c.runDir, 0755); err != nil {
		return
	}
	tmp := fmt.Sprintf("%s.%d", path, os.Getpid())
	if os.WriteFile(tmp, []byte("1\n"), 0644) == nil {
		_ = os.Rename(tmp, path)
	}
}

func regularFileExists(path string) bool {
	fi, err := os.Lstat(path)
	return err == nil && fi.Mode().IsRegular()
}

// maybeScheduleBootAuto handles optional bootMode="runtime": triggers at most
// once per boot (guarded by tmpfs /run/enginex/dual-os-boot-attempted), after a
// cancellable grace delay, so a failing runtime never crash-loops.
func (c *controller) maybeScheduleBootAuto() {
	c.mu.Lock()
	defer c.mu.Unlock()
	if c.closed || c.cfg.BootMode != "runtime" {
		return
	}
	if regularFileExists(c.bootAttemptedMarker()) || regularFileExists(c.activeMarker()) {
		return
	}
	if _, _, _, err := c.validateRuntime(); err != nil {
		return
	}
	c.autoLive = true
	c.autoTimer = time.AfterFunc(c.autoDelay, func() {
		c.runBootAuto()
	})
}

func (c *controller) runBootAuto() {
	c.mu.Lock()
	if c.closed || !c.autoLive || c.cfg.BootMode != "runtime" {
		c.autoLive = false
		c.mu.Unlock()
		return
	}
	c.autoLive = false
	c.autoTimer = nil
	if regularFileExists(c.bootAttemptedMarker()) || regularFileExists(c.activeMarker()) {
		c.mu.Unlock()
		return
	}
	// Mark attempted BEFORE starting so a crash or exit never loops on this boot.
	c.markBootFile(c.bootAttemptedMarker())
	c.markBootFile(c.bootSeenMarker())
	bootModel := c.cfg.BootModel
	c.mu.Unlock()

	c.actionMu.Lock()
	defer c.actionMu.Unlock()
	if _, _, _, err := c.validateRuntime(); err != nil {
		c.setLastError("boot auto-switch refused: " + err.Error())
		return
	}
	// Boot the remembered model only if the installed runtime still offers it.
	if bootModel != "" && hasModel(readMetaModels(c.rkbDir), bootModel) {
		if err := c.writeModelMarker(bootModel); err != nil {
			c.setLastError("boot auto-switch: cannot record model: " + err.Error())
			return
		}
	} else {
		c.clearModelMarker()
	}
	ctx, cancel := context.WithTimeout(context.Background(), switchActionTimeout)
	defer cancel()
	if out, err := c.runSwitch(ctx, "start"); err != nil {
		c.clearModelMarker()
		msg := strings.TrimSpace(string(out))
		if msg == "" {
			msg = err.Error()
		}
		c.setLastError("boot auto-switch failed (restored EngineX): " + msg)
	}
}

func (c *controller) setLastError(msg string) {
	c.mu.Lock()
	c.lastError = msg
	c.mu.Unlock()
}

func safeDirPath(p string) bool {
	if p == "" || !strings.HasPrefix(p, "/") || strings.Contains(p, "..") {
		return false
	}
	clean := filepath.Clean(p)
	for _, bad := range []string{"/", "/boot", "/dev", "/etc", "/bin", "/sbin", "/usr", "/lib", "/sys", "/proc"} {
		if clean == bad || strings.HasPrefix(clean, bad+"/") {
			return false
		}
	}
	return true
}

func checkOwnerAndMode(fi os.FileInfo) error {
	if fi.Mode().Perm()&0o022 != 0 {
		return errors.New("must not be group- or world-writable")
	}
	if os.Geteuid() == 0 {
		if st, ok := fi.Sys().(*syscall.Stat_t); ok && st.Uid != 0 {
			return errors.New("must be owned by root")
		}
	}
	return nil
}

func validateRegularExec(dir, base string) error {
	if !safeDirPath(dir) {
		return errors.New("unsafe runtime directory path")
	}
	dirInfo, err := os.Lstat(dir)
	if err != nil {
		return fmt.Errorf("runtime directory missing: %s", dir)
	}
	if dirInfo.Mode()&os.ModeSymlink != 0 || !dirInfo.IsDir() {
		return errors.New("runtime directory must be a real directory (not a symlink)")
	}
	if err := checkOwnerAndMode(dirInfo); err != nil {
		return fmt.Errorf("runtime directory %v", err)
	}
	filePath := filepath.Join(dir, base)
	fileInfo, err := os.Lstat(filePath)
	if err != nil {
		return fmt.Errorf("%s not found in %s", base, dir)
	}
	if fileInfo.Mode()&os.ModeSymlink != 0 || !fileInfo.Mode().IsRegular() {
		return fmt.Errorf("%s must be a regular file (not a symlink)", base)
	}
	if fileInfo.Mode().Perm()&0o111 == 0 {
		return fmt.Errorf("%s must be executable (chmod 0755)", base)
	}
	if err := checkOwnerAndMode(fileInfo); err != nil {
		return fmt.Errorf("%s %v", base, err)
	}
	realDir, err := filepath.EvalSymlinks(dir)
	if err != nil {
		return fmt.Errorf("cannot resolve runtime directory: %v", err)
	}
	realFile, err := filepath.EvalSymlinks(filePath)
	if err != nil {
		return fmt.Errorf("cannot resolve %s: %v", base, err)
	}
	if realFile != filepath.Join(realDir, base) {
		return fmt.Errorf("%s escapes runtime directory", base)
	}
	return nil
}

func sanitizeDisplayName(s string) string {
	var b strings.Builder
	count := 0
	for i := 0; i < len(s) && count < 48; {
		r, sz := utf8.DecodeRuneInString(s[i:])
		if r == utf8.RuneError && sz == 1 {
			i++
			continue
		}
		i += sz
		if r < 0x20 || r == 0x7f || r == '"' || r == '\\' {
			continue
		}
		b.WriteRune(r)
		count++
	}
	return strings.TrimSpace(b.String())
}

func defaultNameForTarget(target string) string {
	switch target {
	case "cdj3000":
		return "CDJ-3000"
	case "xdj-az":
		return "XDJ-AZ"
	case "xdj-rx3":
		return "XDJ-RX3"
	case "dualboot":
		return "DualBoot Engine Prime4"
	default:
		return "RKB System"
	}
}

func readMetaJSON(dir string) (target, name string) {
	target = "rkb"
	metaPath := filepath.Join(dir, "meta.json")
	fi, err := os.Lstat(metaPath)
	if err == nil && fi.Mode().IsRegular() && fi.Mode()&os.ModeSymlink == 0 {
		f, err := os.Open(metaPath)
		if err == nil {
			defer f.Close()
			raw, _ := io.ReadAll(io.LimitReader(f, 4096))
			var meta struct {
				Target string `json:"target"`
				Name   string `json:"name"`
			}
			if json.Unmarshal(raw, &meta) == nil {
				switch strings.TrimSpace(meta.Target) {
				case "cdj3000", "xdj-az", "xdj-rx3", "dualboot", "rkb":
					target = strings.TrimSpace(meta.Target)
				}
				name = sanitizeDisplayName(meta.Name)
			}
		}
	}
	if name == "" {
		name = defaultNameForTarget(target)
	}
	return target, name
}

// readMetaModels returns the sanitized optional "models" list from meta.json
// (same file rules as readMetaJSON: regular non-symlink file, first 4096 B).
func readMetaModels(dir string) []runtimeModel {
	metaPath := filepath.Join(dir, "meta.json")
	fi, err := os.Lstat(metaPath)
	if err != nil || !fi.Mode().IsRegular() {
		return nil
	}
	f, err := os.Open(metaPath)
	if err != nil {
		return nil
	}
	defer f.Close()
	raw, _ := io.ReadAll(io.LimitReader(f, 4096))
	var meta struct {
		Models json.RawMessage `json:"models"`
	}
	if json.Unmarshal(raw, &meta) != nil {
		return nil
	}
	return sanitizeModels(meta.Models)
}

func (c *controller) validateRuntime() (target, name string, hasStop bool, err error) {
	if err = validateRegularExec(c.rkbDir, "launch.sh"); err != nil {
		return "rkb", "RKB System", false, err
	}
	target, name = readMetaJSON(c.rkbDir)
	hasStop = validateRegularExec(c.rkbDir, "stop.sh") == nil
	return target, name, hasStop, nil
}

func (c *controller) runSwitch(ctx context.Context, arg string) ([]byte, error) {
	if c.runner != nil {
		return c.runner(ctx, arg)
	}
	cmd := exec.CommandContext(ctx, c.switchBin, arg)
	env := os.Environ()
	if c.rkbDir != defaultRKBDir {
		env = append(env, "ENGINEX_RKB_DIR="+c.rkbDir)
	}
	if c.runDir != defaultRunDir {
		env = append(env, "ENGINEX_RKB_RUN_DIR="+c.runDir)
	}
	cmd.Env = env
	cmd.Cancel = func() error {
		if cmd.Process == nil {
			return nil
		}
		return cmd.Process.Signal(syscall.SIGTERM)
	}
	cmd.WaitDelay = 5 * time.Second
	return cmd.CombinedOutput()
}

func (c *controller) Status() statusResponse {
	target, name, hasStop, verr := c.validateRuntime()
	installed := verr == nil
	active := regularFileExists(c.activeMarker())
	valErr := ""
	if verr != nil {
		valErr = verr.Error()
	}

	var models []runtimeModel
	if installed {
		models = readMetaModels(c.rkbDir)
	}
	if models == nil {
		models = []runtimeModel{}
	}
	selected := ""
	if active {
		selected = c.readModelMarker()
	}

	c.mu.Lock()
	bootMode := c.cfg.BootMode
	bootModel := c.cfg.BootModel
	countdown := c.cfg.BootTimeoutSec
	lastErr := c.lastError
	autoPending := c.autoLive
	c.mu.Unlock()

	if countdown < 5 || countdown > 30 {
		countdown = defaultBootAskSec
	}
	bootPromptPending := bootMode == "ask" && installed && !active && !regularFileExists(c.bootSeenMarker())

	return statusResponse{
		ModEnabled:        true,
		Installed:         installed,
		Active:            active,
		Target:            target,
		Name:              name,
		BootMode:          bootMode,
		BootPromptPending: bootPromptPending,
		BootCountdownSec:  countdown,
		BootAutoPending:   autoPending,
		ValidationError:   valErr,
		LastError:         lastErr,
		RuntimeDir:        c.rkbDir,
		HasStopHook:       hasStop,
		Models:            models,
		SelectedModel:     selected,
		BootModel:         bootModel,
	}
}

func (c *controller) Action(req actionRequest) (any, error) {
	switch strings.TrimSpace(req.Action) {
	case "set_boot_mode":
		mode := strings.TrimSpace(req.BootMode)
		switch mode {
		case "enginex", "ask", "runtime":
		default:
			return nil, badReq("invalid bootMode: must be enginex, ask, or runtime")
		}
		bootModel := ""
		if strings.TrimSpace(req.Model) != "" {
			if bootModel = normalizeModelID(req.Model); bootModel == "" {
				return nil, badReq("invalid model: must be rx3 or xz")
			}
		}
		c.mu.Lock()
		c.cfg.BootMode = mode
		if bootModel != "" {
			c.cfg.BootModel = bootModel
		}
		if mode != "runtime" && c.autoTimer != nil {
			c.autoTimer.Stop()
			c.autoTimer = nil
			c.autoLive = false
		}
		err := c.saveConfigLocked()
		c.mu.Unlock()
		if err != nil {
			return nil, err
		}
		return c.Status(), nil

	case "claim_boot_prompt":
		c.mu.Lock()
		defer c.mu.Unlock()
		if c.cfg.BootMode != "ask" || regularFileExists(c.bootSeenMarker()) || regularFileExists(c.activeMarker()) {
			return claimPromptResponse{Show: false}, nil
		}
		target, name, _, verr := c.validateRuntime()
		if verr != nil {
			return claimPromptResponse{Show: false}, nil
		}
		c.markBootFile(c.bootSeenMarker())
		countdown := c.cfg.BootTimeoutSec
		if countdown < 5 || countdown > 30 {
			countdown = defaultBootAskSec
		}
		return claimPromptResponse{
			Show:         true,
			Name:         name,
			Target:       target,
			CountdownSec: countdown,
			Models:       readMetaModels(c.rkbDir),
			BootModel:    c.cfg.BootModel,
		}, nil

	case "dismiss_boot_prompt":
		c.mu.Lock()
		if c.autoTimer != nil {
			c.autoTimer.Stop()
			c.autoTimer = nil
		}
		c.autoLive = false
		c.markBootFile(c.bootSeenMarker())
		c.markBootFile(c.bootAttemptedMarker())
		c.mu.Unlock()
		return c.Status(), nil

	case "start":
		c.actionMu.Lock()
		defer c.actionMu.Unlock()
		if _, _, _, err := c.validateRuntime(); err != nil {
			c.setLastError(err.Error())
			return nil, badReq("%s", err.Error())
		}
		model := ""
		if strings.TrimSpace(req.Model) != "" {
			model = normalizeModelID(req.Model)
			if model == "" || !hasModel(readMetaModels(c.rkbDir), model) {
				return nil, badReq("model %q is not offered by the installed runtime", strings.TrimSpace(req.Model))
			}
		}
		c.mu.Lock()
		if c.autoTimer != nil {
			c.autoTimer.Stop()
			c.autoTimer = nil
		}
		c.autoLive = false
		c.markBootFile(c.bootSeenMarker())
		c.markBootFile(c.bootAttemptedMarker())
		c.lastError = ""
		c.mu.Unlock()

		if regularFileExists(c.activeMarker()) {
			return c.Status(), nil
		}
		if model != "" {
			if err := c.writeModelMarker(model); err != nil {
				c.setLastError(err.Error())
				return nil, fmt.Errorf("cannot record model: %v", err)
			}
		} else {
			c.clearModelMarker()
		}
		ctx, cancel := context.WithTimeout(context.Background(), switchActionTimeout)
		defer cancel()
		if out, err := c.runSwitch(ctx, "start"); err != nil {
			c.clearModelMarker()
			msg := strings.TrimSpace(string(out))
			if msg == "" {
				msg = err.Error()
			}
			c.setLastError(msg)
			return nil, fmt.Errorf("switch start failed: %s", msg)
		}
		return c.Status(), nil

	case "stop":
		c.actionMu.Lock()
		defer c.actionMu.Unlock()
		c.mu.Lock()
		if c.autoTimer != nil {
			c.autoTimer.Stop()
			c.autoTimer = nil
		}
		c.autoLive = false
		c.lastError = ""
		c.mu.Unlock()

		if !regularFileExists(c.activeMarker()) {
			return c.Status(), nil
		}
		ctx, cancel := context.WithTimeout(context.Background(), switchActionTimeout)
		defer cancel()
		if out, err := c.runSwitch(ctx, "stop"); err != nil {
			msg := strings.TrimSpace(string(out))
			if msg == "" {
				msg = err.Error()
			}
			c.setLastError(msg)
			return nil, fmt.Errorf("return to Engine OS failed: %s", msg)
		}
		c.clearModelMarker()
		return c.Status(), nil

	default:
		return nil, badReq("unknown action: must be start, stop, set_boot_mode, claim_boot_prompt, or dismiss_boot_prompt")
	}
}
