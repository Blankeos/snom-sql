#!/bin/sh
# Prints the version. package.blood holds it, and main.blood says the same to the app itself.
set -eu
cd "$(dirname "$0")/.."
version=$(sed -n 's/^    version: "\(.*\)"$/\1/p' package.blood)
said=$(sed -n 's/^pub const APP_VERSION: str = "\(.*\)"$/\1/p' main.blood)
[ -n "$version" ] && [ "$version" = "$said" ] || { echo "package.blood says $version and main.blood says $said." >&2; exit 1; }
echo "$version"
