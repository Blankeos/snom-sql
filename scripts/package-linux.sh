#!/bin/bash
# Builds the app on Linux and packs it for a release: dist/snom-sql-ARCH-linux.tar.gz and .sha256.
# Needs what docs/platforms.md lists. What it runs on is decided by the oldest system it is built on.
set -euo pipefail
cd "$(dirname "$0")/.."
export PATH="$PATH:$HOME/.blood/bin"
version=$(scripts/version.sh)
name=snom-sql-$(uname -m)-linux
out=dist/$name
mkdir -p build
rm -rf "$out"
mkdir -p "$out/lib" "$out/licenses"
blood pkg fetch >/dev/null
blood build --release -o build/snom-sql
cp build/snom-sql "$out/snom-sql"
# Everything else it uses is on every desktop. This one is not, so it comes along.
cp -L "${WGPU_LIB:-/usr/local/lib/libwgpu_native.so}" "$out/lib/"
strip "$out/snom-sql" "$out/lib/libwgpu_native.so"
patchelf --set-rpath '$ORIGIN/lib' "$out/snom-sql"
cp art/icon.svg "$out/snom-sql.svg"
cp linux/snom-sql.desktop "$out/"
install -m 755 linux/install.sh "$out/install.sh"
cp LICENSE "$out/licenses/LICENSE.txt"
cp docs/credits.md "$out/licenses/credits.md"
cp linux/wgpu-LICENSE.txt linux/phosphor-LICENSE.txt "$out/licenses/"
blood_home=$(dirname "$(readlink -f "$(command -v blood)")")
[ -f "$blood_home/LICENSE" ] || blood_home="$HOME/.blood/toolchains/v$(sed -n 's/^    toolchain: "\(.*\)"$/\1/p' package.blood)"
cp "$blood_home/LICENSE" "$out/licenses/blood-LICENSE.txt"
cp "$blood_home/THIRD-PARTY-NOTICES.md" "$out/licenses/blood-notices.md"
cp "$blood_home/UNICODE-LICENSE.txt" "$out/licenses/blood-unicode-LICENSE.txt"
# An empty file is an empty database.
: >"$out/try.db"
"$out/snom-sql" --query "$PWD/$out/try.db" "select 1" >/dev/null
rm "$out/try.db"
tar -C dist --owner=0 --group=0 -czf "dist/$name.tar.gz" "$name"
(cd dist && sha256sum "$name.tar.gz" | tee "$name.tar.gz.sha256")
echo "snom-sql $version, $(du -h "dist/$name.tar.gz" | cut -f1) packed and $(du -sh "$out" | cut -f1) unpacked"
