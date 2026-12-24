#!/bin/bash
# Builds and packs the macOS version of every plugin in this repo: VST3 and Audio Unit,
# each for Apple silicon and Intel in one file.
#
#   brandkit/mac-build.sh          the zips land in dist/mac
#
# Needs the Xcode command line tools, CMake and Ninja. JUCE is fetched if there is no local copy.
# Shared by every plugin: edit it in PluginCommon and run sync.py.
set -euo pipefail
cd "$(dirname "$0")/.."
out="$PWD/dist/mac"; work="$PWD/build-mac"
rm -rf "$out"; mkdir -p "$out"

# Each processor is built on its own and joined afterwards, because some libraries pick their
# fastest code when they are configured and can only do that for one processor at a time.
for arch in arm64 x86_64; do
    cmake -S . -B "$work/$arch" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=$arch
    targets=()
    while IFS='|' read -r target _; do targets+=("${target}_VST3" "${target}_AU"); done < <(cat "$work/$arch"/brandkit/*.txt)
    cmake --build "$work/$arch" --target "${targets[@]}"
done

while IFS='|' read -r target product key version slug; do
    stage="$work/stage/$key"
    rm -rf "$stage"; mkdir -p "$stage"
    for kind in VST3/vst3 AU/component; do
        rel="${target}_artefacts/Release/${kind%/*}/$product.${kind#*/}"
        bundle="$stage/$product.${kind#*/}"
        binary="$bundle/Contents/MacOS/$product"
        ditto --norsrc --noextattr "$work/arm64/$rel" "$bundle"
        lipo -create "$work/arm64/$rel/Contents/MacOS/$product" "$work/x86_64/$rel/Contents/MacOS/$product" -output "$binary"
        strip -x "$binary"
        codesign --force --sign - --timestamp=none "$bundle"      # not an Apple developer signature: see install.sh
        codesign --verify --strict "$bundle"
        for must in "BRANDKIT_VERSION=$version" "$key"; do
            grep -q "$must" "$binary" || { echo "$binary was built without $must"; exit 1; }
        done
    done
    cp brandkit/mac-install.sh "$stage/install.sh"
    chmod +x "$stage/install.sh"
    sed -e "s/@PRODUCT@/$product/g" -e "s/@VERSION@/$version/g" -e "s/@BRAND@/${slug//-/ }/g" brandkit/mac-readme.txt > "$stage/READ ME FIRST.txt"
    if [ -f packaging/mac-readme.txt ]; then cat packaging/mac-readme.txt >> "$stage/READ ME FIRST.txt"; fi

    mkdir "$stage/Legal"
    for f in LICENSE TERMS.md PRIVACY.md THIRD-PARTY-NOTICES.txt; do cp "$f" "$stage/Legal/$(basename "${f%.*}").txt"; done

    zip="$out/$slug-${key%-mac}-$version-mac.zip"
    ditto -c -k --norsrc --noextattr --noqtn "$stage" "$zip"
    echo "packed $(basename "$zip"): $(lipo -archs "$stage/$product.vst3/Contents/MacOS/$product")"
done < <(cat "$work/arm64"/brandkit/*.txt)
