#pragma once
/// \file Timeline.h  The horizontal scroll and zoom shared by all views over musical time.
#include "core/score/TempoMap.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace va::ui {

class Timeline final : public juce::ChangeBroadcaster {
public:
    static constexpr int kLeftMargin = 56; ///< Width of the keyboard and value scale.
    [[nodiscard]] float xOf(double tick) const { return static_cast<float>(kLeftMargin + (tick - scroll_) * pixelsPerTick_); }
    [[nodiscard]] double tickOf(float x) const { return scroll_ + (x - kLeftMargin) / pixelsPerTick_; }
    void setLength(double ticks) { length_ = ticks; }
    void scrollTo(double tick) { set(tick, pixelsPerTick_); }
    void scrollBy(double pixels) { set(scroll_ + pixels / pixelsPerTick_, pixelsPerTick_); }
    /// Zooms while keeping the tick under `x` in place.
    void zoom(double factor, float x) {
        const double anchor = tickOf(x), scale = juce::jlimit(0.002, 1.0, pixelsPerTick_ * factor);
        set(anchor - (x - kLeftMargin) / scale, scale);
    }
    /// Draws bar and beat lines, thinning them out as needed. With labels, writes bar numbers.
    void drawGrid(juce::Graphics& g, const MeterMap& meter, juce::Rectangle<int> area, bool labels) const;
private:
    void set(double scroll, double scale) {
        scroll = juce::jlimit(0.0, juce::jmax(0.0, length_), scroll);
        if (scroll == scroll_ && scale == pixelsPerTick_) return;
        scroll_ = scroll;
        pixelsPerTick_ = scale;
        sendChangeMessage();
    }
    double scroll_ = 0.0, pixelsPerTick_ = 0.06, length_ = 0.0;
};

} // namespace va::ui
