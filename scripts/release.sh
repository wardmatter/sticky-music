#!/usr/bin/env bash
set -euo pipefail
sha=$(git rev-parse HEAD)
tag=build-$sha
repo=wardmatter/sticky-music
title="Sticky Music · ${sha:0:10}"
notes="Seeed reTerminal Sticky (SSD1677). Merged USB image at offset 0x0. Source: $sha"
# Use a version tag on version changes. Other commits keep their unique build tags.
version_at() {
  git show "$1:sticky-music.yaml" 2>/dev/null | sed -n 's/^    version: "\([0-9.]*\)"$/\1/p' || true
}
version=$(version_at HEAD)
if [[ -n "$version" && "$version" != "$(version_at HEAD^)" ]]; then
  tag="v$version"
  title="Sticky Music $version"
  if [[ "$version" == 0.9.1 ]]; then
    notes="Opens Play with the last controlled speaker or its playing group. Falls back to the first available speaker or group.

- Six speakers per page
- Independent Wi-Fi and deep sleep timers (5, 10, 20, 30 minutes or Never)
- ESPHome Device Builder discovery and adoption

[Flash with ESP Launchpad](https://espressif.github.io/esp-launchpad/minimal-launchpad/?flashConfigURL=https://raw.githubusercontent.com/wardmatter/sticky-music/main/launchpad.toml)

$notes"
  fi
fi
mkdir -p dist
cp .esphome/build/sticky-music/build/firmware.factory.bin dist/sticky-music.factory.bin
cd dist
shasum -a 256 sticky-music.factory.bin > SHA256SUMS
if ! gh release view "$tag" -R "$repo" >/dev/null 2>&1; then
  gh release create "$tag" -R "$repo" --target "$sha" --latest=false \
    --title "$title" sticky-music.factory.bin SHA256SUMS \
    --notes "$notes"
fi
# Older builds get their own release but must never roll back the web installer.
if [[ $(gh api "repos/$repo/commits/main" --jq .sha) != "$sha" ]]; then exit 0; fi
[[ "$(gh api "repos/$repo/commits/$tag" --jq .sha)" == "$sha" ]] || exit 1
gh release download "$tag" -R "$repo" --dir . --clobber
shasum -a 256 -c SHA256SUMS
# Keep the public binary outside main. Build a tree with only the verified assets.
export GIT_AUTHOR_NAME=github-actions GIT_AUTHOR_EMAIL=41898282+github-actions[bot]@users.noreply.github.com
export GIT_COMMITTER_NAME="$GIT_AUTHOR_NAME" GIT_COMMITTER_EMAIL="$GIT_AUTHOR_EMAIL"
tree=$(for file in sticky-music.factory.bin SHA256SUMS; do
  printf '100644 blob %s\t%s\n' "$(git hash-object -w "$file")" "$file"
done | git mktree)
parent=()
if git ls-remote --exit-code origin refs/heads/installer >/dev/null; then
  git fetch --no-tags origin refs/heads/installer
  parent=(-p FETCH_HEAD)
fi
commit=$(git commit-tree "$tree" "${parent[@]}" -m "Publish $sha")
git push origin "$commit:refs/heads/installer"
gh release edit "$tag" -R "$repo" --latest
