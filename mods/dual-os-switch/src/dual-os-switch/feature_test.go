package main

import (
	"context"
	"encoding/json"
	"errors"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

type testEnv struct {
	c      *controller
	root   string
	calls  []string
	runner func(ctx context.Context, arg string) ([]byte, error)
}

func newTestEnv(t *testing.T, meta string) *testEnv {
	t.Helper()
	root := t.TempDir()
	rkb := filepath.Join(root, "rkb")
	run := filepath.Join(root, "run")
	state := filepath.Join(root, "state")
	for _, d := range []string{rkb, run, state} {
		if err := os.MkdirAll(d, 0o755); err != nil {
			t.Fatalf("mkdir %s: %v", d, err)
		}
		if err := os.Chmod(d, 0o755); err != nil {
			t.Fatalf("chmod %s: %v", d, err)
		}
	}
	launch := filepath.Join(rkb, "launch.sh")
	if err := os.WriteFile(launch, []byte("#!/bin/sh\nexit 0\n"), 0o755); err != nil {
		t.Fatalf("write launch.sh: %v", err)
	}
	if err := os.Chmod(launch, 0o755); err != nil {
		t.Fatalf("chmod launch.sh: %v", err)
	}
	if meta != "" {
		if err := os.WriteFile(filepath.Join(rkb, "meta.json"), []byte(meta), 0o644); err != nil {
			t.Fatalf("write meta.json: %v", err)
		}
	}
	e := &testEnv{root: root}
	e.c = &controller{
		stateDir:  state,
		rkbDir:    rkb,
		runDir:    run,
		switchBin: "/bin/true",
		cfg:       config{BootMode: "enginex", BootTimeoutSec: defaultBootAskSec},
	}
	e.c.runner = func(ctx context.Context, arg string) ([]byte, error) {
		e.calls = append(e.calls, arg)
		return nil, nil
	}
	return e
}

const twoModelsMeta = `{
  "target": "primebox",
  "name": "DualBoot Engine Prime4",
  "models": [
    {"id": "rx3", "name": "XDJ-RX3"},
    {"id": "xz", "name": "XDJ-XZ"}
  ]
}`

func TestSanitizeModels(t *testing.T) {
	cases := []struct {
		name string
		raw  string
		want []string
	}{
		{"objects", `[{"id":"rx3","name":"XDJ-RX3"},{"id":"xz","name":"XDJ-XZ"}]`, []string{"rx3", "xz"}},
		{"bare ids", `["xz","rx3"]`, []string{"xz", "rx3"}},
		{"unknown dropped", `[{"id":"cdj3000"},{"id":"xz"}]`, []string{"xz"}},
		{"duplicates dropped", `[{"id":"xz"},{"id":"xz","name":"Other"}]`, []string{"xz"}},
		{"upper case normalized", `[{"id":"XZ"}]`, []string{"xz"}},
		{"default name", `[{"id":"rx3"}]`, []string{"rx3"}},
		{"not an array", `{"id":"xz"}`, nil},
		{"garbage element", `[42,{"id":"rx3"}]`, []string{"rx3"}},
	}
	for _, tc := range cases {
		t.Run(tc.name, func(t *testing.T) {
			got := sanitizeModels(json.RawMessage(tc.raw))
			var ids []string
			for _, m := range got {
				ids = append(ids, m.ID)
			}
			if strings.Join(ids, ",") != strings.Join(tc.want, ",") {
				t.Fatalf("ids = %v, want %v", ids, tc.want)
			}
			for _, m := range got {
				if m.Name == "" {
					t.Fatalf("model %q has empty display name", m.ID)
				}
			}
		})
	}
}

func TestSanitizeModelsStripsControlChars(t *testing.T) {
	got := sanitizeModels(json.RawMessage(`[{"id":"xz","name":"XDJ\"XZ\u0007"}]`))
	if len(got) != 1 {
		t.Fatalf("models = %v", got)
	}
	if strings.ContainsAny(got[0].Name, "\"\\\a") {
		t.Fatalf("unsanitized name %q", got[0].Name)
	}
}

func TestReadMetaModels(t *testing.T) {
	e := newTestEnv(t, twoModelsMeta)
	models := readMetaModels(e.c.rkbDir)
	if len(models) != 2 || models[0].ID != "rx3" || models[1].ID != "xz" {
		t.Fatalf("models = %v", models)
	}
	if models[1].Name != "XDJ-XZ" {
		t.Fatalf("name = %q", models[1].Name)
	}
}

func TestReadMetaModelsMissingFile(t *testing.T) {
	e := newTestEnv(t, "")
	if got := readMetaModels(e.c.rkbDir); got != nil {
		t.Fatalf("models = %v, want nil", got)
	}
}

func TestStatusReportsModelsAndSelection(t *testing.T) {
	e := newTestEnv(t, twoModelsMeta)
	st := e.c.Status()
	if !st.Installed {
		t.Fatalf("installed = false: %s", st.ValidationError)
	}
	if len(st.Models) != 2 {
		t.Fatalf("models = %v", st.Models)
	}
	if st.SelectedModel != "" || st.BootModel != "" {
		t.Fatalf("selected=%q boot=%q, want empty", st.SelectedModel, st.BootModel)
	}
	blob, err := json.Marshal(st)
	if err != nil {
		t.Fatal(err)
	}
	for _, key := range []string{"models", "selectedModel", "bootModel"} {
		if !strings.Contains(string(blob), `"`+key+`"`) {
			t.Fatalf("status JSON missing %q: %s", key, blob)
		}
	}
}

func TestStartWithModelWritesMarker(t *testing.T) {
	e := newTestEnv(t, twoModelsMeta)
	res, err := e.c.Action(actionRequest{Action: "start", Model: "xz"})
	if err != nil {
		t.Fatalf("start: %v", err)
	}
	if _, ok := res.(statusResponse); !ok {
		t.Fatalf("unexpected result %T", res)
	}
	if len(e.calls) != 1 || e.calls[0] != "start" {
		t.Fatalf("runner calls = %v", e.calls)
	}
	raw, rerr := os.ReadFile(filepath.Join(e.c.runDir, "rkb-model"))
	if rerr != nil {
		t.Fatalf("read marker: %v", rerr)
	}
	if string(raw) != "xz\n" {
		t.Fatalf("marker = %q, want %q", raw, "xz\n")
	}
	fi, serr := os.Stat(filepath.Join(e.c.runDir, "rkb-model"))
	if serr != nil {
		t.Fatal(serr)
	}
	if fi.Mode().Perm() != 0o644 {
		t.Fatalf("marker mode = %o, want 644", fi.Mode().Perm())
	}
}

func TestStartWithModelIsCaseInsensitive(t *testing.T) {
	e := newTestEnv(t, twoModelsMeta)
	if _, err := e.c.Action(actionRequest{Action: "start", Model: " XZ "}); err != nil {
		t.Fatalf("start: %v", err)
	}
	raw, _ := os.ReadFile(filepath.Join(e.c.runDir, "rkb-model"))
	if string(raw) != "xz\n" {
		t.Fatalf("marker = %q", raw)
	}
}

func TestStartRejectsModelNotOffered(t *testing.T) {
	e := newTestEnv(t, `{"target":"primebox","name":"X","models":[{"id":"rx3"}]}`)
	_, err := e.c.Action(actionRequest{Action: "start", Model: "xz"})
	if !errors.Is(err, errBadRequest) {
		t.Fatalf("err = %v, want errBadRequest", err)
	}
	if len(e.calls) != 0 {
		t.Fatalf("runner was called: %v", e.calls)
	}
	if _, serr := os.Stat(filepath.Join(e.c.runDir, "rkb-model")); !errors.Is(serr, os.ErrNotExist) {
		t.Fatalf("marker should not exist, stat err = %v", serr)
	}
}

func TestStartRejectsUnknownModel(t *testing.T) {
	e := newTestEnv(t, twoModelsMeta)
	_, err := e.c.Action(actionRequest{Action: "start", Model: "cdj3000"})
	if !errors.Is(err, errBadRequest) {
		t.Fatalf("err = %v, want errBadRequest", err)
	}
	if len(e.calls) != 0 {
		t.Fatalf("runner was called: %v", e.calls)
	}
}

func TestStartWithoutModelClearsStaleMarker(t *testing.T) {
	e := newTestEnv(t, twoModelsMeta)
	if err := e.c.writeModelMarker("rx3"); err != nil {
		t.Fatal(err)
	}
	if _, err := e.c.Action(actionRequest{Action: "start"}); err != nil {
		t.Fatalf("start: %v", err)
	}
	if _, err := os.Stat(filepath.Join(e.c.runDir, "rkb-model")); !errors.Is(err, os.ErrNotExist) {
		t.Fatalf("stale marker survived: %v", err)
	}
}

func TestStartFailureClearsMarker(t *testing.T) {
	e := newTestEnv(t, twoModelsMeta)
	e.c.runner = func(ctx context.Context, arg string) ([]byte, error) {
		return []byte("boom"), errors.New("exit 1")
	}
	if _, err := e.c.Action(actionRequest{Action: "start", Model: "xz"}); err == nil {
		t.Fatal("expected failure")
	}
	if _, err := os.Stat(filepath.Join(e.c.runDir, "rkb-model")); !errors.Is(err, os.ErrNotExist) {
		t.Fatalf("marker survived failed start: %v", err)
	}
	if e.c.Status().LastError == "" {
		t.Fatal("lastError not recorded")
	}
}

func TestSetBootModePersistsModel(t *testing.T) {
	e := newTestEnv(t, twoModelsMeta)
	res, err := e.c.Action(actionRequest{Action: "set_boot_mode", BootMode: "runtime", Model: "xz"})
	if err != nil {
		t.Fatalf("set_boot_mode: %v", err)
	}
	st := res.(statusResponse)
	if st.BootMode != "runtime" || st.BootModel != "xz" {
		t.Fatalf("bootMode=%q bootModel=%q", st.BootMode, st.BootModel)
	}
	raw, rerr := os.ReadFile(filepath.Join(e.c.stateDir, "config.json"))
	if rerr != nil {
		t.Fatalf("config.json: %v", rerr)
	}
	var loaded config
	if jerr := json.Unmarshal(raw, &loaded); jerr != nil {
		t.Fatalf("unmarshal: %v", jerr)
	}
	if loaded.BootMode != "runtime" || loaded.BootModel != "xz" {
		t.Fatalf("persisted = %+v", loaded)
	}
}

func TestSetBootModeRejectsBadModel(t *testing.T) {
	e := newTestEnv(t, twoModelsMeta)
	_, err := e.c.Action(actionRequest{Action: "set_boot_mode", BootMode: "runtime", Model: "denon"})
	if !errors.Is(err, errBadRequest) {
		t.Fatalf("err = %v, want errBadRequest", err)
	}
}

func TestLoadConfigRestoresBootModel(t *testing.T) {
	e := newTestEnv(t, twoModelsMeta)
	blob := []byte(`{"bootMode":"runtime","bootTimeoutSec":10,"bootModel":"rx3"}`)
	if err := os.WriteFile(filepath.Join(e.c.stateDir, "config.json"), blob, 0o600); err != nil {
		t.Fatal(err)
	}
	c, err := newController(e.c.stateDir)
	if err != nil {
		t.Fatal(err)
	}
	c.rkbDir = e.c.rkbDir
	c.runDir = e.c.runDir
	c.Close()
	if c.cfg.BootMode != "runtime" || c.cfg.BootModel != "rx3" {
		t.Fatalf("loaded = %+v", c.cfg)
	}
}

func TestClaimBootPromptIncludesModels(t *testing.T) {
	e := newTestEnv(t, twoModelsMeta)
	e.c.cfg.BootMode = "ask"
	e.c.cfg.BootModel = "rx3"
	res, err := e.c.Action(actionRequest{Action: "claim_boot_prompt"})
	if err != nil {
		t.Fatalf("claim: %v", err)
	}
	p := res.(claimPromptResponse)
	if !p.Show {
		t.Fatalf("prompt not shown: %+v", p)
	}
	if len(p.Models) != 2 {
		t.Fatalf("models = %v", p.Models)
	}
	if p.BootModel != "rx3" {
		t.Fatalf("bootModel = %q", p.BootModel)
	}
	if p.CountdownSec != defaultBootAskSec {
		t.Fatalf("countdown = %d", p.CountdownSec)
	}
}

func TestBootAutoUsesRememberedModel(t *testing.T) {
	e := newTestEnv(t, twoModelsMeta)
	e.c.cfg.BootMode = "runtime"
	e.c.cfg.BootModel = "xz"
	e.c.autoLive = true
	e.c.runBootAuto()
	if len(e.calls) != 1 || e.calls[0] != "start" {
		t.Fatalf("runner calls = %v", e.calls)
	}
	raw, err := os.ReadFile(filepath.Join(e.c.runDir, "rkb-model"))
	if err != nil {
		t.Fatalf("marker: %v", err)
	}
	if string(raw) != "xz\n" {
		t.Fatalf("marker = %q", raw)
	}
}

func TestBootAutoSkipsModelNoLongerOffered(t *testing.T) {
	e := newTestEnv(t, `{"target":"primebox","name":"X","models":[{"id":"rx3"}]}`)
	e.c.cfg.BootMode = "runtime"
	e.c.cfg.BootModel = "xz"
	e.c.autoLive = true
	e.c.runBootAuto()
	if len(e.calls) != 1 {
		t.Fatalf("runner calls = %v", e.calls)
	}
	if _, err := os.Stat(filepath.Join(e.c.runDir, "rkb-model")); !errors.Is(err, os.ErrNotExist) {
		t.Fatalf("marker written for unoffered model: %v", err)
	}
}

func TestBackwardCompatibleWithoutModels(t *testing.T) {
	e := newTestEnv(t, `{"target":"primebox","name":"DualBoot Engine Prime4"}`)
	st := e.c.Status()
	if st.Models == nil || len(st.Models) != 0 {
		t.Fatalf("models = %v, want empty non-nil", st.Models)
	}
	blob, _ := json.Marshal(st)
	if !strings.Contains(string(blob), `"models":[]`) {
		t.Fatalf("models should marshal as []: %s", blob)
	}
	if _, err := e.c.Action(actionRequest{Action: "start"}); err != nil {
		t.Fatalf("1.0.0-style start: %v", err)
	}
	if len(e.calls) != 1 {
		t.Fatalf("calls = %v", e.calls)
	}
}

func TestStopClearsModelMarker(t *testing.T) {
	e := newTestEnv(t, twoModelsMeta)
	if err := e.c.writeModelMarker("xz"); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(e.c.activeMarker(), []byte("1\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	if _, err := e.c.Action(actionRequest{Action: "stop"}); err != nil {
		t.Fatalf("stop: %v", err)
	}
	if _, err := os.Stat(filepath.Join(e.c.runDir, "rkb-model")); !errors.Is(err, os.ErrNotExist) {
		t.Fatalf("marker survived stop: %v", err)
	}
}

func TestReadModelMarkerNormalizes(t *testing.T) {
	e := newTestEnv(t, twoModelsMeta)
	if err := os.WriteFile(e.c.modelMarker(), []byte(" XZ \n"), 0o644); err != nil {
		t.Fatal(err)
	}
	if got := e.c.readModelMarker(); got != "xz" {
		t.Fatalf("readModelMarker = %q", got)
	}
}

func TestWriteModelMarkerRejectsUnknown(t *testing.T) {
	e := newTestEnv(t, twoModelsMeta)
	if err := e.c.writeModelMarker("denon"); !errors.Is(err, errBadRequest) {
		t.Fatalf("err = %v, want errBadRequest", err)
	}
}
