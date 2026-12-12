#ifndef MQTT_RUNTIME_H
#define MQTT_RUNTIME_H

#include <Ticker.h>
#include <stdio.h>
#include "mqtt_discovery_policy.h"
#ifdef MQTT_MDNS_DISCOVERY_ENABLED
#include <ESP8266mDNS.h>
#endif

// A numeric macro lets existing config.h files keep the historical default.
#ifndef MQTT_PORT
#define MQTT_PORT 1883
#endif

namespace mqtt_runtime {
enum class LedState : uint8_t { Offline, Connecting, Online };
static volatile LedState ledState = LedState::Offline;
static volatile bool pwmError = false;
static uint32_t lastLedFlip = 0;
#ifdef ON_BOARD_LED
static Ticker ledTimer;
static void ledTick() {
    const LedState state = ledState;
    const uint32_t interval = state == LedState::Offline ? 1000 :
                              state == LedState::Connecting ? 300 : pwmError ? 30 : 0;
    if (!interval) {
        digitalWrite(ON_BOARD_LED, ON_BOARD_LED_NORMAL_STATE);
    } else if (uint32_t(millis() - lastLedFlip) >= interval) {
        digitalWrite(ON_BOARD_LED, !digitalRead(ON_BOARD_LED));
        lastLedFlip = millis();
    }
}
#endif
static void setLed(LedState state) {
    if (ledState != state) {
        // Switching between two blink rates must not postpone the next edge forever.
        if (ledState == LedState::Online || state == LedState::Online) lastLedFlip = millis();
        ledState = state;
    }
#ifdef ON_BOARD_LED
    if (state == LedState::Online && !pwmError)
        digitalWrite(ON_BOARD_LED, ON_BOARD_LED_NORMAL_STATE);
#endif
}
static bool online = false;
static volatile bool networkLost = false;
static WiFiEventHandler disconnectHandler;
static uint32_t networkAddress = 0;
static mqtt::Retry manualRetry;
static bool configured = true;
#ifdef MQTT_MDNS_DISCOVERY_ENABLED
static mqtt::Candidates candidates;
static mqtt::Retry queryRetry;
static MDNSResponder::hMDNSServiceQuery query = nullptr;
static bool mdnsStarted = false;
static bool refreshQuery = false;
static uint32_t queryGeneration = 0, queryStartedAt = 0;
static int activeIndex = -1;
static uint32_t activeRevision = 0;

static bool matchesInstance(const char* domain) {
    if (!domain) return false;
    const char* filter = MQTT_MDNS_SERVICE_INSTANCE;
    if (!filter || !*filter) return true;
    static const char suffix[] = "._mqtt._tcp.local";
    const size_t length = strlen(filter);
    return strlen(domain) == length + sizeof(suffix) - 1 &&
           !strncmp(domain, filter, length) && !strcmp(domain + length, suffix);
}
static void stopQuery() {
    ++queryGeneration; // invalidate callbacks before releasing library storage
    if (query) { MDNS.removeServiceQuery(query); query = nullptr; }
}
static void resetDiscovery() {
    stopQuery();
    if (mdnsStarted) MDNS.close();
    mdnsStarted = false;
    refreshQuery = false;
    candidates.clear(); queryRetry.reset(); activeIndex = -1;
}
static bool hasCandidates() {
    for (size_t i = 0; i < mqtt::Candidates::capacity; ++i)
        if (candidates.at(i).address) return true;
    return false;
}
static void refreshQueryCache() {
    stopQuery(); candidates.clear(); queryRetry.reset(); refreshQuery = false;
}
static void discoveryTick() {
    if (refreshQuery) refreshQueryCache();
    const uint32_t now = millis();
    if (!query && queryRetry.ready(now)) {
        if (!mdnsStarted) {
            char hostname[24];
            snprintf(hostname, sizeof(hostname), "esp-%06x", ESP.getChipId());
            mdnsStarted = MDNS.begin(hostname);
            if (!mdnsStarted) {
                MDNS.close(); queryRetry.fail(now, random(201)); return;
            }
        }
        const uint32_t generation = ++queryGeneration;
        queryStartedAt = now;
        query = MDNS.installServiceQuery("mqtt", "tcp",
            [generation](const MDNSResponder::MDNSServiceInfo& raw,
                         MDNSResponder::AnswerType type, bool added) {
                if (generation != queryGeneration || refreshQuery) return;
                // Core exposes non-const accessors; copy the short-lived view, never retain it.
                auto info = raw;
                const char* name = info.serviceDomain();
                if (!matchesInstance(name)) return;
                const uint32_t endpointParts = uint32_t(MDNSResponder::AnswerType::ServiceDomain) |
                    uint32_t(MDNSResponder::AnswerType::HostDomainAndPort) |
                    uint32_t(MDNSResponder::AnswerType::IP4Address);
                if (!(uint32_t(type) & endpointParts)) return;
                const uint32_t parts = uint32_t(type);
                if (!added && (parts & uint32_t(MDNSResponder::AnswerType::ServiceDomain))) {
                    candidates.remove(name); return;
                }
                // Core 3.1.2 retains the old A list when SRV changes its target.
                // A first SRV arrives before A data; a subsequent SRV with A data
                // therefore requires a fresh query to avoid pairing old IP/new port.
                if (added && (parts & uint32_t(MDNSResponder::AnswerType::HostDomainAndPort)) &&
                    info.IP4AddressAvailable()) {
                    candidates.remove(name); refreshQuery = true; return;
                }
                // A expiry callbacks run AFTER removal: keep remaining valid addresses.
                if (!info.IP4AddressAvailable() || !info.hostPortAvailable() || !info.hostPort()) {
                    candidates.remove(name); return;
                }
                const auto addresses = info.IP4Adresses();
                if (!addresses.empty() && uint32_t(addresses.front()) && info.hostPort()) {
                    candidates.update(name, uint32_t(addresses.front()), info.hostPort(), millis());
                    queryRetry.reset();
                } else candidates.remove(name);
            });
        if (!query) { ++queryGeneration; queryRetry.fail(millis(), random(201)); }
        else Serial.printf("MQTT discovery query at %lu ms\n", (unsigned long)now);
    }
    if (mdnsStarted) MDNS.update();
    if (refreshQuery) { refreshQueryCache(); return; }
    if (query && !hasCandidates() && uint32_t(millis() - queryStartedAt) >= 2000) {
        stopQuery(); queryRetry.fail(millis(), random(201));
    }
}
static void failedActive(uint32_t now) {
    if (activeIndex >= 0 && candidates.at(activeIndex).address &&
        candidates.at(activeIndex).revision == activeRevision)
        candidates.failed(activeIndex, now, random(201));
}
#else
static void failedActive(uint32_t now) { manualRetry.fail(now, random(201)); }
#endif

static bool wifiReady() {
    return WiFi.status() == WL_CONNECTED && uint32_t(WiFi.localIP()) != 0;
}
static void resetNetwork(uint32_t address) {
    online = false;
    setLed(LedState::Offline);
    client.disconnect();
#ifdef MQTT_MDNS_DISCOVERY_ENABLED
    resetDiscovery();
#endif
    manualRetry.reset();
    networkAddress = address;
    if (address) Serial.printf("WiFi IPv4 ready at %lu ms\n", (unsigned long)millis());
}
} // namespace mqtt_runtime

