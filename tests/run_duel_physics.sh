#!/usr/bin/env bash
set -euo pipefail
build_dir="${1:-build-duel-physics}"
mkdir -p "$build_dir/generated"
printf "source_commit=%s\n" "$(git rev-parse HEAD)"
python3 datasrc/compile.py client_content_source > "$build_dir/generated/client_data.cpp"
python3 datasrc/compile.py network_source > "$build_dir/generated/protocol.cpp"
python3 datasrc/compile.py client_content_header > "$build_dir/generated/client_data.h"
python3 datasrc/compile.py content_types_header > "$build_dir/generated/data_types.h"
python3 datasrc/compile.py network_header > "$build_dir/generated/protocol.h"
if [[ "$(uname -s)" == Darwin ]]; then link_gc="-Wl,-dead_strip"; else link_gc="-Wl,--gc-sections"; fi
"${CXX:-c++}" -std=c++20 -O2 -Wall -Wextra -Werror -Wno-unused-parameter -ffunction-sections -fdata-sections -Isrc -I"$build_dir" \
 tests/duel_physics.cpp src/game/client/components/duel_agent.cpp src/game/client/components/pair_route.cpp src/game/client/components/freeze_transit.cpp src/game/client/components/pair_flight.cpp src/game/client/components/companion.cpp src/game/client/components/duel_simulation.cpp src/game/client/components/laser_rescue.cpp \
 src/game/client/prediction/gameworld.cpp src/game/client/prediction/entity.cpp src/game/client/prediction/entities/*.cpp \
 src/game/gamecore.cpp src/game/prng.cpp src/game/teamscore.cpp src/game/collision.cpp src/game/layers.cpp src/game/mapbugs.cpp \
 src/base/mem.cpp src/base/str.cpp src/base/hash.cpp "$build_dir/generated/client_data.cpp" "$build_dir/generated/protocol.cpp" \
 "$link_gc" -o "$build_dir/duel-physics"
"$build_dir/duel-physics"
