#!/usr/bin/env bash
# Installs a package of this folder on a phone, over SSH.
#   bash install-over-ssh.sh [--yes] USER@ADDRESS [gtk|qt] [PORT]
# SSH asks for the password once, and sudo on the phone for its own. apt shows
# what it is going to do there and asks before doing it; with --yes it does not
# ask, for when there is no terminal to answer in.
set -euo pipefail

yes=
if [ "${1:-}" = --yes ]; then yes=-y; shift; fi
phone=${1:?usage: bash install-over-ssh.sh [--yes] USER@ADDRESS [gtk|qt] [PORT]}
ui=${2:-gtk}
port=${3:-22}
case $ui in gtk | qt) ;; *) echo "The interface is gtk or qt, not '$ui'." >&2; exit 2 ;; esac

folder=$(cd "$(dirname "$0")" && pwd)
socket=$(mktemp -d)
share=(-o "ControlPath=$socket/s")
trap 'ssh "${share[@]}" -p "$port" -O exit "$phone" 2>/dev/null || true; rm -rf "$socket"' EXIT

# One connection for everything.
echo "Connecting to $phone..."
ssh "${share[@]}" -o ControlMaster=yes -o ControlPersist=600 -o ConnectTimeout=15 -p "$port" "$phone" true
on_phone() { ssh "${share[@]}" -p "$port" "$phone" "$@"; }

arch=$(on_phone 'dpkg --print-architecture')
package=$(find "$folder" "$folder/.." "$folder/../.." -maxdepth 1 -name "rustdesk-mobile-${ui}_*_${arch}.deb" 2>/dev/null | sort -V | tail -1)
[ -n "$package" ] || { echo "There is no package of $ui for $arch next to this script." >&2; exit 1; }
name=$(basename "$package")

echo "Copying $name..."
on_phone "cat > '/tmp/$name'" < "$package"
want=$(sha256sum < "$package"); got=$(on_phone "sha256sum < '/tmp/$name'")
[ "$want" = "$got" ] || { echo "The copy on the phone is not the same as the package." >&2; exit 1; }

echo "Installing it..."
[ -t 0 ] && terminal=-t || terminal=-T
ssh $terminal "${share[@]}" -p "$port" "$phone" "sudo apt install $yes '/tmp/$name'; status=\$?; rm -f '/tmp/$name'; exit \$status"

echo
on_phone "dpkg-query -W -f 'Installed: \${Package} \${Version}\n' rustdesk-mobile-$ui"
on_phone 'if command -v gst-inspect-1.0 >/dev/null; then gst-inspect-1.0 droidvdec >/dev/null 2>&1 && echo "Hardware decoder droidvdec: found" || echo "Hardware decoder droidvdec: not found"; else echo "Hardware decoder: gst-inspect-1.0 is not there to look"; fi'
echo "Done. Close RustDesk on the phone if it was open, and open it again."
