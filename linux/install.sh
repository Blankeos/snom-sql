#!/bin/sh
# Puts snom-sql among this person's apps, without root. `./install.sh --remove` takes it away again and keeps the settings.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
share="${XDG_DATA_HOME:-$HOME/.local/share}"
app="$share/snom-sql/app"
entry="$share/applications/snom-sql.desktop"
icon="$share/icons/hicolor/scalable/apps/snom-sql.svg"
if [ -L "$HOME/.local/bin/snom-sql" ]; then rm "$HOME/.local/bin/snom-sql"; fi
rm -f "$entry" "$icon"
rm -rf "$app"
if [ "${1:-}" = "--remove" ]; then echo "snom-sql is gone. Your connections are still in ${XDG_CONFIG_HOME:-$HOME/.config}/snom-sql."; exit; fi
mkdir -p "$app" "$HOME/.local/bin" "$(dirname "$entry")" "$(dirname "$icon")"
cp -R "$here/snom-sql" "$here/lib" "$here/licenses" "$app/"
cp "$here/snom-sql.svg" "$icon"
sed "s|^Exec=.*|Exec=\"$app/snom-sql\" %f|" "$here/snom-sql.desktop" >"$entry"
ln -s "$app/snom-sql" "$HOME/.local/bin/snom-sql"
echo "snom-sql is among your apps now, and in ~/.local/bin."
