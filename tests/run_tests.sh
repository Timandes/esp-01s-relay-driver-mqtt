#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/tests
python3 -m unittest discover -s tests -p 'test_*.py'
c++ -std=c++11 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined tests/discovery_policy_test.cpp -o build/tests/discovery_policy_test
build/tests/discovery_policy_test
for mode in manual mdns; do
  for auth in none auth; do
    flags=()
    if [ "$mode" = mdns ]; then flags+=(-DMQTT_MDNS_DISCOVERY_ENABLED); fi
    if [ "$auth" = auth ]; then flags+=(-DMQTT_AUTH_ENABLED); fi
    c++ -std=c++11 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -Itests/fakes ${flags[@]+"${flags[@]}"} tests/runtime_test.cpp -o build/tests/runtime-test
    build/tests/runtime-test
  done
done
c++ -std=c++11 -Wall -Wextra -Werror -Itests/fakes -DLEGACY_CONFIG tests/runtime_test.cpp -o build/tests/legacy-test
build/tests/legacy-test
c++ -std=c++11 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -Itests/fakes -DMQTT_MDNS_DISCOVERY_ENABLED tests/runtime_regression_test.cpp -o build/tests/regression
for scenario in explicit-switch srv-change zero-port remaining-address removed-backup same-ip same-ip-during-connect rapid-failures-led success-resets-retry; do
  build/tests/regression "$scenario"
done

c++ -std=c++11 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined tests/wifi_policy_test.cpp -o build/tests/wifi-policy
build/tests/wifi-policy
c++ -std=c++11 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined tests/wifi_store_test.cpp -o build/tests/wifi-store
build/tests/wifi-store
c++ -std=c++11 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined tests/wifi_portal_test.cpp -o build/tests/wifi-portal
build/tests/wifi-portal

c++ -std=c++11 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -Itests/fakes/provisioning tests/wifi_mdns_lifecycle_test.cpp -o build/tests/wifi-mdns-lifecycle
build/tests/wifi-mdns-lifecycle

c++ -std=c++11 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -Itests/fakes/provisioning tests/wifi_runtime_test.cpp -o build/tests/wifi-runtime
for scenario in first-ap-mode-event first-ap-only ap-security inter-tick-reconnect deferred-disconnect disconnect-before-ip disconnect-no-event disconnect-no-event-wrap stale-sdk blank-fs bad-fs bad-ap portal success timeout store-failure mqtt-only; do
  build/tests/wifi-runtime "$scenario"
done

arduinojson_include="${ARDUINOJSON_INCLUDE:-}"
if [ -z "$arduinojson_include" ]; then
  for candidate in "$HOME/Documents/Arduino/libraries/ArduinoJson/src" "$HOME/Arduino/libraries/ArduinoJson/src"; do
    if [ -f "$candidate/ArduinoJson.h" ]; then arduinojson_include="$candidate"; break; fi
  done
fi
if [ ! -f "$arduinojson_include/ArduinoJson.h" ]; then
  echo "Set ARDUINOJSON_INCLUDE to the installed ArduinoJson 7 src directory" >&2
  exit 1
fi
c++ -std=c++11 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -Itests/fakes/provisioning -I"$arduinojson_include" tests/wifi_command_test.cpp -o build/tests/wifi-command
build/tests/wifi-command
