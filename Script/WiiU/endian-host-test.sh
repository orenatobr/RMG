#!/usr/bin/env bash
# Endian test driver for GLideN64 (see Source/WiiU/tests/endian/README.md).
# usage: endian-host-test.sh golden | check | mutant | bits-be-on-le | copy-emu | uco
#   golden  build the reference (pre-endian commit, ENDIAN_REF_REV) on little endian and rewrite endian_golden.h
#   check   build the current code on little endian and compare with endian_golden.h (must print RESULT PASS)
#   mutant  same as check with a deliberately inverted 16 bit conversion (must print RESULT FAIL, exit 1)
#   uco     preprocess each touched uCode file from ENDIAN_REF_REV and the working tree with the same flags
#           and compare the project code after normalizing assert/log locations and whitespace
set -euo pipefail
MODE="${1:?mode}"
RMG="$(cd "$(dirname "$0")/../.." && pwd)"
SRC="$RMG/Source/3rdParty/mupen64plus-video-GLideN64/src"
TEST="$RMG/Source/WiiU/tests/endian"
REF_REV="${ENDIAN_REF_REV:-717b43d0}"
WORK="${ENDIAN_WORK:-$(mktemp -d "${TMPDIR:-/tmp}/endian.XXXXXX")}"
CXX="${CXX:-clang++}"
CXXFLAGS=(-std=c++14 -w -I"$SRC" -I"$SRC/inc")

extract() {
	mkdir -p "$WORK/ref" "$WORK/cur"
	python3 -I "$RMG/Script/WiiU/endian_extract.py" ref "$REF_REV" "$RMG" "$TEST" "$WORK/ref" >/dev/null
	python3 -I "$RMG/Script/WiiU/endian_extract.py" cur "$SRC" "$TEST" "$WORK/cur" >/dev/null
}

case "$MODE" in
golden)
	extract
	"$CXX" "${CXXFLAGS[@]}" -DENDIAN_GOLDEN_GENERATE -I"$WORK/ref" -I"$TEST" -o "$WORK/golden_gen" \
		"$WORK/ref/convert.cpp" "$TEST/endian_bits.cpp" "$TEST/endian_main.cpp"
	"$WORK/golden_gen" "$TEST/endian_golden.h"
	;;
copy-emu)
	# BE emulation of rdram_copy_host_bytes against the LE memcpy (see endian_copy_emul.cpp).
	"$CXX" -std=c++14 -w -o "$WORK/copy_emul" "$TEST/endian_copy_emul.cpp"
	"$WORK/copy_emul"
	;;
bits-be-on-le)
	# Negative check for the gDP.h big endian layout: compile only the bitfield reader with M64P_BIG_ENDIAN on a little
	# endian host. The reversed layout must FAIL against the explicit shift model, which proves the test can see layout
	# errors. (The real big endian proof is rmg_endian_test on the Wii U.)
	extract
	"$CXX" "${CXXFLAGS[@]}" -DENDIAN_CUR_BUILD -DM64P_BIG_ENDIAN -I"$WORK/cur" -I"$TEST" -o "$WORK/bits_be_test" \
		"$SRC/convert.cpp" "$TEST/endian_bits.cpp" "$TEST/endian_main.cpp"
	set +e
	"$WORK/bits_be_test" | tee "$WORK/bits-be-on-le.log"
	status=${PIPESTATUS[0]}
	set -e
	exit "$status"
	;;
check|mutant)
	extract
	DEFS=(-DENDIAN_CUR_BUILD)
	if [[ "$MODE" == mutant ]]; then DEFS+=(-DENDIAN_MUTANT_FLIP_LE16); fi
	"$CXX" "${CXXFLAGS[@]}" "${DEFS[@]}" -I"$WORK/cur" -I"$TEST" -o "$WORK/endian_test" \
		"$SRC/convert.cpp" "$TEST/endian_bits.cpp" "$TEST/endian_main.cpp"
	set +e
	"$WORK/endian_test" | tee "$WORK/$MODE.log"
	status=${PIPESTATUS[0]}
	set -e
	if [[ "$MODE" == check ]]; then
		# copy-emu is part of check: the source must exist, and its RESULT must pass.
		if [[ ! -f "$TEST/endian_copy_emul.cpp" ]]; then
			echo "RESULT FAIL: endian_copy_emul.cpp is missing (copy-emu check cannot run)" >&2
			exit 1
		fi
		"$CXX" -std=c++14 -w -o "$WORK/copy_emul" "$TEST/endian_copy_emul.cpp"
		set +e
		"$WORK/copy_emul" | tee "$WORK/copy-emu.log"
		copy_status=${PIPESTATUS[0]}
		set -e
		if [[ "$copy_status" -ne 0 && "$status" -eq 0 ]]; then status="$copy_status"; fi
	fi
	exit "$status"
	;;
uco)
	FILES=(F3DEX3 F3DFLX2 F5Indi_Naboo F5Rogue S2DEX ZSort ZSortBOSS)
	mkdir -p "$WORK/uco"
	for f in "${FILES[@]}"; do
		new="$SRC/uCodes/$f.cpp"
		ref_tmp="$SRC/uCodes/.endian_ref_$f.cpp"
		git -C "$RMG" show "$REF_REV:Source/3rdParty/mupen64plus-video-GLideN64/src/uCodes/$f.cpp" > "$ref_tmp"
		"$CXX" "${CXXFLAGS[@]}" -E -I"$SRC/uCodes" "$ref_tmp" -o "$WORK/uco/ref_$f.i"
		"$CXX" "${CXXFLAGS[@]}" -E -I"$SRC/uCodes" "$new" -o "$WORK/uco/new_$f.i"
		rm -f "$ref_tmp"
	done
	python3 -I - "$WORK/uco" "${FILES[@]}" <<'PYEOF'
import re, sys
work, files = sys.argv[1], sys.argv[2:]

def project_code(path):
    # Keep only project code: drop system headers and the endian headers, keep line markers out.
    out, keep = [], True
    for line in open(path, errors="surrogateescape").read().split("\n"):
        m = re.match(r'^# \d+ "(.*)"', line)
        if m:
            p = m.group(1)
            keep = ("GLideN64" in p or p.startswith("Source/")) and not p.endswith(("endian_rdram.h", "endian_tmem.h"))
            continue
        if keep and line.strip():
            out.append(line)
    return out

def norm(line):
    line = re.sub(r'__assert_rtn\(__func__,\s*"[^"]*",\s*\d+,', '__assert_rtn(__func__,FILE,LINE,', line)
    line = line.replace(".endian_ref_", "")
    line = re.sub(r'\.cpp"\),\s*\d+,', '.cpp"),LINE,', line)
    return re.sub(r'\s+', '', line)

total = 0
for f in files:
    a = [norm(x) for x in project_code(f"{work}/ref_{f}.i")]
    b = [norm(x) for x in project_code(f"{work}/new_{f}.i")]
    d = sum(1 for x, y in zip(a, b) if x != y) + abs(len(a) - len(b))
    print(f"{f}: {len(a)} project code lines, differing after normalization: {d}")
    total += d
print("uco total differing:", total)
sys.exit(1 if total else 0)
PYEOF
	;;
*)
	echo "unknown mode: $MODE" >&2
	exit 2
	;;
esac
