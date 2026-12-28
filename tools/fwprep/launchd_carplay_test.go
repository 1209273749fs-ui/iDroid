// SPDX-License-Identifier: GPL-3.0-or-later

package main

import (
	"bytes"
	"os"
	"path/filepath"
	"reflect"
	"testing"
)

func TestCarPlayJobs(t *testing.T) {
	const atc = "com.apple.atc"
	const check = "com.apple.devicecheckd"
	const nfc = "com.apple.nfcd"
	const cloud = "com.apple.itunescloudd"
	const engagement = "com.apple.amsengagementd"
	const wc = "com.apple.wcd"
	const kit = "com.apple.carkitd"
	const accessory = "com.apple.caraccessoryd"
	const other = "com.apple.dockaccessoryd" // only the package requests this one
	const prefix = "/System/Library/LaunchDaemons/"
	for _, tc := range []struct {
		name, product, machine string
		phone                  bool
	}{
		{"Duo", "iPhone OS", "iPhone19,4", true},
		{"default phone", "iPhone OS", "", true},
		{"explicit phone", "iPhone OS", "iPhone14,7", true},
		{"iPad", "iPhone OS", "iPad14,1", false},
		{"watch", "Watch OS", "", false},
		{"Mac", "macOS", "", false},
	} {
		t.Run(tc.name, func(t *testing.T) {
			root := t.TempDir()
			put := func(rel string, data map[string]any) string {
				t.Helper()
				path := filepath.Join(root, rel)
				if err := os.MkdirAll(filepath.Dir(path), 0o755); err != nil {
					t.Fatal(err)
				}
				if err := writePlist(path, data); err != nil {
					t.Fatal(err)
				}
				return path
			}
			put("System/Library/CoreServices/SystemVersion.plist", map[string]any{"ProductName": tc.product})
			if tc.machine != "" {
				dir := filepath.Join(root, "System/Library/Caches/idroid")
				if err := os.MkdirAll(dir, 0o755); err != nil {
					t.Fatal(err)
				}
				if err := os.WriteFile(filepath.Join(dir, identityFile), []byte("machine="+tc.machine+"\n"), 0o644); err != nil {
					t.Fatal(err)
				}
			}
			if phoneRoot(root) != tc.phone {
				t.Fatal("wrong phone service policy")
			}
			if isMac(root) {
				return // jobCmd takes the Mac-only branch before iOS job processing.
			}

			native := map[string]any{"Label": "com.apple.lsd"}
			jobs := map[string]any{prefix + "com.apple.lsd.plist": native}
			for _, label := range []string{kit, accessory, other, wc, cloud, engagement, atc, check, nfc} {
				jobs[prefix+label+".plist"] = map[string]any{
					"Label": label, "MachServices": map[string]any{label + ".service": true},
					"RunAtLoad": true, "KeepAlive": true, "LaunchEvents": map[string]any{"example": true},
				}
			}
			for _, label := range []string{atc, check} {
				jobs[prefix+label+".plist"].(map[string]any)["StartInterval"] = 60
			}
			jobs[prefix+cloud+".plist"].(map[string]any)["MachServices"].(map[string]any)["com.apple.aps.itunescloudd"] = true
			cache := put("System/Library/xpc/launchd.plist", map[string]any{"LaunchDaemons": jobs})
			disabled := put("private/var/db/com.apple.xpc.launchd/disabled.plist",
				map[string]any{kit: true, accessory: true, cloud: true, engagement: true, "org.example.preserved": true})
			orig, err := os.ReadFile(cache)
			if err != nil {
				t.Fatal(err)
			}
			put("private/var/jb/Library/idroid/IOKitServices/example.plist", map[string]any{
				"IOClass": "org_example_driver", "Socket": "/var/jb/tmp/example.sock", "LaunchDaemons": []any{other},
			})

			bootWith := func(carPlay, packages, companion bool) {
				t.Helper()
				args := []string{"-root", root}
				if carPlay {
					args = append(args, "-carplay")
				}
				if companion {
					args = append(args, "-watch-companion")
				}
				if packages {
					args = append(args, "-packages")
				}
				if err := jobCmd(args); err != nil {
					t.Fatalf("%v: %v", args, err)
				}
				if data, err := os.ReadFile(cache + ".orig"); err != nil || !bytes.Equal(data, orig) {
					t.Fatalf("changed firmware source: %v", err)
				}
				live := readDict(t, cache)["LaunchDaemons"].(map[string]any)
				overrides := readDict(t, disabled)
				if overrides["org.example.preserved"] != true || !reflect.DeepEqual(live[prefix+"com.apple.lsd.plist"], native) {
					t.Fatal("unrelated override or job changed")
				}
				for label, enabled := range map[string]bool{
					atc: tc.name == "Duo", check: tc.name == "Duo", nfc: false,
					cloud: tc.name == "Duo", engagement: tc.name == "Duo",
					wc:  isWatch(root) || companion && tc.phone,
					kit: carPlay && tc.phone, accessory: carPlay && tc.phone, other: packages && !isWatch(root),
				} {
					job, present := live[prefix+label+".plist"]
					_, overridden := overrides[label]
					if present != enabled || overridden == enabled || (!enabled && overrides[label] != true) {
						t.Fatalf("%v: %s present=%t disabled=%v", args, label, present, overrides[label])
					}
					want := map[string]any{"Label": label, "MachServices": map[string]any{label + ".service": true}}
					if enabled && !reflect.DeepEqual(job, want) {
						t.Fatalf("%s is not on demand: %#v", label, job)
					}
				}
			}
			boot := func(carPlay, packages bool) { bootWith(carPlay, packages, false) }
			if tc.name == "explicit phone" {
				boot(true, false) // a fresh root with CarPlay from the first boot
			}
			if tc.name == "Duo" {
				// Simulate a v73 cache with the current stamp, both media jobs
				// pruned, and a populated icon cache. Upgrade in place.
				if err := pruneLaunchdCache(root); err != nil {
					t.Fatal(err)
				}
				live := readDict(t, cache)["LaunchDaemons"].(map[string]any)
				if live[prefix+cloud+".plist"] != nil || live[prefix+engagement+".plist"] != nil {
					t.Fatal("expected a pruned v73 cache")
				}
				aliases := filepath.Join(root, "System/Library/Caches/idroid/store-aliases")
				marker := put("private/var/containers/Shared/SystemGroup/systemgroup.com.apple.lsd.iconscache/Library/Caches/com.apple.IconsCache/test.plist", map[string]any{"marker": true})
				boot(false, false)
				// Simulate v87 with the first two media jobs already restored.
				doc := readDict(t, cache)
				overrides := readDict(t, disabled)
				for _, label := range []string{atc, check} {
					delete(doc["LaunchDaemons"].(map[string]any), prefix+label+".plist")
					overrides[label] = true
				}
				if err := writePlist(cache, doc); err != nil {
					t.Fatal(err)
				}
				if err := writePlist(disabled, overrides); err != nil {
					t.Fatal(err)
				}
				if err := os.Remove(aliases); err != nil {
					t.Fatal(err)
				}
				boot(false, false)
				index := filepath.Join(filepath.Dir(aliases), "store-index")
				if err := os.Remove(index); err != nil {
					t.Fatal(err)
				}
				boot(false, false) // v89 already restored its jobs but has no index.
				records, err := os.ReadFile(index)
				if err != nil || !bytes.Contains(records, []byte(" com.apple.nfcd.service\n")) {
					t.Fatalf("no original service index on upgrade: %v", err)
				}
				mapping, err := os.ReadFile(aliases)
				if err != nil || !bytes.Contains(mapping, []byte("50 com.apple.nfcd.service\n")) ||
					!bytes.Contains(mapping, []byte("51 com.apple.atc.service\n")) ||
					!bytes.Contains(mapping, []byte("33 com.apple.devicecheckd.service\n")) {
					t.Fatalf("missing store aliases: %v", err)
				}
				if _, err := os.Stat(marker); err != nil {
					t.Fatal("Duo media service upgrade cleared icon cache")
				}
			}
			boot(false, false) // an existing, pruned root
			bootTwice := func(packages bool) {
				t.Helper()
				boot(true, packages)
				before, err := os.Stat(cache)
				if err != nil {
					t.Fatal(err)
				}
				boot(true, packages)
				if after, err := os.Stat(cache); err != nil || !os.SameFile(before, after) {
					t.Fatal("a second identical boot rewrote the job cache")
				}
			}
			bootTwice(false)
			bootWith(false, false, true)
			bootWith(true, true, true)
			boot(true, false)
			if tc.phone {
				// A prior snapshot kept the labels but also left eager startup keys.
				doc := readDict(t, cache)
				doc["LaunchDaemons"].(map[string]any)[prefix+kit+".plist"] = jobs[prefix+kit+".plist"]
				if err := writePlist(cache, doc); err != nil {
					t.Fatal(err)
				}
				boot(true, false)
			}
			boot(true, true)
			const shadow = "org.example.shadow.plist"
			if tc.phone {
				// Legacy synthetic package jobs left in launchd.plist are pruned even when -packages is passed.
				doc := readDict(t, cache)
				doc["LaunchDaemons"].(map[string]any)[packageJobKey+shadow] = map[string]any{
					"Label": kit, "Program": "/var/jb/usr/bin/example",
					"MachServices": map[string]any{"org.example.shadow": true},
				}
				if err := writePlist(cache, doc); err != nil {
					t.Fatal(err)
				}
			}
			boot(false, true)
			if tc.phone {
				if readDict(t, cache)["LaunchDaemons"].(map[string]any)[packageJobKey+shadow] != nil {
					t.Fatal("legacy synthetic package job was not pruned")
				}
				bootTwice(true) // boot checks the firmware key and its original MachServices
			}
			boot(true, false)
			boot(false, false)
		})
	}
}

