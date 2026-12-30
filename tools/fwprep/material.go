// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"errors"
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

// Where the materials of what covers the Home Screen are: folders and Home's other overlays,
// Control Center, the lock screen and the app switcher.
var duoBlurPlaces = []string{
	"System/Library/PrivateFrameworks/SpringBoardHome.framework",
	"System/Library/PrivateFrameworks/SpringBoardFoundation.framework",
	"System/Library/PrivateFrameworks/SpringBoardUIServices.framework",
	"System/Library/PrivateFrameworks/CoreMaterial.framework",
	"System/Library/PrivateFrameworks/MaterialKit.framework",
	"System/Library/PrivateFrameworks/CoverSheetKit.framework",
	"System/Library/PrivateFrameworks/CoverSheet.framework",
	"System/Library/PrivateFrameworks/ControlCenterUI.framework",
	"System/Library/PrivateFrameworks/ControlCenterUIKit.framework",
	"System/Library/CoreServices/SpringBoard.app",
}

// A blur of a smaller radius shows what a quarter of the size loses.
const duoBlurLeast = 7

// scaleDuoBlurs does for every other such material what scaleDuoPageBlur does for that one, and
// names those it changed. One that cannot be read or has no wide blur stays as it is.
func scaleDuoBlurs(root string) (changed []string, err error) {
	for _, place := range duoBlurPlaces {
		paths, _ := filepath.Glob(filepath.Join(root, place, "*.materialrecipe"))
		for _, path := range paths {
			raw, readErr := os.ReadFile(path)
			doc := map[string]any{}
			if readErr != nil {
				err = errors.Join(err, readErr)
				continue
			}
			if _, e := plist.Unmarshal(raw, &doc); e != nil {
				err = errors.Join(err, fmt.Errorf("%s: %v", path, e))
				continue
			}
			base, _ := doc["baseMaterial"].(map[string]any)
			filtering, _ := base["materialFiltering"].(map[string]any)
			if _, named := filtering["backdropScale"]; named || number(filtering["blurRadius"]) < duoBlurLeast {
				continue
			}
			// The firmware's own, once: many recipes name 0.25 themselves, and only this tells those apart.
			if _, e := os.Lstat(path + ".orig"); os.IsNotExist(e) {
				if e := writeFileAtomic(path+".orig", raw); e != nil {
					err = errors.Join(err, e)
					continue
				}
			}
			filtering["backdropScale"] = duoPageBlurScale
			if e := mergePlist(path, map[string]any{"baseMaterial": base}); e != nil {
				err = errors.Join(err, e)
				continue
			}
			changed = append(changed, fmt.Sprintf("%s/%s (radius %g)", filepath.Base(place), filepath.Base(path), number(filtering["blurRadius"])))
		}
	}
	return changed, err
}

func number(v any) float64 {
	switch n := v.(type) {
	case float64:
		return n
	case float32:
		return float64(n)
	case int64:
		return float64(n)
	case uint64:
		return float64(n)
	}
	return 0
}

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
