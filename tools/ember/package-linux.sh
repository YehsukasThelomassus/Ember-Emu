#!/usr/bin/env bash
# SPDX-FileCopyrightText: Copyright 2026 Ember contributors
# SPDX-License-Identifier: GPL-3.0-or-later

# Makes Ember's AppImage and tar.gz: package-linux.sh <bin folder of the build> <output folder>
# Both carry every library but the system's own (glibc, X11/Wayland clients, GPU driver, Vulkan loader).
set -euo pipefail
bin=$1; mkdir -p "$2"; out=$(cd "$2" && pwd)
id=io.github.yehsukasthelomassus.ember
version_file=dist/ember_version.txt; [ -f "$version_file" ] || version_file=dist/frizti_version.txt
version=$(tr -d '\r' < "$version_file")
version=$(grep -m1 -oE '^[0-9]+(\.[0-9]+){0,2}$' <<< "$version")
name="Ember-v$version-Linux-x86_64"; if [ "${VARIANT:-v3}" != v3 ]; then name+="-$VARIANT"; fi
test -x "$bin/ember"

tools=${RUNNER_TEMP:-/tmp}/linuxdeploy; mkdir -p "$tools"
for tool in linuxdeploy linuxdeploy-plugin-qt; do
  file="$tools/$tool-x86_64.AppImage"
  [ -x "$file" ] || curl -fsSL --retry 3 -o "$file" "https://github.com/linuxdeploy/$tool/releases/download/continuous/$tool-x86_64.AppImage"
  chmod +x "$file"
done

work=$(mktemp -d); app="$work/ember"; mkdir -p "$app/usr/bin" "$app/usr/share/licenses/ember"
mkdir -p "$out/symbols"
objcopy --only-keep-debug "$bin/ember" "$out/symbols/ember.debug"
cp "$bin/ember" "$work/program"; strip "$work/program"; mkdir "$work/bin"; mv "$work/program" "$work/bin/ember"
cp dist/ember.png "$work/$id.png"
cp LICENSE.txt "$app/usr/share/licenses/ember/"; cp -r LICENSES "$app/usr/share/licenses/ember/"
if [ -d "$bin/licenses" ]; then cp -r "$bin/licenses/." "$app/usr/share/licenses/"; fi
if [ -f "$bin/nx2_switches.txt" ]; then cp "$bin/nx2_switches.txt" "$app/usr/bin/"; fi
export APPIMAGE_EXTRACT_AND_RUN=1 QMAKE="$QT_ROOT_DIR/bin/qmake" ARCH=x86_64
export EXTRA_QT_MODULES=waylandcompositor EXTRA_PLATFORM_PLUGINS='libqwayland-egl.so;libqwayland-generic.so'
export LDAI_VERSION="$version" LDAI_OUTPUT="$out/$name.AppImage" OUTPUT="$out/$name.AppImage"
"$tools/linuxdeploy-x86_64.AppImage" --appdir "$app" --executable "$work/bin/ember" \
  --exclude-library 'libvulkan.so*' --desktop-file "dist/$id.desktop" --icon-file "$work/$id.png" \
  --plugin qt --output appimage
test -s "$out/$name.AppImage"; test -f "$app/usr/bin/qt.conf"
ln -s usr/bin/ember "$app/ember"

# Never in a package: Frizti's recipes, anything of a player's, the Vulkan loader.
if find "$app" \( -name '*.nx2recipe' -o -iname '*.keys' -o -iname '*.nca' -o -iname '*.nsp' -o -iname '*.xci' -o -name 'libvulkan.so*' \) | grep .; then
  echo "::error::Must not ship"; exit 1
fi
tar -I pigz -C "$work" -cf "$out/$name.tar.gz" ember
tar -I pigz -C "$out/symbols" -cf "$out/$name-symbols.tar.gz" ember.debug; rm -r "$out/symbols"

# It must start, and end when asked to: on an X server whose screen exists only in memory, without a graphics card, and with nothing
# of the build machine's Qt in its environment.
mkdir -p "$work/home"
xvfb-run -a --server-args="-screen 0 1280x720x24" sh -c 'exec env -i HOME="$1" PATH=/usr/bin:/bin LANG=C.UTF-8 DISPLAY="$DISPLAY" XAUTHORITY="$XAUTHORITY" timeout -k 20 40 "$2"' - "$work/home" "$app/ember" > "$work/start.log" 2>&1 && code=0 || code=$?
tail -n 20 "$work/start.log"
# 124: ran for 40 s and ended when asked to, as the end of a session or Steam asks. 137: had to be killed.
case $code in
  124) echo "Ember starts, and ends when asked to" ;;
  137) echo "::error::Ember did not end on SIGTERM"; exit 1 ;;
  *) echo "::error::Ember ended by itself with code $code"; exit 1 ;;
esac
(cd "$out" && sha256sum -- * > "$work/SHA256SUMS.txt" && mv "$work/SHA256SUMS.txt" .); cat "$out/SHA256SUMS.txt"
