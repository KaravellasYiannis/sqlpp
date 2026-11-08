#!/bin/bash
set -eu

cd "$(dirname "$0")"
CXX=${CXX:-g++}
mode=debug

usage() { echo "Usage: $0 [debug|release] [-- GoogleTest arguments]"; }
while [[ $# -gt 0 ]]; do
    case "$1" in
        debug|release) mode=$1 ;;
        --) shift; break ;;
        -h|--help) usage; exit 0 ;;
        *) usage >&2; exit 2 ;;
    esac
    shift
done

flags=(-O0 -g)
if [[ $mode == release ]]; then flags=(-O2 -g -DNDEBUG); fi
output="build/$mode"
mkdir -p "$output"

if ! "$CXX" -std=c++26 -freflection -dM -E -x c++ /dev/null 2>/dev/null |
    grep '^#define __cpp_impl_reflection ' > /dev/null; then
    echo "sqlpp tests require C++26 reflection (GCC 16+ with -freflection)." >&2
    exit 1
fi

echo "[$mode] Compiling tests with $CXX -std=c++26 -freflection ${flags[*]}"
"$CXX" -std=c++26 -freflection "${flags[@]}" -Wall -Wextra -Wpedantic -I. \
    tests/sqlpp_tests.cpp tests/header_test.cpp \
    -lsqlite3 -lgtest_main -lgtest -pthread \
    -o "$output/sqlpp_tests"

echo "[$mode] Running runtime tests"
"./$output/sqlpp_tests" "$@"

echo "[$mode] Checking compiler diagnostics (these examples must fail compilation)"
for source in diagnostics/compile_fail/*.cpp; do
    log="$output/$(basename "$source" .cpp).log"
    expected=$(sed -n 's|^// expected-error: ||p' "$source")
    if "$CXX" -std=c++26 -freflection "${flags[@]}" -fsyntax-only -I. "$source" > "$log" 2>&1; then
        printf '[%s] FAIL: %s compiled successfully; expected an error\n' "$mode" "$source" >&2
        exit 1
    fi
    # Require the banner on its own lines, so compiler escaping cannot hide it.
    if ! grep -Fx '==================== SQLPP ERROR ====================' "$log" > /dev/null || \
        ! grep -Fx '=====================================================' "$log" > /dev/null; then
        printf '[%s] FAIL: %s is missing the multiline sqlpp error banner\n' "$mode" "$source" >&2
        cat "$log" >&2
        exit 1
    fi
    # Check message fragments without depending on compiler backtrace formatting.
    if [ -z "$expected" ] || ! grep -E "^$source:[0-9]+:" "$log" > /dev/null; then
        printf '[%s] FAIL: %s is missing diagnostic expectations or source location\n' "$mode" "$source" >&2
        cat "$log" >&2
        exit 1
    fi
    while IFS= read -r fragment; do
        if ! grep -F -- "$fragment" "$log" > /dev/null; then
            printf '[%s] FAIL: %s is missing: %s\n' "$mode" "$source" "$fragment" >&2
            cat "$log" >&2
            exit 1
        fi
    done <<< "$expected"
    while IFS= read -r fragment; do
        if [ -n "$fragment" ] && grep -F -- "$fragment" "$log" > /dev/null; then
            printf '[%s] FAIL: %s contains unwanted diagnostic: %s\n' "$mode" "$source" "$fragment" >&2
            cat "$log" >&2
            exit 1
        fi
    done < <(sed -n 's|^// unexpected-error: ||p' "$source")
    echo "[$mode] PASS: $(basename "$source" .cpp)"
done
echo "[$mode] All tests passed"
