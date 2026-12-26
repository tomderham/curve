#!/bin/sh
# Builds and runs the Interface Loopback (In) FIFO, tap guard and ring tests, sanitized and at -O2.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_loopback_fifo.cpp" -o "$out/test_loopback_fifo"
"$out/test_loopback_fifo"

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_tap_guard.cpp" -o "$out/test_tap_guard"
"$out/test_tap_guard"

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined "$here/test_loopback_ring.cpp" -o "$out/test_loopback_ring"
"$out/test_loopback_ring"

clang++ -std=c++17 -O2 -Wall -Wextra -fsanitize=thread "$here/test_loopback_ring.cpp" -o "$out/test_loopback_ring_tsan"
"$out/test_loopback_ring_tsan" | tail -1
