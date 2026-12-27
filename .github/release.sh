#!/bin/bash
# Publishes the version in Makefile from this Mac: "make release". Needs gh, signed in. If it stops halfway, run it again.
#   release.sh all TAG            everything below: tests, builds, publishes
#   release.sh check TAG          fail unless TAG is this version of the program and the newest version tag
#   release.sh notes TAG          print the text of the release
#   release.sh formula TAG SUM    print the Homebrew formula; SUM is the SHA-256 of the CLI's archive
#   release.sh readme TAG         put the address of the app into README.md
#   release.sh publish TAG        push the tag and create the release from build/dist/
#   release.sh update-links TAG   push the formula and the README to main
#   release.sh remove-older TAG   delete all other releases; their tags stay
set -euo pipefail
tag="$2"
export GITHUB_REPOSITORY=yarikleto/fragfx GH_REPO=yarikleto/fragfx
cli="fragfx-cli-${tag#v}-macos.tar.gz"
app="FragFX-${tag#v}-macos.dmg"
published() { [ "$(gh release view "$tag" --json isDraft --jq .isDraft 2> /dev/null)" = false ]; }
# The newest first. Tags such as v1.0.0-test are not versions.
versions() { git tag --list --sort=-v:refname | grep -E '^v[0-9]+\.[0-9]+\.[0-9]+$'; }

case "$1" in
all)
    gh auth status > /dev/null
    git fetch --quiet --tags origin main
    if ! published; then
        [ -z "$(git status --porcelain)" ] || { echo "Commit or remove your changes first." >&2; exit 1; }
        [ "$(git rev-parse HEAD)" = "$(git rev-parse origin/main)" ] || { echo "This is not the newest main." >&2; exit 1; }
        git rev-parse --quiet --verify "refs/tags/$tag" > /dev/null || git tag "$tag"
        [ "$(git rev-parse "$tag^{commit}")" = "$(git rev-parse HEAD)" ] || { echo "$tag belongs to another commit." >&2; exit 1; }
        "$0" check "$tag"
        make test
        make dist
        "$0" publish "$tag"
    fi
    "$0" update-links "$tag"
    gh workflow run docs.yml # the site links to the newest release
    "$0" remove-older "$tag"
    ;;
check)
    version="v$(sed -n 's/^VERSION *:= *//p' Makefile)"
    [ "$tag" = "$version" ] || { echo "The tag is $tag, but the version in Makefile is $version." >&2; exit 1; }
    newest="$(versions | head -n 1)"
    [ "$tag" = "$newest" ] || { echo "$tag is older than $newest. Releasing it would remove the newer release." >&2; exit 1; }
    ;;
notes)
    before="$(versions | grep -A 1 -Fx "$tag" | sed -n 2p)"
    cat <<END
FragFX makes movies from CS:GO demos on macOS. You need Steam with CS:GO (app 4465480) and ffmpeg.

**Desktop app:** \`FragFX-${tag#v}-macos.dmg\` below. This is an unverified build: Apple has not signed or checked it, so macOS blocks it until you [allow it in System Settings](https://yarikleto.github.io/fragfx/desktop/#install-the-app). You can also [build it yourself](https://yarikleto.github.io/fragfx/cli/#build-it-yourself) or use the command line.

**Command line (CLI):**

\`\`\`bash
brew tap $GITHUB_REPOSITORY https://github.com/$GITHUB_REPOSITORY
brew install $GITHUB_REPOSITORY/fragfx
\`\`\`

For demos and movies only: the game always starts with \`-insecure\`. FragFX is an independent project, not an official [HLAE](https://github.com/advancedfx/advancedfx) release.
END
    if [ -n "$before" ]; then
        printf '\n## Changes since %s\n\n' "$before"
        git log --no-merges --invert-grep --grep='^Point Homebrew' --format='- %s' "$before..$tag"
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
publish)
    git push --quiet origin "refs/tags/$tag"
    (cd build/dist && shasum -a 256 "$app" "$cli" > SHA256SUMS)
    # A draft is what an interrupted attempt leaves behind.
    published || gh release create "$tag" "build/dist/$app" "build/dist/$cli" build/dist/SHA256SUMS \
        --verify-tag --title "FragFX ${tag#v}" --notes "$("$0" notes "$tag")"
    ;;
update-links)
    self="$PWD/$0" # main may have another version of this script
    folder="$(mktemp -d)"
    trap 'git worktree remove --force "$folder/main" 2> /dev/null; rm -rf "$folder"' EXIT
    gh release download "$tag" --pattern "$cli" --dir "$folder"
    sum="$(shasum -a 256 "$folder/$cli" | cut -d ' ' -f 1)"
    git worktree add --quiet --detach "$folder/main" origin/main
    for _ in 1 2 3; do # somebody may push at the same moment
        git fetch --quiet origin main
        (
            cd "$folder/main"
            git reset --quiet --hard origin/main
            mkdir -p Formula
            bash "$self" formula "$tag" "$sum" > Formula/fragfx.rb
            bash "$self" readme "$tag"
            git add Formula README.md
            git diff --cached --quiet || git commit --quiet --message "Point Homebrew and the README to $tag"
        )
        git -C "$folder/main" push --quiet origin HEAD:main && exit 0
    done
    exit 1
    ;;
remove-older)
    gh release list --limit 100 --json tagName --jq '.[].tagName' | while read -r other; do
        [ "$other" = "$tag" ] || gh release delete "$other" --yes
    done
    ;;
*) sed -n 3,10p "$0"; exit 2 ;;
esac
