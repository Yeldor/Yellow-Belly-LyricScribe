@PRODUCT@ @VERSION@  (macOS: VST3 and Audio Unit, Apple silicon and Intel)

INSTALL
1. Close your DAW.
2. Open Terminal (press Command-Space, type Terminal, press Return).
3. Type  bash  and a space, drag "install.sh" from this folder onto the Terminal window, press Return.
4. Open your DAW and rescan plugins. Every plugin in the family starts with "@BRAND@", so
   searching for that finds them all.

WHY THE TERMINAL?
Apple charges developers a yearly fee to vouch for their downloads, and this free plugin isn't
registered. macOS therefore blocks it until its "downloaded from the internet" mark is removed.
install.sh does that and copies the plugins into place. It is a short text file: read it first
if you like.

BY HAND
Copy the .vst3 to       ~/Library/Audio/Plug-Ins/VST3
and the .component to   ~/Library/Audio/Plug-Ins/Components
(in Finder: Go > Go to Folder), then run this in Terminal:
    find ~/Library/Audio/Plug-Ins -name "@PRODUCT@.*" -prune -exec xattr -dr com.apple.quarantine {} +

UPDATE
Press the yellow UPDATE button at the bottom of the plugin, then restart your DAW.

REMOVE
Delete the two files named above.

Provided as is, without warranty. Test at low volume first.
The licence, terms, privacy policy and credits are in the Legal folder.

VST(R) is a registered trademark of Steinberg Media Technologies GmbH.
