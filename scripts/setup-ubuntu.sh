#!/bin/bash
# Installs what building the app on Ubuntu 22.04 or newer takes, apart from Blood. Run it as root.
set -euo pipefail
export DEBIAN_FRONTEND=noninteractive
wgpu=v29.0.1.1
case $(uname -m) in
    x86_64) sum=95a4d90c071005a98d03eab348beaa6b07e16eb00d1dcdb9f8348f75eb97ec5a ;;
    aarch64) sum=015fcdf1dbae82e614a783cc38017e5399ae0927a889fe9b69c9b664bc61b47a ;;
    *) echo "There is no Blood for $(uname -m)." >&2; exit 1 ;;
esac
. /etc/os-release
apt-get update -qq
apt-get install -y -qq --no-install-recommends ca-certificates curl unzip
# Drawing needs Clang 19, which older systems get from LLVM itself.
if [ -z "$(apt-cache madison clang-19)" ]; then
    curl -fsSL https://apt.llvm.org/llvm-snapshot.gpg.key -o /etc/apt/trusted.gpg.d/llvm.asc
    echo "deb http://apt.llvm.org/$VERSION_CODENAME/ llvm-toolchain-$VERSION_CODENAME-19 main" >/etc/apt/sources.list.d/llvm.list
    apt-get update -qq
fi
apt-get install -y -qq --no-install-recommends clang-19 lld-19 git patchelf python3 sqlite3 libc6-dev \
    libwayland-dev libxkbcommon-dev libxcb1-dev libxcb-randr0-dev libfreetype-dev libharfbuzz-dev libfontconfig-dev \
    libdbus-1-dev libssl-dev libsqlite3-dev zlib1g-dev libvulkan1 mesa-vulkan-drivers fonts-dejavu-core
for name in clang lld ld.lld; do ln -sf "/usr/bin/$name-19" "/usr/local/bin/$name"; done
room=$(mktemp -d)
curl -fsSL --retry 3 -o "$room/wgpu.zip" "https://github.com/gfx-rs/wgpu-native/releases/download/$wgpu/wgpu-linux-$(uname -m)-release.zip"
echo "$sum  $room/wgpu.zip" | sha256sum --check --quiet
unzip -q "$room/wgpu.zip" -d "$room"
cp "$room"/lib/libwgpu_native.so /usr/local/lib/
cp -R "$room"/include/* /usr/local/include/
ldconfig
rm -r "$room"
