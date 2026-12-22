#!/bin/sh
set -eu
cd "$(dirname "$0")"
src="$(cd ../lab2 && pwd)"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

compile() {
    cc -std=c11 -Wall -Wextra -O0 -g "$@"
}

cp input.txt expected.txt "$tmp/"
cd "$tmp"
compile "$src/child1.c" -o child1
compile "$src/child2.c" "$src/io.c" -o child2
compile '-DCHILD1_PATH="./child1"' '-DCHILD2_PATH="./child2"' \
    "$src/parent.c" "$src/io.c" -o parent

export LC_ALL=C.UTF-8
strace -ff -s 100 -o trace -e trace=%process,pipe,pipe2,dup2,dup3,close,read,write \
    ./parent < input.txt > output.txt
if ! cmp expected.txt output.txt; then
    echo "Неожиданный результат" >&2
    cat output.txt >&2
    exit 1
fi
cat output.txt
for log in trace.*; do
    printf '\nPID %s\n' "${log#trace.}"
    cat "$log"
done
