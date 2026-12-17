#!/usr/bin/env bash
set -euo pipefail
sha=$(git rev-parse HEAD)
tag=build-$sha
repo=wardmatter/sticky-music
version_at() {
  git show "$1:sticky-music.yaml" 2>/dev/null | sed -n 's/^    version: "\([0-9.]*\)"$/\1/p' || true
}
version=$(version_at HEAD)
title="Sticky Music $version · Build ${GITHUB_RUN_NUMBER:-local}"
if [[ -n "$version" && "$version" != "$(version_at HEAD^)" ]]; then
  tag="v$version"
  title="Sticky Music $version"
fi
notes="Seeed reTerminal Sticky (SSD1677) · ESPHome ${ESPHOME_VERSION:?}

[Flash via USB](https://espressif.github.io/esp-launchpad/minimal-launchpad/?flashConfigURL=https://raw.githubusercontent.com/wardmatter/sticky-music/main/launchpad.toml) · [Device Builder and encrypted OTA](https://github.com/$repo/blob/$sha/README.md#esphome-device-builder)

The factory image is for USB at address 0. For OTA, compile your personalized YAML. Source: $sha"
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
