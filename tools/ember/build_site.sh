#!/usr/bin/env bash
# SPDX-FileCopyrightText: Copyright 2026 Ember contributors
# SPDX-License-Identifier: GPL-3.0-or-later

# Writes the finished website: tools/ember/build_site.sh <owner/repo> <output folder> [release tag] [installer name]
# Without a release, the download button opens the release page.
set -euo pipefail
repo=$1 out=$2 tag=${3:-} setup=${4:-}
[[ $repo =~ ^[A-Za-z0-9._-]+/[A-Za-z0-9._-]+$ ]] || { echo "Not a repository: $repo" >&2; exit 1; }
download="https://github.com/$repo/releases/latest" version=
if [[ $tag =~ ^ember-v[0-9.]+$ && $setup =~ ^Ember-v[0-9.]+-Setup\.exe$ ]]; then
    download="https://github.com/$repo/releases/download/$tag/$setup"
    version="Version ${tag#ember-v}."
fi
root=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "$out"
cp "$root/site/style.css" "$root/site/home.png" "$root/dist/ember.svg" "$out/"
sed -e "s|__REPO__|$repo|g" -e "s|__DOWNLOAD__|$download|g" -e "s|__VERSION__|$version|g" "$root/site/index.html" > "$out/index.html"
if grep -n '__[A-Z]*__' "$out/index.html" | grep -v 'fills in'; then echo "A placeholder is left" >&2; exit 1; fi
