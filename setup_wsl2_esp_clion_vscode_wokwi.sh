#!/usr/bin/env bash
set -euo pipefail

# WSL2 setup script for: ESP-IDF + VS Code (Remote-WSL) + CLion (WSL toolchain) + Wokwi CLI
# Goal: source code + build tools live in WSL (fast). Editors (VS Code/CLion) run on Windows.
#
# Usage:
#   chmod +x setup_wsl2_esp_clion_vscode_wokwi.sh
#   ./setup_wsl2_esp_clion_vscode_wokwi.sh
#
# Notes:
# - Keep projects in Linux FS (e.g. ~/projects), NOT /mnt/c/... for performance.
# - After script: open folder in VS Code using `code .` from WSL.
# - For CLion: set Toolchain = WSL and CMake profile points to WSL (GUI steps in README).

ESP_IDF_VERSION="${ESP_IDF_VERSION:-v5.5.4}"
ESP_IDF_DIR="${ESP_IDF_DIR:-$HOME/esp/esp-idf}"

echo "==> Updating apt + installing packages"
sudo apt-get update -y
sudo apt-get install -y \
  git curl wget unzip zip \
  build-essential cmake ninja-build \
  gcc g++ gdb \
  python3 python3-pip python3-venv python3-setuptools python3-wheel \
  libffi-dev libssl-dev \
  usbutils \
  linux-tools-virtual hwdata \
  dfu-util

echo "==> Serial permissions (dialout)"
sudo usermod -aG dialout "$USER" || true

echo "==> Installing ESP-IDF (${ESP_IDF_VERSION}) into ${ESP_IDF_DIR}"
mkdir -p "$(dirname "$ESP_IDF_DIR")"
if [ ! -d "$ESP_IDF_DIR/.git" ]; then
  git clone -b "${ESP_IDF_VERSION}" --recursive https://github.com/espressif/esp-idf.git "$ESP_IDF_DIR"
else
  echo "    ESP-IDF already exists, skipping clone."
fi

echo "==> Installing ESP-IDF tools (python env, toolchains)"
pushd "$ESP_IDF_DIR" >/dev/null

# Install toolchains for every target this project builds:
#   esp32s3 -> CORE + UI, esp32c6 -> IOT, esp32h2 -> NODE (esp32 kept for misc/sims)
./install.sh esp32,esp32s3,esp32c6,esp32h2

# Make environment permanent in bashrc (safe idempotent append)
BASHRC="$HOME/.bashrc"
MARKER_BEGIN="# >>> esp-idf (auto) >>>"
MARKER_END="# <<< esp-idf (auto) <<<"

if ! grep -qF "$MARKER_BEGIN" "$BASHRC"; then
  cat >> "$BASHRC" <<'EOF'

# >>> esp-idf (auto) >>>
export IDF_PATH="$HOME/esp/esp-idf"
export PATH="$HOME/.local/bin:$PATH"
# Loads ESP-IDF environment when a shell starts
[ -f "$IDF_PATH/export.sh" ] && . "$IDF_PATH/export.sh"
# <<< esp-idf (auto) <<<
EOF
fi

# Load env for this shell now
. ./export.sh

echo "==> ESP-IDF check"
idf.py --version || true

popd >/dev/null

echo "==> Installing Wokwi CLI (binary) into ~/.local/bin"
mkdir -p "$HOME/.local/bin"
# Official installer downloads latest wokwi-cli binary and puts it in ~/.local/bin
curl -fsSL https://wokwi.com/ci/install.sh | sh

echo "==> Wokwi CLI check"
if command -v wokwi-cli >/dev/null 2>&1; then
  wokwi-cli --version || true
else
  echo "    WARNING: wokwi-cli not found in PATH. Open a new shell or ensure ~/.local/bin is on PATH."
fi

cat <<'DONE'

✅ WSL side is ready.

Next steps (quick):
  1) Close and reopen your WSL terminal (so new PATH + IDF env loads).
  2) Put your repo in: ~/projects/<repo>
  3) From WSL inside the repo:  code .
     (This opens Windows VS Code connected to WSL, if Remote-WSL is installed.)

USB flashing note:
  - For ESP boards, you must attach the USB device to WSL from Windows using usbipd-win.
  - See the included PowerShell helper script: win_usbipd_attach_esp.ps1

DONE
