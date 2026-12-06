#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/tests
python3 -m unittest discover -s tests -p 'test_*.py'
c++ -std=c++11 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined tests/discovery_policy_test.cpp -o build/tests/discovery_policy_test
build/tests/discovery_policy_test
