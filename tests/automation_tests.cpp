#include "TestSupport.h"
#include "core/automation/AutomationLane.h"
#include "core/performance/EffectiveTempo.h"
#include "third_party/doctest/doctest.h"
using namespace va;

TEST_CASE("Registry rejects duplicates and invalid ranges") {
    auto r = ParameterRegistry::createDefault();
    CHECK_FALSE(r.add({params::kTempoScale, "", "", "", 0, 1, 0}));
    CHECK_FALSE(r.add({"x", "", "", "", 1, 0, 0}));
    CHECK(r.add({"x", "", "", "", 0, 1, 0.5}));
    CHECK(r.find("x")->defaultValue == 0.5);
}
TEST_CASE("Lane shapes") {
    AutomationLane l{"p", true, {}};
    l.setPoint({1000, 2.0, CurveShape::Step});
    l.setPoint({0, 1.0, CurveShape::Linear});
    l.setPoint({2000, 0.0, CurveShape::Bezier, 0.42, 0.0, 0.58, 1.0});
    l.setPoint({3000, 1.0});
    CHECK(l.valueAt(-5) == 1.0);
    CHECK(l.valueAt(500) == doctest::Approx(1.5));
    CHECK(l.valueAt(1999) == 2.0);
    CHECK(l.valueAt(2500) == doctest::Approx(0.5));
    CHECK(l.valueAt(2100) < 0.1); // Ease-in starts slower than a straight line.
    CHECK(l.valueAt(9999) == 1.0);
    double previous = 0.0;
    for (int t = 2000; t <= 3000; t += 10) { const double v = l.valueAt(t); CHECK(v >= previous - 1e-9); previous = v; }
}
TEST_CASE("Lane overrides the static value only while enabled and non-empty") {
    AutomationState a;
    const ParameterDescriptor d{"p", "", "", "", 0.0, 1.0, 0.5};
    CHECK(a.effectiveValue(d, 0) == 0.5);
    a.values["p"] = 7.0;
    CHECK(a.effectiveValue(d, 0) == 1.0);
    a.getOrAddLane("p");
    CHECK(a.effectiveValue(d, 0) == 1.0);
    a.getOrAddLane("p").setPoint({0, 0.2});
    CHECK(a.effectiveValue(d, 0) == doctest::Approx(0.2));
    a.getOrAddLane("p").enabled = false;
    CHECK(a.effectiveValue(d, 0) == 1.0);
}
TEST_CASE("Effective tempo: steps, curves and jumps are integrated accurately") {
    const auto r = ParameterRegistry::createDefault();
    const auto& scale = *r.find(params::kTempoScale);
    const TempoMap written({{0, 60.0, true}, {4000, 120.0, false}, {6000, 80.0, false}});
    AutomationState a;
    auto& lane = a.getOrAddLane(params::kTempoScale);
    lane.setPoint({500, 1.0, CurveShape::Bezier, 0.3, 0.0, 0.7, 1.0});
    lane.setPoint({3000, 1.6, CurveShape::Linear});
    lane.setPoint({5000, 0.5, CurveShape::Step});
    lane.setPoint({7000, 1.5, CurveShape::Step});
    const auto effective = buildEffectiveTempo(written, a, scale);
    double t = 0.0;
    for (int i = 0; i < 90000; ++i) {
        const double tick = (i + 0.5) / 10.0;
        t += 60.0 / 960.0 / 10.0 / (written.bpmAt(tick) * a.effectiveValue(scale, tick));
        if ((i + 1) % 5000 == 0) CHECK(effective.secondsAt((i + 1) / 10.0) == doctest::Approx(t).epsilon(0.0005));
    }
}
