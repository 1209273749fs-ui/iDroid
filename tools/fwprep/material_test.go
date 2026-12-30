// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"os"
	"path/filepath"
	"slices"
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

func TestScaleDuoBlurs(t *testing.T) {
	root := t.TempDir()
	dir := filepath.Join(root, "System/Library/PrivateFrameworks/CoreMaterial.framework")
	if err := os.MkdirAll(dir, 0o755); err != nil {
		t.Fatal(err)
	}
	for name, filtering := range map[string]map[string]any{
		"wide":   {"blurRadius": 30},
		"real":   {"blurRadius": 7.5},
		"least":  {"blurRadius": 7},
		"single": {"blurRadius": float32(30)},
		"small":  {"blurRadius": 6.9},
		"named":  {"blurRadius": 30, "backdropScale": 0.5},
		"clear":  {"saturation": 1.8},
	} {
		if err := writePlist(filepath.Join(dir, name+".materialrecipe"), map[string]any{"version": 1,
			"baseMaterial": map[string]any{"materialFiltering": filtering, "tinting": 1}}); err != nil {
			t.Fatal(err)
		}
	}
	broken := filepath.Join(dir, "broken.materialrecipe")
	if err := os.WriteFile(broken, []byte("<plist"), 0o644); err != nil {
		t.Fatal(err)
	}
	changed, err := scaleDuoBlurs(root)
	if err == nil || !slices.Equal(changed, []string{
		"CoreMaterial.framework/least.materialrecipe (radius 7)", "CoreMaterial.framework/real.materialrecipe (radius 7.5)",
		"CoreMaterial.framework/single.materialrecipe (radius 30)", "CoreMaterial.framework/wide.materialrecipe (radius 30)"}) {
		t.Fatalf("%v %v", changed, err)
	}
	doc := map[string]any{}
	raw, _ := os.ReadFile(filepath.Join(dir, "wide.materialrecipe"))
	if _, err := plist.Unmarshal(raw, &doc); err != nil {
		t.Fatal(err)
	}
	base := doc["baseMaterial"].(map[string]any)
	if f := base["materialFiltering"].(map[string]any); f["backdropScale"] != 0.25 || base["tinting"] == nil || doc["version"] == nil {
		t.Fatalf("%v", doc)
	}
	orig := map[string]any{}
	if raw, _ := os.ReadFile(filepath.Join(dir, "wide.materialrecipe.orig")); len(raw) == 0 {
		t.Fatal("the firmware's own recipe was not kept")
	} else if _, err := plist.Unmarshal(raw, &orig); err != nil {
		t.Fatal(err)
	} else if f := orig["baseMaterial"].(map[string]any)["materialFiltering"].(map[string]any); f["backdropScale"] != nil {
		t.Fatalf("%v", orig)
	}
	if err := os.Remove(broken); err != nil {
		t.Fatal(err)
	}
	if changed, err := scaleDuoBlurs(root); len(changed) != 0 || err != nil {
		t.Fatalf("a second time: %v %v", changed, err)
	}
}
