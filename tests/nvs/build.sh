#!/bin/bash
set -eu
src=$(cd "$(dirname "$0")" && pwd)
d=${1:-build/storage-trial/nvs}
mkdir -p "$d/objects"
components="${IDF_PATH:?Set IDF_PATH to the ESP-IDF used by the firmware}/components"
components=$(cd "$components" && pwd)
nvs=$components/nvs_flash
includes=(-I"$src/stubs" -I"$nvs/include" -I"$nvs/src" -I"$nvs/private_include" -I"$components/esp_common/include" -I"$components/esp_rom/include")
for file in nvs_storage nvs_page nvs_pagemanager nvs_types nvs_item_hash_list; do
  c++ -std=c++20 -O3 -DNO_DEBUG_STORAGE "${includes[@]}" -c "$nvs/src/$file.cpp" -o "$d/objects/$file.o"
done
cc -O3 "${includes[@]}" -c "$components/esp_rom/linux/esp_rom_crc.c" -o "$d/objects/crc.o"
cc -c main/qrcodegen.c -o "$d/objects/qr.o"
python3 - "$d" <<'PY'
from pathlib import Path
import sys
s=Path('main/main.cpp').read_text()
left=s.index('class Progress {')
right=s.index('\n}\n}\nextern',left)
(Path(sys.argv[1])/'progress.inc').write_text(s[left:right])
PY
c++ -std=c++20 -O3 -Wall -Wextra -Werror -Imain -I"$d" "${includes[@]}" "$src/replay.cpp" "$d"/objects/*.o -o "$d/replay"
