#!/usr/bin/env bash
# Build, flash and judge one UniXNU boot attempt on the A71.
#
#   scripts/boot-test.sh analyze     pull last_kmsg from recovery and judge it
#   scripts/boot-test.sh build       build firmware and boot image only
#   scripts/boot-test.sh flash       build, pack and write boot.img to the device
#   scripts/boot-test.sh cycle       flash, then wait for the device and analyze
#
# It never reboots the device: booting is the one manual step. The script only
# writes a freshly verified image, checks the readback, and waits for adb to
# come back before it reads the log.
set -euo pipefail

here=$(cd "$(dirname "$0")/.." && pwd)
unixnu=${UNIXNU_ROOT:-$(cd "$here/../UniXNU" && pwd)}
uefi=${UNIXNU_UEFI:-$(cd "$here/../uefi" && pwd)}
boot_part=/dev/block/by-name/boot
part_bytes=$((64 * 1024 * 1024)) # SM-A715F boot partition
tmp_img=/tmp/boot-a71.img

log() { printf '%s\n' "$*"; }
die() { printf 'error: %s\n' "$*" >&2; exit 1; }

build() {
  log "== firmware"
  (cd "$unixnu" && ./unixnu build firmware --uefi "$uefi" -D "$here")
  python3 "$here/scripts/verify.py" fw --uefi "$uefi"
  log "== boot image"
  (cd "$unixnu" && ./unixnu bootimg --uefi "$uefi" -D "$here")
  img=$(ls -1 "$unixnu"/out/a71/*/a71/boot/boot.img | tail -1)
  log "== image: $img ($(stat -c %s "$img") bytes)"
  sha256sum "$img"
}

need_device() {
  adb get-state >/dev/null 2>&1 || die "no adb device; boot the phone into recovery"
}

flash() {
  need_device
  img=$(ls -1 "$unixnu"/out/a71/*/a71/boot/boot.img | tail -1)
  size=$(stat -c %s "$img")
  [ "$size" -le "$part_bytes" ] || die "image $size exceeds boot partition $part_bytes"

  adb push "$img" "$tmp_img" >/dev/null
  adb shell "dd if=$tmp_img of=$boot_part bs=1M; sync"
  adb shell "rm -f $tmp_img"

  local readback local_md5
  readback=$(adb shell "dd if=$boot_part bs=1M count=$((size / 1048576 + 1)) 2>/dev/null | md5sum" | cut -d' ' -f1)
  local_md5=$(head -c "$size" "$img" | md5sum | cut -d' ' -f1)
  [ "$readback" = "$local_md5" ] || die "readback $readback != image $local_md5"
  log "== flashed: $readback"

  adb shell 'rm -f /tmp/boot-a71.img' 2>/dev/null || true
}

analyze() {
  local dest="$here/artifacts/android/sec_log-$(date +%Y%m%d-%H%M%S).txt"
  mkdir -p "$here/artifacts/android"
  adb pull /proc/last_kmsg "$dest" >/dev/null
  log "== log: $dest"
  python3 "$here/scripts/verify.py" log "$dest"
}

wait_for_device() {
  log "== waiting for recovery (boot the phone now)"
  adb wait-for-device
}

case ${1:-cycle} in
  analyze) analyze ;;
  build)   build ;;
  flash)   build; flash ;;
  cycle)   build; flash; wait_for_device; analyze ;;
  *)       die "unknown command: $1 (analyze|build|flash|cycle)" ;;
esac
