#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
root=$(pwd -P)
user=$(id -un)
app=monitor
if [[ ${1:-} == --boot-launcher || ( ${1:-} == --unit && ${2:-} == launcher ) ]]; then app=launcher; fi
unit() {
    if [[ ! $root =~ ^/[a-zA-Z0-9_./-]+$ || ! $user =~ ^[a-zA-Z0-9_.-]+$ ]]; then
        echo "Use a checkout path and account name without spaces or special characters." >&2
        exit 1
    fi
    sed -e "s|/pi/monitor$|/pi/$app|" -e "s|@ROOT@|$root|g" -e "s|@USER@|$user|g" pi/ntv64.service.in
}
case ${1:-} in
    --unit) unit; exit 0 ;;
    --boot|--boot-launcher|--disable|--diagnostic|'') ;;
    *) echo "Usage: bash pi/install.sh [--diagnostic|--boot|--boot-launcher|--disable|--unit]" >&2; exit 2 ;;
esac
if (( EUID==0 )); then echo "Run as your Pi login user, without sudo." >&2; exit 1; fi
if ! grep -aq 'Raspberry Pi Zero 2 W' /proc/device-tree/model; then
    echo "This installer targets Raspberry Pi Zero 2 W." >&2
    exit 1
fi
if [[ ${1:-} == --disable ]]; then
    sudo systemctl disable --now ntv64.service
    echo "Console login returns on the next boot."
    exit 0
fi
sudo apt-get update
sudo apt-get install -y g++ linux-libc-dev python3 pkg-config libsdl2-dev
bash pi/test.sh
if [[ ${1:-} == --diagnostic ]]; then
    bash pi/build.sh --diagnostic
    echo "Run ./pi/diagnostic to check switches and LEDs."
    exit 0
fi
bash pi/build.sh
if [[ ${1:-} != --boot && ${1:-} != --boot-launcher ]]; then
    echo "Built pi/monitor, pi/launcher and pi/diagnostic. No boot settings changed."
    exit 0
fi
for group in video render audio input gpio; do
    getent group "$group" >/dev/null || { echo "Missing group $group" >&2; exit 1; }
done
tmp=$(mktemp -d)
trap 'rm -f "$tmp/ntv64.service"; rmdir "$tmp"' EXIT
unit >"$tmp/ntv64.service"
systemd-analyze verify "$tmp/ntv64.service"
sudo install -m 0644 "$tmp/ntv64.service" /etc/systemd/system/ntv64.service
sudo systemctl daemon-reload
sudo systemctl enable ntv64.service
echo "Enabled ntv64 for the next boot. Use Ctrl+Alt+F2 or SSH for a shell."