inline void mqttLedBegin() {
#ifdef ON_BOARD_LED
    mqtt_runtime::lastLedFlip = millis();
    mqtt_runtime::ledTimer.attach_ms(10, mqtt_runtime::ledTick);
#endif
}
inline void mqttLedSetPwmError(bool failed) { mqtt_runtime::pwmError = failed; }
inline void mqttRuntimeNetworkChanged() {
    mqtt_runtime::networkLost = true;
    mqtt_runtime::setLed(mqtt_runtime::LedState::Offline);
}
inline void mqttRuntimeBegin() {
    mqtt_runtime::disconnectHandler = WiFi.onStationModeDisconnected(
        [](const WiFiEventStationModeDisconnected&) {
            mqtt_runtime::networkLost = true;
            mqtt_runtime::setLed(mqtt_runtime::LedState::Offline);
        });
    wiFiClient.setTimeout(1000);
    client.setSocketTimeout(1);
#ifndef MQTT_MDNS_DISCOVERY_ENABLED
    mqtt_runtime::configured = MQTT_HOST && *MQTT_HOST && MQTT_PORT > 0 && MQTT_PORT <= 65535;
    client.setServer(MQTT_HOST, MQTT_PORT);
#endif
}
inline bool mqttRuntimeReady() {
    return mqtt_runtime::online && !mqtt_runtime::networkLost && mqtt_runtime::wifiReady() &&
           uint32_t(WiFi.localIP()) == mqtt_runtime::networkAddress && client.connected();
}
inline void mqttRuntimeTick() {
    using namespace mqtt_runtime;
    const uint32_t address = wifiReady() ? uint32_t(WiFi.localIP()) : 0;
    if (networkLost) { networkLost = false; resetNetwork(address); }
    else if (address != networkAddress) resetNetwork(address);
    if (!address) { setLed(LedState::Offline); return; }
#ifdef MQTT_MDNS_DISCOVERY_ENABLED
    discoveryTick();
#endif
    if (networkLost || !wifiReady() || uint32_t(WiFi.localIP()) != address) {
        networkLost = false;
        resetNetwork(wifiReady() ? uint32_t(WiFi.localIP()) : 0); return;
    }
    if (online) {
        if (client.connected()) return;
        online = false; setLed(LedState::Offline); failedActive(millis());
    }
    if (!configured) return;
#ifdef MQTT_MDNS_DISCOVERY_ENABLED
    const int index = candidates.next(millis());
    if (index < 0) return;
    const auto endpoint = candidates.at(index); // callbacks may change the table while TCP yields
    activeIndex = index; activeRevision = endpoint.revision;
    client.setServer(IPAddress(endpoint.address), endpoint.port);
    Serial.printf("MQTT endpoint ready at %lu ms; connecting at %lu ms, port %u\n",
                  (unsigned long)endpoint.readyAt, (unsigned long)millis(), endpoint.port);
#else
    if (!manualRetry.ready(millis())) return;
    Serial.printf("MQTT connecting at %lu ms, port %u\n", (unsigned long)millis(), unsigned(MQTT_PORT));
#endif
    setLed(LedState::Connecting);
    const String clientId = composeClientId();
#ifdef MQTT_AUTH_ENABLED
    bool connected = client.connect(clientId.c_str(), MQTT_USERNAME, MQTT_PASSWORD);
#else
    bool connected = client.connect(clientId.c_str());
#endif
    if (connected && !networkLost && wifiReady() && uint32_t(WiFi.localIP()) == address) {
        Serial.printf("MQTT connected at %lu ms\n", (unsigned long)millis());
        connected = subscribeMqttTopic() && client.connected();
    } else connected = false;
    if (networkLost || !wifiReady() || uint32_t(WiFi.localIP()) != address) {
        networkLost = false;
        resetNetwork(wifiReady() ? uint32_t(WiFi.localIP()) : 0); return;
    }
    if (connected) {
        online = true;
        manualRetry.reset();
#ifdef MQTT_MDNS_DISCOVERY_ENABLED
        if (activeIndex >= 0 && candidates.at(activeIndex).revision == activeRevision)
            candidates.succeeded(activeIndex);
#endif
        setLed(LedState::Online);
        Serial.printf("MQTT subscriptions submitted at %lu ms\n", (unsigned long)millis());
    } else {
        Serial.printf("MQTT connection/subscription failed at %lu ms, state %d\n",
                      (unsigned long)millis(), client.state());
        client.disconnect(); failedActive(millis()); setLed(LedState::Offline);
    }
}
#endif
