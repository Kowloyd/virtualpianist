#include "gui/shared/Timeline.h"
#include "gui/shared/Theme.h"

namespace va::ui {

void Timeline::drawGrid(juce::Graphics& g, const MeterMap& meter, juce::Rectangle<int> area, bool labels) const {
    const int firstBar = meter.positionAt(static_cast<Tick>(juce::jmax(0.0, tickOf(static_cast<float>(kLeftMargin))))).bar;
    const float right = static_cast<float>(area.getRight()), top = static_cast<float>(area.getY()), bottom = static_cast<float>(area.getBottom());
    int step = 1;
    const float barWidth = static_cast<float>(static_cast<double>(MeterMap::ticksPerBar(meter.meterAt(meter.tickOfBar(firstBar)))) * pixelsPerTick_);
    while (barWidth * static_cast<float>(step) < 34.0f) step *= 2;
    g.setFont(font(12.5f));
    for (int bar = firstBar;; ++bar) {
        const Tick start = meter.tickOfBar(bar);
        const float x = xOf(static_cast<double>(start));
        if (x > right) break;
        if ((bar - 1) % step != 0) continue;
        if (x >= static_cast<float>(kLeftMargin)) {
            g.setColour(colour::line);
            g.drawVerticalLine(juce::roundToInt(x), top, bottom);
            if (labels) {
                g.setColour(colour::inkSoft);
                g.drawText(juce::String(bar), juce::roundToInt(x) + 4, area.getY(), 40, area.getHeight(), juce::Justification::centredLeft);
            }
        }
        const auto& m = meter.meterAt(start);
        const Tick beat = MeterMap::ticksPerBeat(m);
        if (labels || static_cast<double>(beat) * pixelsPerTick_ < 14.0) continue;
        g.setColour(colour::lineSoft.darker(0.03f));
        for (int b = 1; b < m.numerator; ++b) {
            const float bx = xOf(static_cast<double>(start + b * beat));
            if (bx >= static_cast<float>(kLeftMargin) && bx <= right) g.drawVerticalLine(juce::roundToInt(bx), top, bottom);
        }
    }
}

} // namespace va::ui
