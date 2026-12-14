#!/bin/sh
# Werkzeug Toolbelt: the emulator tests (../../README.md, Tests).
#
# Runs Toolbelt in rp2040js (github.com/wokwi/rp2040js) with a Winbond-like
# flash model (tb-emu.ts): the installer, Toolbelt's boot2 and early entry,
# the menu over USB serial, starting apps, resets, the BOOT button, on 4 MB
# and 1 MB chips. Needs: node 18 or later, git, the firmware built in
# ../../build (cmake), and a C compiler (for ../mkimage).
#
#   test/emu/run.sh                 (RP2040JS=dir: an rp2040js checkout to use;
#                                    BASIC_UF2=...: Machdyne BASIC as an app, below)
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
TB=$(cd "$HERE/../.." && pwd)
FW=$(cd "$TB/.." && pwd)
BUILD=${TB_BUILD:-$TB/build}
RP=${RP2040JS:-$HERE/rp2040js}
RP_COMMIT=a4068f7b65aafd313a9bf41c1256252f7a0df0c6

[ -f "$BUILD/toolbelt.uf2" ] || { echo "build the firmware first (cmake in $BUILD)"; exit 1; }
if [ ! -d "$RP" ]; then
	git clone -q https://github.com/wokwi/rp2040js "$RP"
	git -C "$RP" checkout -q $RP_COMMIT
fi
[ -d "$RP/node_modules" ] || (cd "$RP" && npm install --silent)
cp "$HERE"/tb-*.ts "$RP/demo/"
make -s -C "$TB/test" mkimage

W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
APPS="apps/dirtyJtag.uf2=$FW/dirtyJtag.uf2 apps/musli.uf2=$FW/musli.uf2"
"$TB/test/mkimage" 4m "$W/t2_4m.img" "CONFIG.TXT=$(printf 'timeout = 2\r\ndefault = dirtyJtag.uf2\r\n')" $APPS >/dev/null
for L in 4m 1m; do
	"$TB/test/mkimage" $L "$W/t0_$L.img" "CONFIG.TXT=$(printf 'timeout = 0\r\ndefault = musli.uf2\r\n')" $APPS >/dev/null
done

cd "$RP"
export TB_BUILD="$BUILD" TB_FW="$FW"
fail=0
TB_IMAGE="$W/t2_4m.img" TB_OFF=$((0x3E0000)) TB_LAYOUT=4m npx tsx demo/tb-scenario.ts || fail=1
FLASH_MB=4 TB_IMAGE="$W/t0_4m.img" TB_OFF=$((0x3E0000)) TB_LAYOUT=4m npx tsx demo/tb-scenario2.ts || fail=1
FLASH_MB=1 TB_IMAGE="$W/t0_1m.img" TB_OFF=$((0xE0000)) TB_LAYOUT=1m npx tsx demo/tb-scenario2.ts || fail=1
TB_IMAGE="$W/t2_4m.img" npx tsx demo/tb-scenario3.ts || fail=1

# Machdyne BASIC as an app (optional; machdyne/basic targets/werkzeug, built
# with -DPICO_BOARD=machdyne_werkzeug): BASIC_UF2 the default build, and if
# given BASIC_1M_UF2 (-DWZ_FLASH_1MB=ON) and BASIC_UPPER_UF2 (-DWZ_TOOLBELT=OFF)
if [ -n "$BASIC_UF2" ]; then
	bimg() { cp "$2" "$W/werkzeug.uf2"; "$TB/test/mkimage" $1 "$3" \
		"CONFIG.TXT=$(printf 'timeout = 0\r\ndefault = werkzeug.uf2\r\n')" apps/werkzeug.uf2="$W/werkzeug.uf2" >/dev/null; }
	bimg 4m "$BASIC_UF2" "$W/b4.img"
	FLASH_MB=4 EXPECT=run TB_IMAGE="$W/b4.img" npx tsx demo/tb-basic.ts || fail=1
	bimg 1m "$BASIC_UF2" "$W/b1.img"
	FLASH_MB=1 EXPECT=refused TB_IMAGE="$W/b1.img" npx tsx demo/tb-basic.ts || fail=1
	if [ -n "$BASIC_1M_UF2" ]; then
		bimg 1m "$BASIC_1M_UF2" "$W/b1s.img"
		FLASH_MB=1 EXPECT=run TB_IMAGE="$W/b1s.img" npx tsx demo/tb-basic.ts || fail=1
	fi
	if [ -n "$BASIC_UPPER_UF2" ]; then
		FLASH_MB=4 OLD="$BASIC_UPPER_UF2" NEW="$BASIC_UF2" npx tsx demo/tb-basic2.ts || fail=1
	fi
fi
[ $fail = 0 ] && echo "emulator tests: all passed" || { echo "emulator tests: FAILED"; exit 1; }
