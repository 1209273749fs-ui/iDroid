// SPDX-License-Identifier: GPL-3.0-or-later

package main

import (
	"encoding/binary"
	"encoding/hex"
	"os"
	"path/filepath"
	"testing"
)

// Every CSSC form, W and X, with the flags free after it or not, gets an island that branches
// back to the word after it; a result into ZR is a NOP; anything else is no island.
// (From CaiRuJi's tests in #23.)
func TestIslandCode(t *testing.T) {
	const pc, at = 0x180008000, 0x181000000
	for _, base := range []uint32{0x5ac01800, 0x5ac01c00, 0x5ac02000, 0x1ac06000, 0x11c00000} {
		for _, sf := range []uint32{0, 1 << 31} {
			for _, dead := range []bool{true, false} {
				w := sf | base | 1<<5
				code, nop := islandCode(w, pc, at, dead)
				if nop || len(code) < 2 {
					t.Fatalf("%#x: no island", w)
				}
				last := code[len(code)-1]
				back := int64(at+4*(len(code)-1)) + int64(int32(last<<6)>>4)
				if last>>26 != 5 || back != pc+4 {
					t.Fatalf("%#x: the island goes back to %#x", w, back)
				}
				if len(code)*4 > islandMaxSize {
					t.Fatalf("%#x: an island of %d words, more than islandMaxSize", w, len(code))
				}
				if _, nop := islandCode(w|31, pc, at, dead); !nop {
					t.Fatalf("%#x: a result into ZR is not a NOP", w|31)
				}
			}
		}
	}
	if code, nop := islandCode(0xd503201f, pc, at, false); nop || len(code) != 0 {
		t.Fatal("an island for a NOP")
	}
}

