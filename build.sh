#!/bin/sh
set -eu

cd "$(dirname "$0")"
CXX=${CXX:-c++}
mkdir -p build

"$CXX" -std=c++26 -g -Wall -Wextra -Wpedantic -Iinclude \
    -c src/sqlpp.cpp -o build/sqlpp.o

rm -f build/libsqlpp.a
ar rcs build/libsqlpp.a build/sqlpp.o

"$CXX" -std=c++26 -g -Wall -Wextra -Wpedantic -Iinclude \
    tests/sqlpp_tests.cpp build/libsqlpp.a -lsqlite3 -lgtest_main -lgtest -pthread \
    -o build/sqlpp_tests

./build/sqlpp_tests "$@"
