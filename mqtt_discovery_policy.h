#ifndef MQTT_DISCOVERY_POLICY_H
#define MQTT_DISCOVERY_POLICY_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace mqtt {
// Relative elapsed times remain correct when millis() wraps.
class Retry {
public:
    bool ready(uint32_t now) const { return uint32_t(now - since_) >= wait_; }
    void fail(uint32_t now, uint16_t jitter) {
        since_ = now;
        wait_ = step_ + (jitter % 201);
        if (wait_ > 30000) wait_ = 30000;
        step_ = step_ < 15000 ? step_ * 2 : 30000;
    }
    void reset() { since_ = 0; wait_ = 0; step_ = 1000; }
private:
    uint32_t since_ = 0, wait_ = 0, step_ = 1000;
};

struct Candidate {
    char name[256] = {};
    uint32_t address = 0;
    uint16_t port = 0;
    uint32_t revision = 0;
    uint32_t readyAt = 0;
    Retry retry;
};

class Candidates {
public:
    static constexpr size_t capacity = 4;
    void update(const char* name, uint32_t address, uint16_t port, uint32_t now) {
        if (!name || !*name || strlen(name) >= sizeof(entries_[0].name) || !address || !port) return;
        int slot = -1;
        for (size_t i = 0; i < capacity; ++i) {
            if (!strcmp(entries_[i].name, name)) { slot = i; break; }
            if (!entries_[i].address && slot < 0) slot = i;
        }
        if (slot < 0) return;
        Candidate& entry = entries_[slot];
        if (entry.address == address && entry.port == port && !strcmp(entry.name, name)) return;
        strcpy(entry.name, name);
        entry.address = address;
        entry.port = port;
        entry.revision = ++revision_;
        entry.readyAt = now;
        entry.retry.reset();
    }
    void remove(const char* name) {
        if (!name) return;
        for (auto& entry : entries_) if (!strcmp(entry.name, name)) entry = Candidate();
    }
    void clear() { for (auto& entry : entries_) entry = Candidate(); }
    int next(uint32_t now) const {
        int selected = -1;
        for (size_t i = 0; i < capacity; ++i) {
            if (!entries_[i].address || !entries_[i].retry.ready(now)) continue;
            if (selected < 0 || int32_t(entries_[i].revision - entries_[selected].revision) < 0)
                selected = i;
        }
        return selected;
    }
    const Candidate& at(size_t i) const { return entries_[i]; }
    void succeeded(size_t i) { entries_[i].retry.reset(); }
    void failed(size_t i, uint32_t now, uint16_t jitter) { entries_[i].retry.fail(now, jitter); }
private:
    Candidate entries_[capacity];
    uint32_t revision_ = 0;
};
} // namespace mqtt
#endif
