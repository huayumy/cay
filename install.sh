#!/bin/bash
set -e
cd "$(dirname "$0")"

echo "=== Cay install script (system /opt directory) ==="

# 依赖检查
for cmd in gcc make pkg-config; do
    if ! command -v "$cmd" &>/dev/null; then
        echo "ERROR: $cmd not found!"
        exit 1
    fi
done
if ! pkg-config --exists libcurl; then
    echo "ERROR: libcurl not found!"
    echo "Arch: sudo pacman -S curl"
    exit 1
fi
if ! pkg-config --exists libgit2; then
    echo "ERROR: libgit2 not found!"
    echo "Arch: sudo pacman -S libgit2"
    exit 1
fi

# 1. 编译
echo "[1/4] Compile cay"
make clean >/dev/null 2>&1 || true
make

# 2. 创建 /opt/cay
echo "[2/4] Create /opt/cay directory"
sudo install -d /opt/cay

# 3. 安装二进制
echo "[3/4] Install binary to /opt/cay"
sudo install -m755 cay /opt/cay/cay

# 4. 添加全局 PATH：profile.d(登录shell) + bash.bashrc(图形终端)
echo "[4/4] Add /opt/cay to global PATH"
PROFILE_FILE="/etc/profile.d/cay.sh"
if [ ! -f "${PROFILE_FILE}" ]; then
    echo 'export PATH="/opt/cay:$PATH"' | sudo tee "${PROFILE_FILE}" >/dev/null
    sudo chmod 644 "${PROFILE_FILE}"
fi

if ! grep -qF 'export PATH="/opt/cay:$PATH"' /etc/bash.bashrc 2>/dev/null; then
    echo 'export PATH="/opt/cay:$PATH"' | sudo tee -a /etc/bash.bashrc >/dev/null
fi

# 清理本地编译产物
make clean >/dev/null 2>&1 || true

echo ""
echo "✅ Cay installed to /opt/cay"
echo "👉 生效方式：关闭全部终端，重新打开新终端即可直接使用 cay"
echo ""
echo "运行： cay --help"
echo ""
echo "===== 卸载命令 ====="
echo "sudo ./uninstall.sh"
