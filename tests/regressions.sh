#!/bin/sh
# SPDX-License-Identifier: MIT
# Run after business_host.sh. Optional second argument is verified-boards.json.
set -eu
out=${1:-build/eco-qa}
cxx=${CXX:-c++}
for t in guards commands urgent interactions farewell music_queue music_transition music_delay; do
    "$cxx" -std=c++17 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -Imain "tests/$t.cpp" "$out/host/qr.o" -o "$out/$t"
    UBSAN_OPTIONS=halt_on_error=1 "$out/$t" > "$out/$t.log"
    tail -1 "$out/$t.log"
done
"$cxx" -std=c++17 -O3 -Wall -Wextra -Werror -Imain tests/feeding.cpp -o "$out/feeding"
"$out/feeding" > "$out/feeding.log"
tail -3 "$out/feeding.log"
"$cxx" -std=c++17 -O3 -Wall -Wextra -Werror -Imain tests/continuity.cpp -o "$out/continuity"
"$out/continuity" > "$out/continuity.log"
tail -1 "$out/continuity.log"
if [ "$#" -gt 1 ]; then
    flags=$(python3 -c 'import json,sys; print(*sorted({row["layout"] for row in json.load(open(sys.argv[1]))}))' "$2")
    "$cxx" -std=c++17 -O2 -Wall -Wextra -Werror -Imain tests/layouts.cpp "$out/host/qr.o" -o "$out/check_layouts"
    "$out/check_layouts" $flags > "$out/coordinates.log"
    cat "$out/coordinates.log"
fi

"$cxx" -std=c++17 -O2 -pthread -Wall -Wextra -Werror -Imain tests/split_frame.cpp "$out/host/qr.o" -o "$out/split_frame"
"$out/split_frame" > "$out/split-frame.log"
cat "$out/split-frame.log"

"$cxx" -std=c++17 -O2 -pthread -Wall -Wextra -Werror -fsanitize=address,undefined -Imain tests/partial.cpp "$out/host/qr.o" -o "$out/partial"
UBSAN_OPTIONS=halt_on_error=1 "$out/partial" > "$out/partial.log"
cat "$out/partial.log"

# Supply only the hardware headers. Exercise the real ownership and completion code.
mocks="$out/panel-mocks"
mkdir -p "$mocks/freertos"
for header in game_board.hpp esp_heap_caps.h esp_timer.h freertos/FreeRTOS.h freertos/task.h freertos/semphr.h; do
    : > "$mocks/$header"
done
for cores in 1 2; do
    "$cxx" -std=c++17 -O2 -pthread -Wall -Wextra -Werror -I"$mocks" -Imain \
        -DCONFIG_FREERTOS_NUMBER_OF_CORES=$cores tests/frame_output.cpp "$out/host/qr.o" -o "$out/panel-test-$cores"
    "$out/panel-test-$cores"
done
