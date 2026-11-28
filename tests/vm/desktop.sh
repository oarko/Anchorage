#!/usr/bin/env bash
# Desktop integration in the test VM (SPEC §12): installs Anchorage, then asks KDE's own code
# what Dolphin's right-click menu and the Disks & Devices popup would offer, and checks that a
# second launch hands its request to the running Anchorage (one window).
#
#   tests/vm/desktop.sh            reset the VM, run, reset again
#   tests/vm/desktop.sh --keep     leave the VM running with Anchorage installed afterwards
#
# Works with ANCHORAGE_VM=fedora too.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
vm="$here/vm.sh"
keep=0
[ "${1:-}" = "--keep" ] && keep=1
step() { printf '\n== %s\n' "$*"; }
pass=0
fail=0
check() { # check "<what>" <0|1>
  if [ "$2" = 0 ]; then echo "PASS  $1"; pass=$((pass + 1)); else echo "FAIL  $1"; fail=$((fail + 1)); fi
}

step "Resetting the VM to the clean base image"
"$vm" stop >/dev/null 2>&1 || true
"$vm" reset
"$vm" start >/dev/null
"$vm" wait

step "Building and installing Anchorage, and the probe (needs KIO, VM only)"
"$vm" sync
"$vm" deps
"$vm" ssh -o BatchMode=yes 'set -e
  if command -v dnf >/dev/null; then
    # KIO headers from the repo may be newer than the KDE libraries in the base image: update the
    # whole KF6 set together so they match.
    rpm -q kf6-kio-devel >/dev/null 2>&1 || { sudo dnf -q -y upgrade "kf6-*" >/dev/null;
      sudo dnf -q -y install kf6-kio-devel >/dev/null; }
    command -v dbus-run-session >/dev/null || sudo dnf -q -y install dbus-daemon >/dev/null
  else
    dpkg -s libkf6kio-dev >/dev/null 2>&1 || { sudo env DEBIAN_FRONTEND=noninteractive apt-get update -q >/dev/null;
      sudo env DEBIAN_FRONTEND=noninteractive apt-get install -y -q libkf6kio-dev >/dev/null; }
  fi
  cmake -S ~/src -B ~/build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX=/usr -DBUILD_TESTING=OFF >/dev/null
  cmake --build ~/build | tail -1
  sudo cmake --install ~/build >/dev/null
  cmake -S ~/src/tests/vm/desktop_probe -B ~/probe -G Ninja >/dev/null
  cmake --build ~/probe | tail -1'

step "Dolphin's \"Anchorage\" submenu (KFileItemActions, the code Dolphin uses)"
menus=$("$vm" ssh -o BatchMode=yes 'QT_QPA_PLATFORM=offscreen ~/probe/desktop_probe menu \
  smb://nas.local/Media nfs://nas.local/export/photos network:/ remote:/ file:///home/test 2>/dev/null')
echo "$menus"
has() { grep -qF -- "MENU $1 => $2" <<<"$menus"; echo $?; }
check "smb:// folder: Add to fstab… and Mount At…" "$(has smb://nas.local/Media 'Add to fstab… | Mount At…')"
check "nfs:// folder: Add to fstab… and Mount At…" "$(has nfs://nas.local/export/photos 'Add to fstab… | Mount At…')"
check "Network view: Connect to Server…" "$(has network:/ 'Connect to Server…')"
check "Remote view: Connect to Server…" "$(has remote:/ 'Connect to Server…')"
check "local folder: Show in Anchorage" "$(has file:///home/test 'Show in Anchorage')"

step "Disks & Devices action (Solid predicate) against a hot-plugged test drive"
# A loop device set up by root is ignored by Solid (and Plasma's popup) for other users, so
# plug in a small virtual disk instead, like a USB drive. Gone when the VM stops.
vmname=anchorage-test
[ "${ANCHORAGE_VM:-kubuntu}" = fedora ] && vmname=anchorage-fedora
img="$HOME/.local/share/anchorage-vm/desktop-test-drive.img"
rm -f -- "$img"
truncate -s 64M "$img"
virsh -c qemu:///session attach-disk "$vmname" "$img" vdb --targetbus virtio --live >/dev/null
solid=$("$vm" ssh -o BatchMode=yes 'set -e
  for _ in $(seq 20); do [ -b /dev/vdb ] && break; sleep 1; done
  sudo mkfs.ext4 -q -L Documents /dev/vdb
  sleep 3
  QT_QPA_PLATFORM=offscreen ~/probe/desktop_probe solid /usr/share/solid/actions/anchorage-setup.desktop 2>/dev/null')
echo "$solid"
check "the action's predicate parses" "$(grep -q 'PREDICATE valid=true' <<<"$solid"; echo $?)"
check "it is offered for a plugged-in drive with a file system" "$(grep -qE 'SOLID /dev/vdb .* => yes' <<<"$solid"; echo $?)"

step "One window: a second launch hands over its request"
single=$("$vm" ssh -o BatchMode=yes 'set -u
  mkdir -p ~/.config
  v=$(QT_QPA_PLATFORM=offscreen anchorage --version 2>/dev/null | grep -oE "[0-9]+\.[0-9]+\.[0-9]+[^ ]*" | head -1)
  echo VERSION=$v
  printf "[Notification Messages]\nBetaWarning-%s=false\n" "$v" > ~/.config/anchoragerc
  # Fedora Qt logs to the journal unless stderr is a terminal: QT_FORCE_STDERR_LOGGING.
  dbus-run-session -- bash -c "
    QT_QPA_PLATFORM=offscreen QT_FORCE_STDERR_LOGGING=1 anchorage > /tmp/first.log 2>&1 &
    first=\$!
    sleep 4
    start=\$(date +%s)
    QT_QPA_PLATFORM=offscreen timeout 20 anchorage --show /home > /tmp/second.log 2>&1
    echo SECOND_EXIT=\$? SECONDS_TAKEN=\$(( \$(date +%s) - start ))
    sleep 2
    kill -0 \$first && echo FIRST_RUNNING=yes
    kill \$first
  "
  grep -c "Opened from the desktop: --show" /tmp/first.log | sed "s/^/FIRST_GOT=/"
  grep -vE "libEGL|MESA|does not support" /tmp/first.log | tail -5 | sed "s/^/first.log: /"')
echo "$single"
check "the second launch exits at once (exit 0)" "$(grep -qE 'SECOND_EXIT=0 SECONDS_TAKEN=[0-5]$' <<<"$single"; echo $?)"
check "the first Anchorage keeps running" "$(grep -q 'FIRST_RUNNING=yes' <<<"$single"; echo $?)"
check "the first Anchorage received --show" "$(grep -q 'FIRST_GOT=1' <<<"$single"; echo $?)"

echo
echo "$pass passed, $fail failed"
if [ "$keep" = 0 ]; then
  step "Resetting the VM"
  "$vm" stop >/dev/null
  "$vm" reset >/dev/null
  rm -f -- "$img"
fi
[ "$fail" = 0 ]
