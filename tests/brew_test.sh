#!/bin/bash
# Installs the packed command with Homebrew, as users do. It changes Homebrew's folders, so it runs only at GitHub.
set -euo pipefail
[ -n "${CI:-}" ] || { echo "This test installs packages; it runs only at GitHub." >&2; exit 2; }
cd "$(dirname "$0")/.."
version="$(sed -n 's/^VERSION *:= *//p' Makefile)"
archive="$PWD/build/dist/fragfx-cli-$version-macos.tar.gz"
tap="$(mktemp -d)"
trap 'rm -rf "$tap"' EXIT

# The formula of the release, but with the archive that was built just now.
mkdir "$tap/Formula"
.github/release.sh formula "v$version" "$(shasum -a 256 "$archive" | cut -d ' ' -f 1)" |
    sed "s#^  url .*#  url \"file://$archive\"#" > "$tap/Formula/fragfx.rb"
git -C "$tap" init --quiet --initial-branch main
git -C "$tap" add .
git -C "$tap" -c user.name=test -c user.email=test@localhost commit --quiet --message test

brew tap "$GITHUB_REPOSITORY" "$tap"
brew install "$GITHUB_REPOSITORY/fragfx"
brew test "$GITHUB_REPOSITORY/fragfx"
[ "$(fragfx --version)" = "fragfx $version" ]
codesign --verify "$(brew --prefix fragfx)/libexec/libafx.dylib"

# There is no game here, but the command must find its library and ffmpeg.
report="$(fragfx doctor || true)"
echo "$report"
grep -q "libexec/libafx.dylib" <<< "$report"
grep -q "/ffmpeg" <<< "$report"
