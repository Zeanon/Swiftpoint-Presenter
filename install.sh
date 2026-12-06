#!/usr/bin/env bash
# Build and install Swiftpoint Presenter from this source tree, then reload the udev rules.
# Usage: ./install.sh [--prefix DIR] [--build-dir DIR]
# Build dependencies must already be installed (see CONTRIBUTING.md).
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
prefix=/usr
build_dir="$root/build"

while (( $# )); do
  case "$1" in
    --prefix)    prefix="${2:?--prefix needs a value}"; shift 2 ;;
    --build-dir) build_dir="${2:?--build-dir needs a value}"; shift 2 ;;
    -h|--help)   sed -n '2,4p' "${BASH_SOURCE[0]}" | sed 's/^# \?//'; exit 0 ;;
    *) echo "error: unknown option: $1" >&2; exit 1 ;;
  esac
done

if (( EUID == 0 )); then
  echo "error: run this script as a regular user; sudo is used only for the install step." >&2
  exit 1
fi

cmake -S "$root" -B "$build_dir" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$prefix" \
  -DPACKAGE_TARGETS=OFF
cmake --build "$build_dir" --parallel

sudo cmake --install "$build_dir"
sudo udevadm control --reload-rules
sudo udevadm trigger

echo
echo "Swiftpoint Presenter installed to $prefix."
echo "Reconnect your presenter (or re-pair Bluetooth devices) so the new udev rules apply."
