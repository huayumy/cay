#!/bin/sh
# Offline tests for cay using tests/mock_aur.py (no real AUR access).
set -u
cd "$(dirname "$0")/.." || exit 1

if ! make -s; then
    echo "build failed"
    exit 1
fi

if ! command -v python3 >/dev/null 2>&1; then
    echo "python3 is required for tests"
    exit 1
fi

PORT=$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1]); s.close()')
python3 tests/mock_aur.py "$PORT" >/dev/null 2>&1 &
SRV=$!
TMP=$(mktemp -d)

cleanup() {
    kill "$SRV" 2>/dev/null
    rm -rf "$TMP"
}
trap cleanup EXIT INT TERM

i=0
while [ "$i" -lt 100 ]; do
    if curl -sf -A cay/1.1 "http://127.0.0.1:$PORT/rpc/?v=5&type=search&arg=yay" >/dev/null 2>&1; then
        break
    fi
    i=$((i + 1))
    sleep 0.1
done

export CAY_AUR_URL="http://127.0.0.1:$PORT"

FAILS=0
TOTAL=0

contains() {
    TOTAL=$((TOTAL + 1))
    case "$1" in
    *"$2"*) ;;
    *)
        echo "FAIL: $3"
        echo "  missing: $2"
        FAILS=$((FAILS + 1))
        ;;
    esac
}

expect_fail() {
    TOTAL=$((TOTAL + 1))
    if "$@" >/dev/null 2>&1; then
        echo "FAIL: expected failure: $*"
        FAILS=$((FAILS + 1))
    fi
}

out=$(./cay -Ss yay 2>&1)
contains "$out" "12.4.2-1" "-Ss shows version"
contains "$out" '"yogurt"' "-Ss decodes escaped quotes"
contains "$out" "助手" "-Ss decodes unicode escapes"
contains "$out" "votes" "-Ss shows votes"

expect_fail ./cay -Ss

out=$(./cay -Si yay 2>&1)
contains "$out" "jguer" "-Si shows maintainer"
contains "$out" "Popularity" "-Si shows popularity"

out=$(./cay -Si yay mockpkg 2>&1)
contains "$out" "yay" "-Si multiple: yay"
contains "$out" "mockpkg" "-Si multiple: mockpkg"

expect_fail ./cay -Si no-such-package

out=$(./cay -S --dry-run yay 2>&1)
contains "$out" "would install" "-S --dry-run plans install"
contains "$out" "yay" "-S --dry-run names package"

expect_fail ./cay -S --dry-run ../evil
expect_fail ./cay -Syu --dry-run yay

mkdir -p "$TMP/bin"
cat > "$TMP/bin/pacman" <<'EOF'
#!/bin/sh
case "$1" in
    -Qm) printf 'mockpkg 1.0-1\nyay 12.4.2-1\n' ;;
    -Q) exit 0 ;;
    *) exit 0 ;;
esac
exit 0
EOF
chmod +x "$TMP/bin/pacman"

out=$(PATH="$TMP/bin:$PATH" ./cay -Syu --dry-run 2>&1)
contains "$out" "mockpkg" "-Syu finds outdated package"
contains "$out" "2.0-1" "-Syu shows new version"
contains "$out" "would upgrade 1 package(s)" "-Syu counts upgrades"

out=$(PATH="$TMP/bin:$PATH" ./cay -R --dry-run yay 2>&1)
contains "$out" "pacman -Rns" "-R --dry-run shows command"

mkdir -p "$TMP/cache"
out=$(CAY_CACHE="$TMP/cache" ./cay -Sc --dry-run 2>&1)
contains "$out" "would remove" "-Sc --dry-run shows cache"

out=$(./cay -Ss __empty__ 2>&1)
contains "$out" "no results" "-Ss empty result"

expect_fail ./cay -Ss __blocked__

out=$(./cay --version 2>&1)
contains "$out" "cay 1.1.0" "--version"

out=$(./cay --help 2>&1)
contains "$out" "-Syu" "--help lists update"

expect_fail ./cay -Z

echo
if [ "$FAILS" -eq 0 ]; then
    echo "ok: $TOTAL checks passed"
    exit 0
fi
echo "FAILED: $FAILS of $TOTAL checks"
exit 1
