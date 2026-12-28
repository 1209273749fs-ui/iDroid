// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"os"
	"path/filepath"
	"testing"

	"github.com/blacktop/go-plist"
)

func TestScaleDuoPageBlur(t *testing.T) {
	root := t.TempDir()
	path := filepath.Join(root, duoPageBlur)
	if err := scaleDuoPageBlur(root); err == nil {
		t.Fatal("a missing recipe must be reported")
	}
	if err := os.MkdirAll(filepath.Dir(path), 0o755); err != nil {
		t.Fatal(err)
	}
	read := func() map[string]any {
		raw, err := os.ReadFile(path)
		if err != nil {
			t.Fatal(err)
		}
		doc := map[string]any{}
		if _, err := plist.Unmarshal(raw, &doc); err != nil {
			t.Fatal(err)
		}
		return doc["baseMaterial"].(map[string]any)["materialFiltering"].(map[string]any)
	}
	write := func(filtering map[string]any) {
		if err := writePlist(path, map[string]any{"version": 1,
			"baseMaterial": map[string]any{"materialFiltering": filtering}}); err != nil {
			t.Fatal(err)
		}
	}
	write(map[string]any{"blurRadius": 5, "other": 2})
	for i := 0; i < 2; i++ {
		if err := scaleDuoPageBlur(root); err != nil {
			t.Fatal(err)
		}
		if f := read(); f["backdropScale"] != duoPageBlurScale || len(f) != 3 {
			t.Fatalf("round %d: %v", i, f)
		}
	}
	write(map[string]any{"blurRadius": 5, "backdropScale": 0.5})
	if err := scaleDuoPageBlur(root); err != nil || read()["backdropScale"] != 0.5 {
		t.Fatalf("a scale of the recipe's own must stay: %v %v", err, read())
	}
	write(map[string]any{"other": 2})
	if err := scaleDuoPageBlur(root); err == nil {
		t.Fatal("a recipe without a blur must be reported")
	}
}
