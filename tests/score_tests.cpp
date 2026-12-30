#include "TestSupport.h"
#include "core/events/EventBus.h"
#include "core/events/SpscQueue.h"
#include "third_party/doctest/doctest.h"
#include <thread>
using namespace va;

TEST_CASE("TempoMap: constant tempo") {
    const TempoMap m({{0, 120.0, false}});
    CHECK(m.secondsAt(1920) == doctest::Approx(1.0));
    CHECK(m.tickAt(2.5) == doctest::Approx(4800.0));
}
TEST_CASE("TempoMap: ramp matches numerical integration") {
    const TempoMap m({{0, 60.0, true}, {9600, 150.0, false}});
    double t = 0.0;
    constexpr int kSteps = 200000;
    for (int i = 0; i < kSteps; ++i) {
        const double x = (i + 0.5) / kSteps;
        t += 60.0 / (60.0 + 90.0 * x) * 10.0 / kSteps;
    }
    CHECK(m.secondsAt(9600) == doctest::Approx(t).epsilon(1e-9));
    CHECK(m.bpmAt(4800) == doctest::Approx(105.0));
}
TEST_CASE("TempoMap: both directions agree everywhere") {
    const TempoMap m({{0, 40.0, true}, {3000, 200.0, true}, {5000, 200.0, false}, {8000, 33.0, true}, {12000, 90.0, false}});
    for (int t = 0; t < 20000; t += 37) CHECK(m.tickAt(m.secondsAt(t)) == doctest::Approx(t).epsilon(1e-9));
    for (int t = 1; t < 20000; t += 37) CHECK(m.secondsAt(t) > m.secondsAt(t - 1));
}
TEST_CASE("TempoMap: unusable input is repaired") {
    const TempoMap m({{500, -3.0, false}, {500, 100.0, false}, {-20, 0.0, true}});
    CHECK(m.points().size() == 2);
    CHECK(m.bpmAt(600) == doctest::Approx(100.0));
}
TEST_CASE("MeterMap: bars and beats across changes") {
    const MeterMap m({{0, 3, 4}, {5760, 6, 8}});
    CHECK(m.positionAt(0).bar == 1);
    CHECK(m.positionAt(2880).bar == 2);
    CHECK(m.positionAt(5760).bar == 3);
    CHECK(m.positionAt(5760 + 480 * 7 + 5).bar == 4);
    CHECK(m.positionAt(5760 + 480 * 7 + 5).beat == 2);
    CHECK(m.positionAt(5760 + 480 * 7 + 5).tickInBeat == 5);
    for (int bar = 1; bar < 12; ++bar) CHECK(m.positionAt(m.tickOfBar(bar)).bar == bar);
}
TEST_CASE("EventBus: unsubscribing during delivery is safe") {
    EventBus bus;
    int first = 0, second = 0;
    EventBus::Subscription b;
    auto a = bus.subscribe<int>([&](const int& v) { first += v; b.reset(); });
    b = bus.subscribe<int>([&](const int& v) { second += v; });
    bus.publish(2);
    bus.publish(3);
    CHECK(first == 5);
    CHECK(second == 0);
}
TEST_CASE("SpscQueue: keeps order between two threads") {
    SpscQueue<int, 64> q;
    constexpr int kCount = 200000;
    std::thread producer([&] { for (int i = 0; i < kCount;) if (q.push(i)) ++i; else std::this_thread::yield(); });
    int expected = 0;
    bool ordered = true;
    while (expected < kCount) { int v = 0; if (q.pop(v)) ordered = ordered && v == expected++; else std::this_thread::yield(); }
    producer.join();
    CHECK(ordered);
}
