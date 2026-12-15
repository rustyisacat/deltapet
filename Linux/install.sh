#!/usr/bin/env bash
# Installs build dependencies, builds DeltaPet, installs verified assets from the Mac release
# and enables autostart. Set SKIP_DEPS=1 to skip the package manager step.
set -euo pipefail
cd "$(dirname "$0")"

need() { command -v "$1" >/dev/null 2>&1; }
SUDO=""; [ "$(id -u)" -ne 0 ] && SUDO="sudo"
if [ "${SKIP_DEPS:-}" != 1 ]; then
  . /etc/os-release 2>/dev/null || true
  ids="${ID:-} ${ID_LIKE:-}"
  case " $ids " in
    *" arch "*|*" cachyos "*|*" manjaro "*) $SUDO pacman -S --needed --noconfirm base-devel cmake qt6-base qt6-multimedia qt6-wayland layer-shell-qt p7zip python curl ;;
    *" debian "*|*" ubuntu "*) $SUDO apt-get update && $SUDO apt-get install -y build-essential cmake qt6-base-dev qt6-multimedia-dev qt6-wayland liblayershellqtinterface-dev p7zip-full python3 curl || \
                              $SUDO apt-get install -y build-essential cmake qt6-base-dev qt6-multimedia-dev qt6-wayland p7zip-full python3 curl ;;
    *" fedora "*|*" rhel "*) $SUDO dnf install -y gcc-c++ cmake qt6-qtbase-devel qt6-qtmultimedia-devel qt6-qtwayland layer-shell-qt-devel p7zip p7zip-plugins python3 curl || \
                             $SUDO dnf install -y gcc-c++ cmake qt6-qtbase-devel qt6-qtmultimedia-devel qt6-qtwayland 7zip python3 curl ;;
    *" suse "*|*" opensuse"*) $SUDO zypper install -y gcc-c++ cmake qt6-base-devel qt6-multimedia-devel qt6-wayland layer-shell-qt6-devel 7zip python3 curl ;;
    *" void "*) $SUDO xbps-install -y base-devel cmake qt6-base-devel qt6-multimedia-devel qt6-wayland-devel p7zip python3 curl ;;
    *" alpine "*) $SUDO apk add build-base cmake qt6-qtbase-dev qt6-qtmultimedia-dev qt6-qtwayland-dev 7zip python3 curl ;;
    *) echo "Unknown distro: install Qt6 (Widgets, Multimedia, Network, Wayland), CMake, a C++ compiler, 7zip, python3, curl; optional: LayerShellQt. Then rerun with SKIP_DEPS=1." ;;
  esac
fi

SZ=""; for c in 7z 7zz 7za; do need "$c" && { SZ="$c"; break; }; done
[ -n "$SZ" ] || { echo "Need 7z/7zz (p7zip) to read the Mac disk image."; exit 1; }

tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
curl -fsSL -o "$tmp/Mac.dmg" https://github.com/rlaope/deltapet/releases/download/v1.3.1/DeltaPet-Mac.dmg
"$SZ" x -y -o"$tmp/mac" "$tmp/Mac.dmg" >/dev/null
python3 -I - "$tmp/mac/DeltaPet.app/Contents/Resources" "${XDG_DATA_HOME:-$HOME/.local/share}/deltapet/Resources" <<'PY'
import json,hashlib,sys,shutil
from pathlib import Path
root=Path(sys.argv[1]); out=Path(sys.argv[2])
cred=json.loads((root/'provenance.json').read_text())
for name,e in cred['files'].items():
    assert Path(name).parts[0] in('sprites','sounds') and '..' not in Path(name).parts
    d=(root/name).read_bytes(); assert hashlib.sha256(d).hexdigest()==e['sha256'],name
    (out/name).parent.mkdir(parents=True,exist_ok=True); (out/name).write_bytes(d)
for f in ('manifest.json','provenance.json','Tray.png'): shutil.copyfile(root/f,out/f)
print('assets verified')
PY

# Noelle's sprites and Snowgrave sound ship with the repository; add them to the resources.
python3 -I - "$PWD/noelle" "${XDG_DATA_HOME:-$HOME/.local/share}/deltapet/Resources" <<'PY'
import json, shutil, sys
from pathlib import Path
source, target = Path(sys.argv[1]), Path(sys.argv[2])
extra = json.loads((source / "manifest.json").read_text())
manifest = json.loads((target / "manifest.json").read_text())
manifest["sprites"].update(extra["sprites"])
manifest["sounds"].update(extra["sounds"])
for folder in ("sprites", "sounds"):
    shutil.copytree(source / folder, target / folder, dirs_exist_ok=True)
(target / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
print("noelle added")
PY

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build build -j"$(nproc)"
install -Dm755 build/deltapet "$HOME/.local/bin/deltapet"
install -Dm644 deltapet.desktop "${XDG_DATA_HOME:-$HOME/.local/share}/applications/deltapet.desktop"
# Autostart on login (GNOME, KDE, XFCE, ... and Hyprland via uwsm/xdg-autostart). Hyprland users
# without XDG autostart can add: o.launch_on_start("deltapet")  /  exec-once = deltapet
install -Dm644 deltapet.desktop "${XDG_CONFIG_HOME:-$HOME/.config}/autostart/deltapet.desktop"
echo "Installed. Run: deltapet   (control: deltapet --toggle | --gather | --campfire | --layer | --all | --quit)"
case ":$PATH:" in *":$HOME/.local/bin:"*) ;; *) echo "Note: add ~/.local/bin to your PATH." ;; esac
