#!/usr/bin/env bash
set -euo pipefail

project_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
test_dir="$(mktemp -d)"
trap 'rm -rf -- "$test_dir"' EXIT
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -pthread -I"$project_dir/main" \
    "$project_dir/tests/test_core.c" "$project_dir/main/uart_ring_buffer.c" \
    "$project_dir/main/protocol.c" -o "$test_dir/test_core"
"$test_dir/test_core"
