#!/bin/bash
# Builds dist/snom-sql.app. Signed ad hoc, which names no developer: it is not notarised.
set -euo pipefail
cd "$(dirname "$0")/.."
export PATH="$PATH:$HOME/.blood/bin"
command -v blood >/dev/null || { echo "Blood is not installed. See https://github.com/anomalyco/blood" >&2; exit 1; }
version=$(scripts/version.sh)
app=dist/snom-sql.app
work=$(mktemp -d); trap 'rm -r "$work"' EXIT
mkdir -p build
blood pkg fetch >/dev/null
blood build --release -o build/snom-sql >"$work/log" 2>&1 || { grep -E "rejected|unsupported|error" "$work/log" | head -20; exit 1; }
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources" "$work/icon.iconset"
for s in 16 32 128 256 512; do
    sips -s format png -z $s $s art/icon.svg --out "$work/icon.iconset/icon_${s}x$s.png" >/dev/null
    sips -s format png -z $((s * 2)) $((s * 2)) art/icon.svg --out "$work/icon.iconset/icon_${s}x$s@2x.png" >/dev/null
done
iconutil -c icns "$work/icon.iconset" -o "$app/Contents/Resources/icon.icns"
# The terms of this app, and of Blood, whose library is built into it.
blood_home="$HOME/.blood/toolchains/v$(sed -n 's/^    toolchain: "\(.*\)"$/\1/p' package.blood)"
cp LICENSE "$app/Contents/Resources/LICENSE.txt"
cp docs/credits.md "$app/Contents/Resources/credits.md"
cp "$blood_home/LICENSE" "$app/Contents/Resources/blood-LICENSE.txt"
cp "$blood_home/THIRD-PARTY-NOTICES.md" "$app/Contents/Resources/blood-notices.md"
cp "$blood_home/UNICODE-LICENSE.txt" "$app/Contents/Resources/blood-unicode-LICENSE.txt"
# Written beside the old one and moved over it, so a copy that is running keeps its own.
cp build/snom-sql "$app/Contents/MacOS/snom-sql.new"
strip -x "$app/Contents/MacOS/snom-sql.new" 2>/dev/null || true
mv "$app/Contents/MacOS/snom-sql.new" "$app/Contents/MacOS/snom-sql"
cat >"$app/Contents/Info.plist" <<P
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleName</key><string>snom-sql</string>
<key>CFBundleDisplayName</key><string>snom-sql</string>
<key>CFBundleIdentifier</key><string>com.blankeos.snom-sql</string>
<key>CFBundleExecutable</key><string>snom-sql</string>
<key>CFBundleIconFile</key><string>icon</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>$version</string>
<key>CFBundleVersion</key><string>$version</string>
<key>LSMinimumSystemVersion</key><string>15.0</string>
<key>LSApplicationCategoryType</key><string>public.app-category.developer-tools</string>
<key>CFBundleDocumentTypes</key><array><dict>
<key>CFBundleTypeName</key><string>Database file</string>
<key>CFBundleTypeRole</key><string>Editor</string>
<key>LSHandlerRank</key><string>Alternate</string>
<key>CFBundleTypeExtensions</key><array><string>db</string><string>sqlite</string><string>sqlite3</string><string>db3</string><string>gpkg</string><string>duckdb</string></array>
</dict></array>
<key>NSHighResolutionCapable</key><true/>
<key>NSLocalNetworkUsageDescription</key><string>To reach databases on your network.</string>
</dict></plist>
P
codesign --force --sign - "$app"
codesign --verify --strict "$app"
du -sh "$app"
