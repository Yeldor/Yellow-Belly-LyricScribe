#!/bin/bash
# Installs the zips from mac-build.sh like a user would and checks every plugin in them.
# It replaces plugins of the same name, so it is meant for a throwaway machine.
#
#   brandkit/mac-check.sh <folder with the zips>         needs pluginval
set -uo pipefail
fail=0
folder="$HOME/Library/Audio/Plug-Ins"
pluginval="${PLUGINVAL:-/Applications/pluginval.app/Contents/MacOS/pluginval}"
for zip in "$1"/*.zip; do
    echo "=== $(basename "$zip")"
    tmp=$(mktemp -d)
    ditto -x -k "$zip" "$tmp"
    find "$tmp" -exec xattr -w com.apple.quarantine "0081;00000000;Safari;" {} +      # as if a browser had downloaded it
    bash "$tmp/install.sh" || { echo "FAIL: install.sh"; fail=1; }
    for component in "$tmp"/*.component; do
        name=$(basename "$component" .component)
        au="$folder/Components/$name.component"; vst3="$folder/VST3/$name.vst3"
        for b in "$au" "$vst3"; do
            codesign --verify --strict "$b" || { echo "FAIL: signature of $b"; fail=1; }
            if xattr -r "$b" | grep -q quarantine; then echo "FAIL: $b is still quarantined"; fail=1; fi
        done
        info() { plutil -extract "AudioComponents.0.$1" raw "$au/Contents/Info.plist"; }
        for try in 1 2 3 4 5; do      # macOS needs a moment to notice a new Audio Unit
            log=$(auval -v "$(info type)" "$(info subtype)" "$(info manufacturer)" 2>&1) && break
            sleep 5
        done
        if echo "$log" | grep -q "AU VALIDATION SUCCEEDED"; then echo "ok: auval $name"; else echo "$log" | tail -40; echo "FAIL: auval $name"; fail=1; fi
        for b in "$vst3" "$au"; do
            if log=$("$pluginval" --strictness-level 5 --timeout-ms 300000 --validate "$b" 2>&1); then echo "ok: pluginval $(basename "$b")"
            else echo "$log" | tail -60; echo "FAIL: pluginval $(basename "$b")"; fail=1; fi
        done
    done
    rm -rf "$tmp"
done
exit $fail
