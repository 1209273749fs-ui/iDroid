// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"fmt"
	"os"
	"path/filepath"

	"github.com/blacktop/go-plist"
)

// The material behind iPhone Duo's App Library and widget page, where Home's pages stand side
// by side (SBSearchBackdropView, style 4).
const duoPageBlur = "System/Library/PrivateFrameworks/SpringBoardHome.framework/coplanarLeadingTrailingBackgroundBlur.materialrecipe"

// The scale the blurs behind Home's other overlays name for their backdrop.
const duoPageBlurScale = 0.25

// scaleDuoPageBlur has that material take what is behind it at a quarter of the screen's size.
// The recipe names no scale, which stands for 1: Core Animation then copies the whole inner
// display into a 2048 x 2880 half-float image in each frame that shows the page, and halves it
// three times over before it blurs. Only the blurred picture is of that size: what stands on
// the page is drawn as sharp as before. A recipe that names a scale is left alone.
func scaleDuoPageBlur(root string) error {
	path := filepath.Join(root, duoPageBlur)
	raw, err := os.ReadFile(path)
	if err != nil {
		return err
	}
	doc := map[string]any{}
	if _, err := plist.Unmarshal(raw, &doc); err != nil {
		return fmt.Errorf("%s: %v", path, err)
	}
	base, _ := doc["baseMaterial"].(map[string]any)
	filtering, _ := base["materialFiltering"].(map[string]any)
	if _, ok := filtering["blurRadius"]; !ok {
		return fmt.Errorf("%s: no blur in it", path)
	}
	if _, ok := filtering["backdropScale"]; ok {
		return nil
	}
	filtering["backdropScale"] = duoPageBlurScale
	return mergePlist(path, map[string]any{"baseMaterial": base})
}