func TestDetectHostCSSC(t *testing.T) {
	dir := t.TempDir()
	auxWith := filepath.Join(dir, "aux-with")
	auxWithout := filepath.Join(dir, "aux-without")
	missing := filepath.Join(dir, "missing")
	var buf []byte
	buf = binary.LittleEndian.AppendUint64(buf, atHWCap2)
	buf = binary.LittleEndian.AppendUint64(buf, hwcap2CSSC)
	if err := os.WriteFile(auxWith, buf, 0o644); err != nil {
		t.Fatal(err)
	}
	buf = nil
	buf = binary.LittleEndian.AppendUint64(buf, atHWCap2)
	buf = binary.LittleEndian.AppendUint64(buf, 0)
	if err := os.WriteFile(auxWithout, buf, 0o644); err != nil {
		t.Fatal(err)
	}
	cpuXring := filepath.Join(dir, "cpu-xring")
	if err := os.WriteFile(cpuXring, []byte("Features\t: fp asimd paca pacg sve2 sme2 lrcpc3\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	cpuCssc := filepath.Join(dir, "cpu-cssc")
	if err := os.WriteFile(cpuCssc, []byte("Features\t: fp asimd cssc\n"), 0o644); err != nil {
		t.Fatal(err)
	}

	if !detectHostCSSC("linux", "arm64", auxWith, cpuXring) {
		t.Error("auxv with HWCAP2_CSSC should report true")
	}
	if detectHostCSSC("linux", "arm64", auxWithout, cpuCssc) {
		t.Error("auxv without HWCAP2_CSSC should report false")
	}
	if detectHostCSSC("android", "arm64", missing, cpuXring) {
		t.Error("XRING cpuinfo without cssc should report false when auxv is unreadable")
	}
	if !detectHostCSSC("android", "arm64", missing, cpuCssc) {
		t.Error("cpuinfo with cssc should report true when auxv is unreadable")
	}
	if detectHostCSSC("linux", "arm64", missing, missing) {
		t.Error("unreadable auxv and cpuinfo on linux/arm64 should default false")
	}
	if !detectHostCSSC("linux", "amd64", missing, missing) {
		t.Error("non-arm64 cross-prep host should report true")
	}
}

func TestRefreshCachePatchesArm64eX1Islands(t *testing.T) {
	root := t.TempDir()
	cacheDir := filepath.Join(root, "private/preboot/Cryptexes/OS/System/Library/Caches/com.apple.dyld")
	if err := os.MkdirAll(cacheDir, 0o755); err != nil {
		t.Fatal(err)
	}
	// Build a minimal dyld_shared_cache_arm64e_x1 with two mappings separated by a gap so
	// islandCSSC has space to place an island, and one Mach-O __TEXT section containing a
	// CSSC UMAX instruction.
	const (
		baseAddr = uint64(0x180000000)
		map1Addr = baseAddr
		map2Addr = baseAddr + 0x100000 // leaves a gap [0x180004000, 0x180100000)
		csscInsn = uint32(0x9AC16400)  // UMAX X0, X0, X1
	)
	b := make([]byte, 0x8000)
	copy(b, "dyld_v1 arm64e")
	binary.LittleEndian.PutUint32(b[0x10:], 0x200) // mappingOffset
	binary.LittleEndian.PutUint32(b[0x14:], 2)     // mappingCount
	id, _ := hex.DecodeString("11111111111111111111111111111111")
	copy(b[0x58:], id)
	binary.LittleEndian.PutUint64(b[0xE8:], 0x200000) // sharedRegionSize
	// Mapping 0: RX [baseAddr, baseAddr+0x4000) at foff 0x1000
	binary.LittleEndian.PutUint64(b[0x200:], map1Addr)
	binary.LittleEndian.PutUint64(b[0x208:], 0x4000)
	binary.LittleEndian.PutUint64(b[0x210:], 0x1000)
	binary.LittleEndian.PutUint32(b[0x218:], 5)
	binary.LittleEndian.PutUint32(b[0x21C:], 5)
	// Mapping 1: RO [map2Addr, map2Addr+0x3000) at foff 0x5000
	binary.LittleEndian.PutUint64(b[0x220:], map2Addr)
	binary.LittleEndian.PutUint64(b[0x228:], 0x3000)
	binary.LittleEndian.PutUint64(b[0x230:], 0x5000)
	binary.LittleEndian.PutUint32(b[0x238:], 1)
	binary.LittleEndian.PutUint32(b[0x23C:], 1)

	// Minimal Mach-O 64-bit header at foff 0x1000 with one LC_SEGMENT_64 and one __text section.
	h := 0x1000
	binary.LittleEndian.PutUint32(b[h:], machMagic64)
	binary.LittleEndian.PutUint32(b[h+4:], cpuTypeArm64)
	binary.LittleEndian.PutUint32(b[h+16:], 1)       // ncmds
	binary.LittleEndian.PutUint32(b[h+20:], 72+80)   // sizeofcmds
	lc := h + 32
	binary.LittleEndian.PutUint32(b[lc:], lcSegment64)
	binary.LittleEndian.PutUint32(b[lc+4:], 72+80)
	binary.LittleEndian.PutUint32(b[lc+64:], 1) // nsects
	sect := lc + 72
	binary.LittleEndian.PutUint64(b[sect+32:], map1Addr+0x2000)
	binary.LittleEndian.PutUint64(b[sect+40:], 0x100)
	binary.LittleEndian.PutUint32(b[sect+64:], sectInstrPure)
	binary.LittleEndian.PutUint32(b[0x1000+0x2000:], csscInsn)
	binary.LittleEndian.PutUint32(b[0x1000+0x2004:], 0xD65F03C0) // RET

	mainPath := filepath.Join(cacheDir, "dyld_shared_cache_arm64e_x1")
	if err := os.WriteFile(mainPath, b, 0o644); err != nil {
		t.Fatal(err)
	}
	oldProbe := csscProbe
	oldActive := activePatches
	csscProbe = func() bool { return false }
	defer func() {
		csscProbe = oldProbe
		activePatches = oldActive
	}()
	// Override patchesByCache for our synthetic UUID so codePatches isn't run against it.
	patchesByCache["11111111111111111111111111111111"] = nil
	defer delete(patchesByCache, "11111111111111111111111111111111")

	if err := refreshCachePatches(root); err != nil {
		t.Fatalf("refreshCachePatches: %v", err)
	}
	islandPath := filepath.Join(cacheDir, islandFile)
	if _, err := os.Stat(islandPath); err != nil {
		t.Fatalf("expected %s to be created: %v", islandFile, err)
	}
	gotCache, err := os.ReadFile(mainPath)
	if err != nil {
		t.Fatal(err)
	}
	gotInsn := binary.LittleEndian.Uint32(gotCache[0x1000+0x2000:])
	if gotInsn>>26 != 5 {
		t.Fatalf("CSSC instruction at 0x2000 was %#08x, want unconditional branch to island", gotInsn)
	}
	stamp, err := os.ReadFile(filepath.Join(root, "System/Library/Caches/idroid/cache-patches.version"))
	if err != nil || string(stamp) != duoCachePatchVersion {
		t.Fatalf("stamp = %q (%v), want %q", stamp, err, duoCachePatchVersion)
	}
}
