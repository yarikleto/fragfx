#!/bin/bash
# The steps of release.yml that are more than one command. Run from the project folder.
#   release.sh check TAG          fail unless TAG is this version of the program and the newest version tag
#   release.sh notes TAG          print the text of the release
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

\`\`\`bash
curl -L https://github.com/$GITHUB_REPOSITORY/releases/latest/download/fragfx-cli-macos.tar.gz | tar xz
./fragfx/fragfx doctor   # checks that everything is there
./fragfx/fragfx launch   # starts CS:GO with FragFX
\`\`\`

For demos and movies only: the game always starts with \`-insecure\`. FragFX is an independent project, not an official [HLAE](https://github.com/advancedfx/advancedfx) release.
END
    if [ -n "$before" ]; then
        printf '\n## Changes since %s\n\n' "$before"
        git log --no-merges --format='- %s' "$before..$tag"
    fi
    ;;
remove-older)
    gh release list --limit 100 --json tagName --jq '.[].tagName' | while read -r other; do
        [ "$other" = "$tag" ] || gh release delete "$other" --yes
    done
    ;;
*) sed -n 2,5p "$0"; exit 2 ;;
esac
