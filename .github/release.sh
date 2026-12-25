#!/bin/bash
# The steps of release.yml that are more than one command. Run from the project folder.
#   release.sh check TAG          fail unless TAG is this version of the program and the newest version tag
#   release.sh notes TAG          print the text of the release
#   release.sh formula TAG SUM    print the Homebrew formula; SUM is the SHA-256 of the CLI's archive
#   release.sh readme TAG         put the address of the app into README.md
#   release.sh find-build SHA     wait for the build of this commit in ci.yml and print the number of the run
#   release.sh remove-older TAG   delete all other releases; their tags stay
set -euo pipefail
tag="$2"
versions() { git tag --list 'v[0-9]*' --sort=-v:refname; }

case "$1" in
check)
    version="v$(sed -n 's/^VERSION *:= *//p' Makefile)"
    [ "$tag" = "$version" ] || { echo "The tag is $tag, but the version in Makefile is $version." >&2; exit 1; }
    newest="$(versions | head -n 1)"
    [ "$tag" = "$newest" ] || { echo "$tag is older than $newest. Releasing it would remove the newer release." >&2; exit 1; }
    ;;
notes)
    before="$(versions | sed "1,/^$tag\$/d" | head -n 1)"
    cat <<END
FragFX makes movies from CS:GO demos on macOS. You need Steam with CS:GO (app 4465480) and ffmpeg.

**Desktop app:** download \`FragFX-${tag#v}-macos.dmg\` below, and [allow it once in System Settings](https://yarikleto.github.io/fragfx/desktop/).

**Command line (CLI):**

\`\`\`bash
brew tap $GITHUB_REPOSITORY https://github.com/$GITHUB_REPOSITORY
brew install $GITHUB_REPOSITORY/fragfx
\`\`\`

For demos and movies only: the game always starts with \`-insecure\`. FragFX is an independent project, not an official [HLAE](https://github.com/advancedfx/advancedfx) release.
END
    if [ -n "$before" ]; then
        printf '\n## Changes since %s\n\n' "$before"
        git log --no-merges --format='- %s' "$before..$tag"
    fi
    ;;
formula)
    cat <<END
# Written by .github/release.sh for each release. Do not edit it.
class Fragfx < Formula
  desc "Make movies from CS:GO demos"
  homepage "https://yarikleto.github.io/fragfx/"
  url "https://github.com/$GITHUB_REPOSITORY/releases/download/$tag/fragfx-cli-${tag#v}-macos.tar.gz"
  version "${tag#v}"
  sha256 "$3"
  license "MIT"

  depends_on "ffmpeg"
  depends_on :macos

  def install
    # The program looks for the library next to itself.
    libexec.install "fragfx", "libafx.dylib"
    bin.install_symlink libexec/"fragfx"
    prefix.install "THIRD-PARTY-LICENSES.txt"
  end

  test do
    assert_match version.to_s, shell_output("#{bin}/fragfx --version")
  end
end
END
    ;;
readme)
    sed -E -i.old "s#download/v[0-9.]+/#download/$tag/#; s#FragFX-[0-9.]+-macos\.dmg#FragFX-${tag#v}-macos.dmg#g" README.md
    rm README.md.old
    grep -q "download/$tag/FragFX-${tag#v}-macos.dmg" README.md
    ;;
find-build)
    for _ in $(seq 30); do # the tag may arrive before the run has begun
        run="$(gh run list --workflow ci.yml --commit "$2" --event push --limit 1 --json databaseId --jq '.[].databaseId')"
        [ -z "$run" ] || break
        sleep 10
    done
    [ -n "$run" ] || { echo "ci.yml has not built $2. Push the commit to main before its tag." >&2; exit 1; }
    gh run watch "$run" --interval 20 --exit-status >&2
    echo "$run"
    ;;
remove-older)
    gh release list --limit 100 --json tagName --jq '.[].tagName' | while read -r other; do
        [ "$other" = "$tag" ] || gh release delete "$other" --yes
    done
    ;;
*) sed -n 2,8p "$0"; exit 2 ;;
esac
