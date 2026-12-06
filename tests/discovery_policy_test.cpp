#include "../mqtt_discovery_policy.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <string>

int main() {
    mqtt::Candidates c;
    assert(c.next(0) == -1);
    c.update("partial", 0, 1883, 0);
    c.update("partial", 1, 0, 0);
    assert(c.next(0) == -1);
    char name[] = "first._mqtt._tcp.local";
    c.update(name, 1, 1884, 50);
    name[0] = 'X';
    int first = c.next(50);
    assert(first >= 0 && c.at(first).address == 1 && c.at(first).port == 1884);
    assert(std::strcmp(c.at(first).name, "first._mqtt._tcp.local") == 0);
    c.failed(first, 50, 0);
    c.update("first._mqtt._tcp.local", 1, 1884, 60); // refresh must not defeat retry
    assert(c.next(60) == -1);
    c.update("second._mqtt._tcp.local", 2, 1883, 70);
    assert(c.at(c.next(70)).address == 2);
    c.remove("second._mqtt._tcp.local");
    assert(c.next(1049) == -1 && c.next(1050) == first);
    c.update("older", 2, 1883, 80);
    c.remove("first._mqtt._tcp.local");
    c.update("newer", 4, 1883, 90); // fills the earlier free slot
    assert(std::strcmp(c.at(c.next(100)).name, "older") == 0);
    c.clear();
    c.update("first._mqtt._tcp.local", 3, 1885, 100);
    assert(c.next(100) == first && c.at(first).port == 1885);
    c.clear();
    assert(c.next(100) == -1);
    c.update(std::string(256, 'x').c_str(), 1, 1883, 100);
    assert(c.next(100) == -1); // never silently truncate a name
    for (unsigned i=0; i<4; ++i) c.update(std::to_string(i).c_str(), i+1, 1883, 100);
    c.update("overflow", 99, 1883, 100);
    for (unsigned i=0; i<4; ++i) assert(c.at(i).address == i+1);
    mqtt::Retry retry;
    assert(retry.ready(0xfffffff0));
    retry.fail(0xfffffff0, 0);
    assert(!retry.ready(983) && retry.ready(984)); // +1000 across wrap
    retry.fail(984, 0);
    assert(!retry.ready(2983) && retry.ready(2984));
    retry.reset();
    uint32_t now = 0;
    for (int i=0; i<8; ++i) { retry.fail(now, 0); now += 30000; }
    assert(!retry.ready(now-1) && retry.ready(now));
    retry.reset();
    retry.fail(500, 100);
    assert(!retry.ready(1599) && retry.ready(1600));
    std::cout << "policy: all behavior checks passed\n";
}
