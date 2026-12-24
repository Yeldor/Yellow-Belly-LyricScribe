#!/bin/bash
# Installs the plugins next to this file for the person who is logged in.
#
#   Open Terminal, type  bash  and a space, drag this file onto the window, press Return.
#
# It copies them into your own plug-in folders and removes the "downloaded from the internet"
# mark. macOS blocks plug-ins that carry that mark unless their maker pays Apple to be a
# registered developer, which this one isn't.
set -e
cd "$(dirname "$0")"
folder="$HOME/Library/Audio/Plug-Ins"
for plugin in *.vst3 *.component; do
    [ -d "$plugin" ] || continue
    case "$plugin" in *.vst3) dest="$folder/VST3";; *) dest="$folder/Components";; esac
    mkdir -p "$dest"
    rm -rf "$dest/$plugin"
    ditto "$plugin" "$dest/$plugin"
    xattr -dr com.apple.quarantine "$dest/$plugin" 2>/dev/null || true
    echo "Installed $dest/$plugin"
    found=1
done
if [ -z "$found" ]; then echo "No plugins found next to this file. Unzip the whole download first."; exit 1; fi
killall -9 AudioComponentRegistrar 2>/dev/null || true      # makes macOS notice a new Audio Unit now
echo "Done. Restart your DAW and rescan plugins."
