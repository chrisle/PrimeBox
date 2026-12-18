package main

// models.go - dual-os-switch 1.1.0 player-model selection.
//
// A runtime may advertise the Pioneer player models it can emulate in
// /data/enginex/rkb/meta.json:
//
//	{"target":"dualboot","name":"DualBoot Engine Prime4",
//	 "models":[{"id":"rx3","name":"XDJ-RX3"},{"id":"xz","name":"XDJ-XZ"}]}
//
// The chosen model is handed to the runtime through the tmpfs file
// /run/enginex/rkb-model (one line: the model id), written atomically right
// before enginex-rkb-switch start. The runtime's own launch.sh reads it, so
// no read-only EngineX core component has to change.

import (
	"encoding/json"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"strings"
)

type runtimeModel struct {
	ID   string `json:"id"`
	Name string `json:"name"`
}

// knownModels is the allow-list of model ids and their default display names.
// Ids match DUALBOOT_MODEL values understood by the runtime scripts.
var knownModels = map[string]string{
	"rx3": "XDJ-RX3",
	"xz":  "XDJ-XZ",
}

// normalizeModelID returns the canonical id, or "" when the id is unknown.
func normalizeModelID(s string) string {
	id := strings.ToLower(strings.TrimSpace(s))
	if _, ok := knownModels[id]; ok {
		return id
	}
	return ""
}

// sanitizeModels parses the optional meta.json "models" array. Elements may be
// objects ({"id":"xz","name":"XDJ-XZ"}) or bare id strings ("xz"). Unknown ids
// and duplicates are dropped and names are sanitized. A malformed array never
// affects target/name parsing; it simply yields no models.
func sanitizeModels(raw json.RawMessage) []runtimeModel {
	if len(raw) == 0 {
		return nil
	}
	var items []json.RawMessage
	if json.Unmarshal(raw, &items) != nil {
		return nil
	}
	seen := make(map[string]bool, len(knownModels))
	var out []runtimeModel
	for _, it := range items {
		var m runtimeModel
		var asString string
		if json.Unmarshal(it, &asString) == nil {
			m.ID = asString
		} else if json.Unmarshal(it, &m) != nil {
			continue
		}
		id := normalizeModelID(m.ID)
		if id == "" || seen[id] {
			continue
		}
		seen[id] = true
		name := sanitizeDisplayName(m.Name)
		if name == "" {
			name = knownModels[id]
		}
		out = append(out, runtimeModel{ID: id, Name: name})
	}
	return out
}

func hasModel(models []runtimeModel, id string) bool {
	for _, m := range models {
		if m.ID == id {
			return true
		}
	}
	return false
}

func (c *controller) modelMarker() string {
	return filepath.Join(c.runDir, "rkb-model")
}

// writeModelMarker atomically writes /run/enginex/rkb-model (0644).
func (c *controller) writeModelMarker(id string) error {
	if normalizeModelID(id) != id || id == "" {
		return badReq("invalid model %q", id)
	}
	if err := os.MkdirAll(c.runDir, 0755); err != nil {
		return err
	}
	tmp := fmt.Sprintf("%s.%d.tmp", c.modelMarker(), os.Getpid())
	if err := os.WriteFile(tmp, []byte(id+"\n"), 0644); err != nil {
		return err
	}
	if err := os.Chmod(tmp, 0644); err != nil {
		_ = os.Remove(tmp)
		return err
	}
	if err := os.Rename(tmp, c.modelMarker()); err != nil {
		_ = os.Remove(tmp)
		return err
	}
	return nil
}

// clearModelMarker removes a stale choice so the runtime falls back to its
// own default (DUALBOOT_MODEL=auto) when no model is requested.
func (c *controller) clearModelMarker() {
	_ = os.Remove(c.modelMarker())
}

// readModelMarker returns the currently selected model id, or "".
func (c *controller) readModelMarker() string {
	fi, err := os.Lstat(c.modelMarker())
	if err != nil || !fi.Mode().IsRegular() {
		return ""
	}
	f, err := os.Open(c.modelMarker())
	if err != nil {
		return ""
	}
	defer f.Close()
	raw, _ := io.ReadAll(io.LimitReader(f, 16))
	return normalizeModelID(string(raw))
}