func TestCarPlayMissingOriginal(t *testing.T) {
	// Never promote a previously pruned cache when the firmware source is absent.
	root := t.TempDir()
	xpc := filepath.Join(root, "System/Library/xpc")
	if err := os.MkdirAll(xpc, 0o755); err != nil {
		t.Fatal(err)
	}
	cache := filepath.Join(xpc, "launchd.plist")
	if err := writePlist(cache, map[string]any{"LaunchDaemons": map[string]any{
		"native": map[string]any{"Label": "com.apple.lsd"},
	}}); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(xpc, ".launchd.pruned"), []byte(launchdPruneStamp(root)), 0o644); err != nil {
		t.Fatal(err)
	}
	before, err := os.ReadFile(cache)
	if err != nil {
		t.Fatal(err)
	}
	if err := jobCmd([]string{"-root", root, "-carplay"}); err == nil {
		t.Fatal("enabled CarPlay from a pruned cache without its original")
	}
	if _, err := os.Stat(cache + ".orig"); !os.IsNotExist(err) {
		t.Fatal("created a replacement firmware source")
	}
	if after, err := os.ReadFile(cache); err != nil || !bytes.Equal(before, after) {
		t.Fatal("changed the live cache after a source error")
	}
}

func TestCarPlayFailureKeepsPreparing(t *testing.T) {
	// CarPlay is on by default. When its jobs cannot be brought back, the app has to
	// hear of it, and the rest of the boot's preparation has to run all the same.
	root := t.TempDir()
	cache := filepath.Join(root, "System/Library/xpc/launchd.plist")
	db := filepath.Join(root, "private/var/containers/Library/MobileContainerManager/references.sqlite3")
	for _, path := range []string{cache, db} {
		if err := os.MkdirAll(filepath.Dir(path), 0o755); err != nil {
			t.Fatal(err)
		}
	}
	if err := writePlist(cache, map[string]any{"LaunchDaemons": map[string]any{
		"native": map[string]any{"Label": "com.apple.lsd"},
		"kit":    map[string]any{"Label": "com.apple.carkitd"},
	}}); err != nil {
		t.Fatal(err)
	}
	if err := jobCmd([]string{"-root", root}); err != nil {
		t.Fatal(err)
	}
	// The pruned cache is good, so that only bringing the jobs back needs its source.
	if err := os.WriteFile(cache+".orig", []byte("damaged"), 0o644); err != nil {
		t.Fatal(err)
	}
	for _, args := range [][]string{{"-root", root}, {"-root", root, "-carplay"}} {
		if err := os.WriteFile(db, make([]byte, 4096), 0o644); err != nil {
			t.Fatal(err)
		}
		if err := jobCmd(args); (err != nil) != (len(args) > 2) {
			t.Fatalf("jobCmd(%v): %v", args[2:], err)
		}
		if _, err := os.Lstat(db); !os.IsNotExist(err) {
			t.Fatalf("jobCmd(%v) stopped before the container databases: %v", args[2:], err)
		}
	}
}

func TestStoreIndex(t *testing.T) {
	job := func(label string, names ...string) map[string]any {
		s := map[string]any{}
		for _, name := range names {
			s[name] = true
		}
		return map[string]any{"Label": label, "MachServices": s}
	}
	x := job("com.apple.nfcd", "com.apple.a", "com.apple.b", "com.apple.c", "com.apple.d\nprivate")
	y := job("other", "com.apple.b", "com.apple.e")
	got := storeIndex(map[string]any{"x": x, "y": y}, map[string]any{"z": job("other", "com.apple.c")})
	if len(got) == 0 || got[0] != '3' || !bytes.HasSuffix(got, []byte(" com.apple.a\n20002 com.apple.b\n10003 com.apple.c\n20004 com.apple.e\n")) {
		t.Fatalf("wrong index %q", got)
	}
}
