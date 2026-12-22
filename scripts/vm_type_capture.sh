#!/usr/bin/env bash
# vm_type_capture.sh
#
# Purpose: send key presses to a VMPal virtual machine and record the result.
# The script is for manual IME typing tests, for example the #161 test in Notepad.
#
# Use:
#   scripts/vm_type_capture.sh <vm-id> <output-folder> <step-name> [keys]
#
#   <vm-id>          The VM name or the start of its ID, as "vmpal list" shows it.
#   <output-folder>  A folder under txt/. The script creates shots/ and crops/ in it.
#   <step-name>      The file name of the screenshot, without the extension.
#   [keys]           Keys in the "vmpal ui key" format, for example "a b d space".
#                    Omit the keys to record the screen only.
#
# Output:
#   shots/<step-name>.jpg   The full screen of the VM.
#   crops/<step-name>.png   The top left part of the screen, where Notepad shows the text.
#   stdout                  The text of the focused Notepad document.
#
# The script needs vmpal.exe and Python with Pillow on the host PC.
# The script does not change the host PC outside the output folder.

set -u

if [ "$#" -lt 3 ]; then
    echo "Use: $0 <vm-id> <output-folder> <step-name> [keys]" >&2
    exit 2
fi

vm="$1"
out="$2"
name="$3"
keys="${4:-}"
vmpal="/c/Program Files/VMPal/cli/vmpal.exe"

mkdir -p "$out/shots" "$out/crops"

if [ -n "$keys" ]; then
    "$vmpal" ui "$vm" key "$keys" --observe none > /dev/null || exit 1
fi

# Give the candidate window time to draw.
sleep 1

shot="$(cygpath -w "$out/shots/$name.jpg")"
crop="$(cygpath -w "$out/crops/$name.png")"
"$vmpal" ui "$vm" screenshot -o "$shot" --max-width 1920 > /dev/null || exit 1

python -c "
import sys
from PIL import Image
image = Image.open(sys.argv[1])
image.crop((80, 60, 1040, 480)).save(sys.argv[2])
" "$shot" "$crop" || exit 1

"$vmpal" ui "$vm" tree --find "Text editor" 2>&1 | grep "document"
