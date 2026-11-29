#!/usr/bin/env bash
# Mount at login end to end in the test VM (SPEC §11a): Samba and NFS servers inside the VM,
# the installed helper and polkit rules, anchorage-login, and the logout cleanup.
#
#   tests/vm/login.sh          reset, run, reset
#   tests/vm/login.sh --keep   leave the VM running afterwards
#
# Works with ANCHORAGE_VM=fedora too.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
vm="$here/vm.sh"
keep=0
[ "${1:-}" = "--keep" ] && keep=1
step() { printf '\n== %s\n' "$*"; }

step "Resetting the VM to the clean base image"
"$vm" stop >/dev/null 2>&1 || true
"$vm" reset
"$vm" start >/dev/null
"$vm" wait
"$vm" sync

step "Installing Samba, the NFS server and Anchorage in the VM"
"$vm" deps
"$vm" ssh -o BatchMode=yes 'set -e
  if command -v dnf >/dev/null; then
    sudo dnf -q -y install samba nfs-utils cifs-utils >/dev/null 2>&1
  else
    sudo env DEBIAN_FRONTEND=noninteractive apt-get update -q >/dev/null
    sudo env DEBIAN_FRONTEND=noninteractive apt-get install -y -q samba nfs-kernel-server cifs-utils >/dev/null 2>&1
  fi
  cmake -S ~/src -B ~/build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX=/usr \
        -DBUILD_TESTING=OFF -DANCHORAGE_E2E=ON >/dev/null
  cmake --build ~/build | tail -1
  sudo cmake --install ~/build >/dev/null
  sudo install -m 755 ~/build/bin/anchorage-e2e-client /usr/local/bin/
  sudo systemctl daemon-reload
  sudo systemctl reload dbus'

step "Running the login-mount scenarios on the VM console (tty3)"
status=0
python3 "$here/login_scenarios.py" || status=$?

if [ "$keep" = 0 ]; then
  step "Resetting the VM"
  "$vm" stop >/dev/null 2>&1 || true
  "$vm" reset >/dev/null
fi
exit "$status"
