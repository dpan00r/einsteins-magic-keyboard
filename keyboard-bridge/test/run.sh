#!/bin/sh
# Tests assistant.c, typist.c and us_layout.c with the real model on this computer. Needs only cc.
# With --lines, types each line of standard input and prints the text and selection.
set -e
cd "$(dirname "$0")"
ms=../../components/makes_sense
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
cc -std=gnu11 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Werror \
    -Istubs -I../src -I../../components/kb_device/include -I$ms/engine -I$ms/keyboard \
    -DDATA="\"$ms/data/\"" -o "$out/test" \
    assistant_test.c ../src/assistant.c ../src/typist.c ../src/us_layout.c $ms/engine/*.c $ms/keyboard/*.c -lm
"$out/test" "$@"
