#include "core/notation/Engraver.h"
#include "core/score/Hands.h"
#include "core/score/Markings.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>

namespace va::notation {
namespace {

constexpr Tick kGrid = kPpq / 8; // Thirty-second note, the shortest value shown.
constexpr float kHead = 1.18f, kStemLength = 3.5f;

namespace glyph {
constexpr char32_t gClef = 0xE050, fClef = 0xE062, brace = 0xE000, digit0 = 0xE080, whole = 0xE0A2, half = 0xE0A3, black = 0xE0A4, dot = 0xE1E7;
constexpr char32_t flagUp8 = 0xE240 /* down: the next one */, flat = 0xE260, natural = 0xE261, sharp = 0xE262, restWhole = 0xE4E3, tuplet3 = 0xE883;
constexpr char32_t accentAbove = 0xE4A0, staccatoAbove = 0xE4A2, tenutoAbove = 0xE4A4, staccatissimoAbove = 0xE4A6, marcatoAbove = 0xE4AC, fermataAbove = 0xE4C0, metronomeQuarter = 0xECA5;
}

Tick beatOf(const MeterPoint& m) { // Compound meters are felt in dotted beats.
    const Tick unit = MeterMap::ticksPerBeat(m);
    return m.denominator >= 8 && m.numerator % 3 == 0 && m.numerator > 3 ? 3 * unit : std::max<Tick>(unit, m.denominator > 4 ? kPpq / 2 * (m.numerator % 2 == 0 ? 2 : 1) : unit);
}
bool isTriplet(Tick v) { return v % 120 != 0; }
/// Number of flags or beams.
int flagsOf(Tick v) { if (isTriplet(v)) return v >= 640 ? 0 : v >= 320 ? 1 : 2; return v >= 960 ? 0 : v >= 480 ? 1 : v >= 240 ? 2 : 3; }
bool isDotted(Tick v) { return v == 5760 || v == 2880 || v == 1440 || v == 720 || v == 360; }

struct Piece { Tick start = 0, length = 0; bool rest = false, tiedToNext = false, wholeBar = false; std::vector<const Shown*> notes; int voice = 0; float x = 0; bool up = true; float headTop = 0, headBottom = 0, stemEnd = 0; std::size_t beam = 0; };

struct StaffPlan { TrackId track = 0; bool bass = false; std::vector<Shown> notes; std::set<NoteId> ids; bool joinedToNext = false; };

struct Bar { int number = 1; Tick start = 0, end = 0; std::vector<std::vector<Piece>> staves; std::map<Tick, float> columns; float natural = 0, lead = 0; };

} // namespace

std::vector<Tick> splitDuration(Tick offset, Tick length, Tick beat) {
    static constexpr Tick plain[] = {3840, 2880, 1920, 1440, 960, 720, 480, 360, 240, 120};
    std::vector<Tick> out;
    while (length > 0) {
        const Tick inBeat = offset % beat;
        const Tick limit = inBeat == 0 ? length : std::min(length, beat - inBeat);
        Tick value = 0;
        // Triplets live inside one quarter note.
        const Tick inQuarter = offset % kPpq, quarterLeft = kPpq - inQuarter;
        const bool triplet = inQuarter % 120 != 0 || (std::min(limit, quarterLeft) == limit && limit % 120 != 0);
        if (triplet) { for (const Tick v : {Tick{640}, Tick{320}, Tick{160}}) if (v <= std::min(limit, quarterLeft)) { value = v; break; } }
        else for (const Tick v : plain) if (v <= limit && (inBeat == 0 || inBeat % (isDotted(v) ? v / 3 * 2 : v) == 0)) { value = v; break; }
        if (value == 0) value = std::min({limit, quarterLeft, Tick{120}});
        out.push_back(value);
        offset += value;
        length -= value;
    }
    return out;
}

Spelling spell(int pitch, int fifths, bool minor) {
    // Position of each pitch class on the line of fifths, choosing the seven notes of the key and the usual
    // chromatic neighbours. Minor keys lean to the sharp side, because of their raised sixth and seventh.
    static constexpr int letterOnFifths[] = {3, 0, 4, 1, 5, 2, 6}; // F C G D A E B as steps from C.
    int position = (pitch % 12) * 7 % 12;                          // C is 0, G is 1 and so on.
    const int low = fifths - (minor ? 2 : 3);                      // The key's own notes are fifths-1 to fifths+5.
    while (position < low) position += 12;
    while (position >= low + 12) position -= 12;
    const int shifted = position + 1 + 70;                         // F is 0, kept positive.
    const int letter = letterOnFifths[shifted % 7], alter = shifted / 7 - 10;
    static constexpr int semitone[] = {0, 2, 4, 5, 7, 9, 11};
    const int octave = static_cast<int>(std::floor((pitch - alter - semitone[letter]) / 12.0 + 0.5));
    return {octave * 7 + letter, alter};
}

std::vector<Shown> prepareStaff(const Score& score, const std::vector<const Note*>& notes) {
    std::vector<Shown> out;
    if (notes.empty()) return out;
    // Choose straight or triplet division for every quarter note.
    std::map<Tick, std::pair<double, double>> errors; // Straight, triplet.
    const auto distance = [](Tick t, Tick grid) { const Tick r = t % grid; return static_cast<double>(std::min(r, grid - r)); };
    std::map<Tick, int> attacks;
    for (const auto* n : notes) {
        const Tick q = n->start / kPpq, in = n->start % kPpq;
        errors[q].first += distance(in, kPpq / 4);
        errors[q].second += distance(in, kPpq / 3);
        ++attacks[q];
    }
    const auto gridAt = [&](Tick t) -> Tick {
        const auto e = errors.find(t / kPpq);
        if (e == errors.end()) return kPpq / 4;
        const double count = attacks[t / kPpq];
        if (e->second.second < 0.5 * e->second.first && e->second.first / count > 20.0) return kPpq / 3;
        return e->second.first / count > 45.0 ? kGrid : kPpq / 4;
    };
    const auto round = [&](Tick t) {
        const Tick quarter = t / kPpq * kPpq, grid = gridAt(t);
        return quarter + (t - quarter + grid / 2) / grid * grid;
    };
    for (const auto* n : notes) {
        Shown s{n->id, round(n->start), 0, 0, n->pitch, n->articulations};
        // The written length, before looking at what follows.
        s.end = std::max(round(n->end()), s.start + gridAt(s.start));
        out.push_back(s);
    }
    std::stable_sort(out.begin(), out.end(), [](const Shown& a, const Shown& b) { return a.start != b.start ? a.start < b.start : a.pitch > b.pitch; });
    // Attacks that follow: used to close the small gaps that come from normal, slightly detached playing.
    std::map<NoteId, Tick> played;
    for (const auto* n : notes) played[n->id] = n->duration;
    std::vector<Tick> starts;
    for (const auto& s : out) if (starts.empty() || starts.back() != s.start) starts.push_back(s.start);
    for (auto& s : out) {
        const auto next = std::upper_bound(starts.begin(), starts.end(), s.start);
        if (next == starts.end()) { // The last note: end on the bar line when it is near.
            const Tick bar = score.meter.tickOfBar(score.meter.positionAt(s.end).bar + 1);
            if (bar - s.end <= kPpq / 4 || (played[s.id] * 2 > bar - s.start + kPpq / 24 && bar - s.start <= 2 * kPpq)) s.end = bar;
            continue;
        }
        if (s.end < *next && (*next - s.end <= kPpq / 4 || (played[s.id] * 2 > *next - s.start + kPpq / 24 && *next - s.start <= 2 * kPpq))) s.end = *next; // Held for more than half: written in full.
        else if (s.end > *next && s.end - *next <= kPpq / 6) s.end = *next; // Legato overlap.
    }
    // Voices, bar by bar in time order. A chord whose notes end together is one unit.
    Tick busy[2] = {0, 0};
    std::vector<std::size_t> last[2];
    for (std::size_t i = 0; i < out.size();) {
        std::size_t end = i;
        while (end < out.size() && out[end].start == out[i].start) ++end;
        // Split the attack at its most different length, if the parts differ clearly.
        std::vector<std::size_t> upper, lower;
        Tick shortest = out[i].end, longest = out[i].end;
        for (std::size_t k = i; k < end; ++k) { shortest = std::min(shortest, out[k].end); longest = std::max(longest, out[k].end); }
        const bool split = longest - out[i].start >= 2 * (shortest - out[i].start) && end - i > 1;
        const Tick topEnd = out[i].end;
        for (std::size_t k = i; k < end; ++k) (split && std::abs(static_cast<double>(out[k].end - topEnd)) > static_cast<double>(longest - shortest) * 0.5 ? lower : upper).push_back(k);
        const auto place = [&](int voice, std::vector<std::size_t>& group) {
            if (group.empty()) return;
            const Tick start = out[group[0]].start;
            if (busy[voice] > start) for (const auto k : last[voice]) out[k].end = std::min(out[k].end, start);
            Tick stop = start;
            for (const auto k : group) stop = std::max(stop, out[k].end);
            for (const auto k : group) { out[k].voice = voice; out[k].end = stop; }
            busy[voice] = stop;
            last[voice] = group;
        };
        const Tick start = out[i].start;
        if (!lower.empty()) { place(0, upper); place(1, lower); }
        else if (busy[0] <= start) place(0, upper);
        else if (busy[1] <= start) {
            // Something is still held. If it lies below, it belongs to the lower voice.
            const bool heldBelow = !last[0].empty() && out[last[0][0]].pitch < out[upper.back()].pitch;
            if (heldBelow && busy[1] <= out[last[0][0]].start) {
                for (const auto k : last[0]) out[k].voice = 1;
                std::swap(busy[0], busy[1]);
                std::swap(last[0], last[1]);
                place(0, upper);
            } else place(1, upper);
        } else place(busy[0] <= busy[1] ? 0 : 1, upper);
        i = end;
    }
    std::erase_if(out, [](const Shown& s) { return s.end <= s.start; });
    return out;
}

int Page::systemAt(Tick tick) const {
    int found = 0;
    for (std::size_t i = 0; i < systems.size(); ++i) if (!systems[i].stops.empty() && systems[i].stops.front().tick <= tick) found = static_cast<int>(i);
    return found;
}
float Page::xOf(int index, double tick) const {
    if (index < 0 || index >= static_cast<int>(systems.size())) return 0;
    const auto& s = systems[static_cast<std::size_t>(index)].stops;
    if (s.empty()) return 0;
    if (tick <= static_cast<double>(s.front().tick)) return s.front().x;
    for (std::size_t i = 0; i + 1 < s.size(); ++i)
        if (tick < static_cast<double>(s[i + 1].tick)) return s[i].x + (s[i + 1].x - s[i].x) * static_cast<float>((tick - static_cast<double>(s[i].tick)) / static_cast<double>(s[i + 1].tick - s[i].tick));
    return s.back().x;
}
Tick Page::tickAt(int index, float x) const {
    if (index < 0 || index >= static_cast<int>(systems.size())) return 0;
    const auto& s = systems[static_cast<std::size_t>(index)].stops;
    if (s.empty()) return 0;
    Tick best = s.front().tick;
    for (const auto& stop : s) if (stop.x <= x + 0.6f && &stop != &s.back()) best = stop.tick;
    return best;
}
Ref Page::hit(float x, float y) const {
    for (auto it = boxes.rbegin(); it != boxes.rend(); ++it) if (it->contains(x, y)) return it->ref;
    return {};
}

namespace {

class Builder {
public:
    Builder(const Score& s, const Options& o) : score_(s), options_(o) {}
    Page build() {
        page_.width = options_.width;
        planStaves();
        if (staves_.empty()) { page_.height = 10; return std::move(page_); }
        planBars();
        float y = 7.0f;
        for (std::size_t i = 0; i < bars_.size();) i = placeSystem(i, y);
        page_.height = y + 2.0f;
        return std::move(page_);
    }
private:
    void planStaves() {
        const auto hands = findHands(score_);
        const auto add = [&](TrackId track, bool bass, std::vector<const Note*> notes, bool joined) {
            StaffPlan p;
            p.track = track;
            p.bass = bass;
            p.joinedToNext = joined;
            p.notes = prepareStaff(score_, notes);
            for (const auto* n : notes) p.ids.insert(n->id);
            staves_.push_back(std::move(p));
        };
        const auto notesOf = [&](const Track& t, Hand hand) {
            std::vector<const Note*> v;
            for (const auto& n : t.notes) if (hand == Hand::None || hands.of(n.id) == hand) v.push_back(&n);
            return v;
        };
        const auto mostlyLow = [](const std::vector<const Note*>& v) { double s = 0; for (const auto* n : v) s += n->pitch; return !v.empty() && s / static_cast<double>(v.size()) < 57.0; };
        for (const auto& t : score_.tracks) {
            if (t.notes.empty() || t.notes.front().channel == 9 || options_.hidden.contains(t.id)) continue;
            if (hands.found() && t.id == hands.leftTrack && hands.leftTrack != hands.rightTrack && !options_.hidden.contains(hands.rightTrack)) continue; // Drawn with the right hand.
            if (hands.found() && t.id == hands.rightTrack) {
                const Track* left = nullptr;
                for (const auto& x : score_.tracks) if (x.id == hands.leftTrack) left = &x;
                const bool both = left != nullptr && !options_.hidden.contains(left->id);
                add(t.id, false, notesOf(t, hands.leftTrack == hands.rightTrack ? Hand::Right : Hand::None), both);
                if (both) add(left->id, true, notesOf(*left, hands.leftTrack == hands.rightTrack ? Hand::Left : Hand::None), false);
                continue;
            }
            const auto all = notesOf(t, Hand::None);
            add(t.id, mostlyLow(all), all, false);
        }
    }

    static float slot(Tick length) { // Longer notes get more room, but not in proportion.
        return 1.9f + 1.25f * std::log2(static_cast<float>(std::max<Tick>(length, 120)) / 120.0f);
    }

    void planBars() {
        Tick end = kPpq;
        for (const auto& s : staves_) for (const auto& n : s.notes) end = std::max(end, n.end);
        for (int number = 1; score_.meter.tickOfBar(number) < end; ++number) {
            Bar bar;
            bar.number = number;
            bar.start = score_.meter.tickOfBar(number);
            bar.end = score_.meter.tickOfBar(number + 1);
            bars_.push_back(std::move(bar));
        }
        for (auto& bar : bars_) {
            const Tick beat = beatOf(score_.meter.meterAt(bar.start));
            for (const auto& staff : staves_) bar.staves.push_back(piecesOf(staff, bar, beat));
            bar.columns[bar.start] = 0;
            for (const auto& pieces : bar.staves) for (const auto& p : pieces) if (!p.wholeBar) bar.columns[p.start] = 0;
            float x = 0;
            for (auto it = bar.columns.begin(); it != bar.columns.end(); ++it) {
                x += accidentalRoom(bar, it->first);
                it->second = x;
                const auto next = std::next(it);
                x += slot((next == bar.columns.end() ? bar.end : next->first) - it->first);
            }
            bar.natural = x + 0.6f;
        }
    }

    /// Notes and rests of one staff in one bar.
    std::vector<Piece> piecesOf(const StaffPlan& staff, const Bar& bar, Tick beat) const {
        std::vector<Piece> out;
        for (int voice = 0; voice < 2; ++voice) {
            std::vector<std::pair<std::pair<Tick, Tick>, std::vector<const Shown*>>> groups;
            for (const auto& n : staff.notes) {
                if (n.voice != voice || n.end <= bar.start || n.start >= bar.end) continue;
                if (!groups.empty() && groups.back().first.first == n.start) groups.back().second.push_back(&n);
                else groups.push_back({{n.start, n.end}, {&n}});
            }
            Tick at = bar.start;
            const auto rests = [&](Tick to) {
                if (voice == 1 || to <= at) { at = std::max(at, to); return; } // The second voice shows no rests.
                for (const Tick v : splitDuration(at - bar.start, to - at, beat)) { Piece p; p.start = at; p.length = v; p.rest = true; out.push_back(p); at += v; }
            };
            if (groups.empty()) {
                if (voice == 0) { Piece p; p.start = bar.start; p.length = bar.end - bar.start; p.rest = p.wholeBar = true; out.push_back(p); }
                continue;
            }
            for (const auto& [range, notes] : groups) {
                const Tick from = std::max(range.first, bar.start), to = std::min(range.second, bar.end);
                rests(from);
                at = from;
                for (const Tick v : splitDuration(from - bar.start, to - from, beat)) {
                    Piece p;
                    p.start = at; p.length = v; p.notes = notes; p.voice = voice;
                    at += v;
                    p.tiedToNext = at < range.second;
                    out.push_back(std::move(p));
                }
            }
            rests(bar.end);
        }
        return out;
    }

    bool minorAt(Tick t) const { bool m = false; for (const auto& k : score_.keys) if (k.tick <= t) m = k.minor; return m; }
    int fifthsAt(Tick t) const { int f = 0; for (const auto& k : score_.keys) if (k.tick <= t) f = k.fifths; return f; }
    static int keyAlter(int letter, int fifths) {
        static constexpr int sharps[] = {3, 0, 4, 1, 5, 2, 6};
        for (int i = 0; i < std::abs(fifths); ++i) if (letter == (fifths > 0 ? sharps[i] : sharps[6 - i])) return fifths > 0 ? 1 : -1;
        return 0;
    }
    float accidentalRoom(const Bar& bar, Tick tick) const {
        const int fifths = fifthsAt(bar.start);
        const bool minor = minorAt(bar.start);
        for (const auto& pieces : bar.staves) for (const auto& p : pieces) if (p.start == tick)
            for (const auto* n : p.notes) { const auto s = spell(n->pitch, fifths, minor); if (n->start == p.start && s.alter != keyAlter(s.step % 7, fifths)) return 1.3f; }
        return tick == bar.start ? 0.3f : 0.0f;
    }

    // --- Drawing -------------------------------------------------------------------------------------------
    void symbol(char32_t code, float x, float y, Ref ref = {}, float size = 1) { page_.symbols.push_back({code, x, y, size, ref}); }
    void line(float x1, float y1, float x2, float y2, float width, Ref ref = {}) { page_.lines.push_back({x1, y1, x2, y2, width, ref}); }

    /// Vertical position on a staff whose top line is 0.
    static float place(int step, bool bass) { return static_cast<float>((bass ? 33 : 45) - step) * 0.5f; } // A3 and F5.

    float drawKey(float x, float y, bool bass, int fifths) {
        static constexpr int sharpSteps[] = {45, 42, 46, 43, 40, 44, 41}, flatSteps[] = {41, 44, 40, 43, 39, 42, 38};
        for (int i = 0; i < std::abs(fifths); ++i) {
            const int step = (fifths > 0 ? sharpSteps[i] : flatSteps[i]) - (bass ? 14 : 0);
            symbol(fifths > 0 ? glyph::sharp : glyph::flat, x, y + place(step, bass));
            x += fifths > 0 ? 1.0f : 0.95f;
        }
        return x;
    }
    float drawMeter(float x, float y, const MeterPoint& m) {
        const auto digits = [&](int value, float at, float centre) {
            const auto text = std::to_string(value);
            float dx = centre - 0.9f * static_cast<float>(text.size());
            for (const char c : text) { symbol(glyph::digit0 + static_cast<char32_t>(c - '0'), dx, at); dx += 1.8f; }
        };
        const float centre = x + (m.numerator > 9 ? 1.8f : 0.9f);
        digits(m.numerator, y + 1, centre);
        digits(m.denominator, y + 3, centre);
        return x + (m.numerator > 9 ? 4.2f : 2.4f);
    }

    std::size_t placeSystem(std::size_t first, float& y) {
        const auto& start = bars_[first];
        const float left = 3.0f, right = options_.width - 1.5f;
        const int fifths = fifthsAt(start.start);
        const bool showMeter = first == 0 || changesMeter(first);
        float head = 3.6f + static_cast<float>(std::abs(fifths)) + (showMeter ? 3.0f : 0.6f);
        // Fill the line with whole bars.
        float used = 0;
        std::size_t last = first;
        while (last < bars_.size()) {
            auto& b = bars_[last];
            b.lead = last == first ? 0.0f : leadOf(last);
            if (last > first && used + b.natural + b.lead > right - left - head) break;
            used += b.natural + b.lead;
            ++last;
        }
        const float room = right - left - head;
        float stretch = room / used;
        const bool final = last == bars_.size();
        if (final) stretch = std::min(stretch, 1.25f);

        // Heights: high and low notes push the staves apart.
        std::vector<float> above(staves_.size(), 1.5f), below(staves_.size(), 1.5f);
        for (std::size_t b = first; b < last; ++b) for (std::size_t s = 0; s < staves_.size(); ++s)
            for (const auto& p : bars_[b].staves[s]) for (const auto* n : p.notes) {
                const float at = place(spell(n->pitch, fifthsAt(bars_[b].start), minorAt(bars_[b].start)).step, staves_[s].bass);
                above[s] = std::max(above[s], -at + 4.0f);
                below[s] = std::max(below[s], at - 4.0f + 4.0f);
            }
        System sys;
        sys.left = left; sys.right = left + head + used * stretch;
        sys.firstBar = start.number; sys.lastBar = bars_[last - 1].number;
        std::vector<float> ys(staves_.size());
        float at = y + above[0];
        for (std::size_t s = 0; s < staves_.size(); ++s) {
            ys[s] = at;
            sys.staves.push_back({staves_[s].track, at});
            if (s + 1 < staves_.size()) at += 4.0f + std::max(staves_[s].joinedToNext ? 6.0f : 7.0f, std::min(below[s], 7.5f) + std::min(above[s + 1], 7.5f) - 1.0f + (hasDynamics() ? 1.5f : 0.0f));
        }
        sys.top = ys.front();
        sys.bottom = ys.back() + 4.0f;

        for (std::size_t s = 0; s < staves_.size(); ++s) {
            for (int l = 0; l < 5; ++l) line(left, ys[s] + static_cast<float>(l), sys.right, ys[s] + static_cast<float>(l), 0.11f);
            const bool bass = staves_[s].bass;
            symbol(bass ? glyph::fClef : glyph::gClef, left + 0.5f, ys[s] + (bass ? 1.0f : 3.0f));
            float x = drawKey(left + 3.4f, ys[s], bass, fifths);
            if (showMeter) drawMeter(x + 0.4f, ys[s], score_.meter.meterAt(start.start));
            if (staves_[s].joinedToNext) { // The brace glyph is one em high; stretch it over both staves.
                const float height = ys[s + 1] + 4.0f - ys[s];
                symbol(glyph::brace, left - 1.5f * height / 14.0f - 0.3f, ys[s + 1] + 4.0f, {}, height / 4.0f);
            }
        }
        if (staves_.size() > 1) line(left, sys.top, left, sys.bottom, 0.16f);
        page_.texts.push_back({left, sys.top - 1.2f, 1.5f, std::to_string(start.number), false, false, {}});

        float x = left + head;
        for (std::size_t b = first; b < last; ++b) {
            auto& bar = bars_[b];
            float lead = 0;
            if (b > first && bar.lead > 0) { // New key or time signature inside the line.
                for (std::size_t s = 0; s < staves_.size(); ++s) {
                    float kx = x + 0.6f;
                    if (changesKey(b)) kx = drawKey(kx, ys[s], staves_[s].bass, fifthsAt(bar.start)) + 0.4f;
                    if (changesMeter(b)) drawMeter(kx, ys[s], score_.meter.meterAt(bar.start));
                }
                lead = bar.lead * stretch;
            }
            const float origin = x + lead + 0.9f;
            for (auto& [tick, cx] : bar.columns) { cx = origin + cx * stretch; sys.stops.push_back({tick, cx}); }
            const float barRight = x + (bar.natural + bar.lead) * stretch;
            for (std::size_t s = 0; s < staves_.size(); ++s) drawBar(bar, s, ys[s], origin, barRight);
            x = barRight;
            const bool end = b + 1 == bars_.size();
            for (std::size_t s = 0; s < staves_.size(); ++s) {
                const float bottom = staves_[s].joinedToNext ? ys[s + 1] : ys[s] + 4.0f;
                if (end) { line(x - 0.9f, ys[s], x - 0.9f, bottom, 0.16f); line(x - 0.25f, ys[s], x - 0.25f, bottom, 0.5f); }
                else line(x, ys[s], x, bottom, 0.16f);
            }
        }
        sys.stops.push_back({bars_[last - 1].end, x});
        page_.systems.push_back(sys);
        drawTies(static_cast<int>(page_.systems.size()) - 1);
        drawMarks(static_cast<int>(page_.systems.size()) - 1, ys, below, above[0]);
        y = sys.bottom + std::max(below.back(), 3.0f) + (hasDynamics() ? 2.0f : 0.0f) + 3.0f;
        return last;
    }

    bool changesMeter(std::size_t b) const { return b > 0 && !(score_.meter.meterAt(bars_[b].start).numerator == score_.meter.meterAt(bars_[b - 1].start).numerator && score_.meter.meterAt(bars_[b].start).denominator == score_.meter.meterAt(bars_[b - 1].start).denominator); }
    bool changesKey(std::size_t b) const { return b > 0 && fifthsAt(bars_[b].start) != fifthsAt(bars_[b - 1].start); }
    float leadOf(std::size_t b) const { return (changesKey(b) ? 1.0f + static_cast<float>(std::abs(fifthsAt(bars_[b].start))) : 0.0f) + (changesMeter(b) ? 3.4f : 0.0f); }
    bool hasDynamics() const { return !score_.dynamics.empty() || !score_.hairpins.empty(); }

    void drawRest(const Piece& p, float x, float y, float barLeft, float barRight, bool twoVoices) {
        if (p.wholeBar) { symbol(glyph::restWhole, 0.5f * (barLeft + barRight) - 1.0f, y + 1.0f); return; }
        const float shift = twoVoices ? -1.0f : 0.0f;
        const int index = p.length >= 3840 ? 0 : p.length >= 1920 ? 1 : 2 + flagsOf(p.length);
        symbol(glyph::restWhole + static_cast<char32_t>(index), x, y + (index == 0 ? 1.0f : 2.0f) + shift);
        if (isDotted(p.length)) symbol(glyph::dot, x + 1.5f, y + 1.5f + shift);
    }

    void drawBar(Bar& bar, std::size_t s, float y, float barLeft, float barRight) {
        auto& pieces = bar.staves[s];
        const bool bass = staves_[s].bass;
        const int fifths = fifthsAt(bar.start);
        const bool minor = minorAt(bar.start);
        const bool twoVoices = std::any_of(pieces.begin(), pieces.end(), [](const Piece& p) { return p.voice == 1; });
        for (auto& p : pieces) {
            p.x = bar.columns.contains(p.start) ? bar.columns[p.start] : barLeft;
            if (p.rest) { drawRest(p, p.x, y, barLeft - 0.9f, barRight, twoVoices); continue; }
            float top = 1e9f, bottom = -1e9f;
            for (const auto* n : p.notes) { const float at = place(spell(n->pitch, fifths, minor).step, bass); top = std::min(top, at); bottom = std::max(bottom, at); }
            p.headTop = top; p.headBottom = bottom;
            p.up = twoVoices ? p.voice == 0 : 0.5f * (top + bottom) > 2.0f;
        }
        const auto beams = groupBeams(bar, pieces, twoVoices);
        std::map<int, int> altered; // Step to the alteration now in force in this bar.
        std::vector<Piece*> order;
        for (auto& p : pieces) if (!p.rest) order.push_back(&p);
        std::stable_sort(order.begin(), order.end(), [](const Piece* a, const Piece* b) { return a->start < b->start; });
        for (auto* p : order) drawChord(*p, y, bass, fifths, minor, altered);
        for (const auto& g : beams) drawBeam(pieces, g, y);
        for (auto* p : order) if (p->beam == 0) drawStem(*p, y);
        drawTriplets(pieces, y);
        for (auto* p : order) drawArticulations(*p, y, twoVoices);
    }

    std::vector<std::vector<std::size_t>> groupBeams(const Bar& bar, std::vector<Piece>& pieces, bool twoVoices) {
        const Tick beat = beatOf(score_.meter.meterAt(bar.start));
        std::vector<std::vector<std::size_t>> groups;
        for (int voice = 0; voice < 2; ++voice) {
            std::vector<std::size_t> run;
            const auto close = [&] {
                if (run.size() > 1) {
                    groups.push_back(run);
                    float sum = 0;
                    for (const auto i : run) { pieces[i].beam = groups.size(); sum += pieces[i].headTop + pieces[i].headBottom - 4.0f; }
                    if (!twoVoices) for (const auto i : run) pieces[i].up = sum > 0;
                }
                run.clear();
            };
            for (std::size_t i = 0; i < pieces.size(); ++i) {
                const auto& p = pieces[i];
                if (p.rest ? voice != 0 : p.voice != voice) continue;
                if (p.rest || flagsOf(p.length) == 0) { close(); continue; }
                if (!run.empty() && (p.start - bar.start) / beat != (pieces[run.back()].start - bar.start) / beat) close();
                run.push_back(i);
            }
            close();
        }
        return groups;
    }

    void drawChord(Piece& p, float y, bool bass, int fifths, bool minor, std::map<int, int>& altered) {
        auto notes = p.notes;
        std::sort(notes.begin(), notes.end(), [](const Shown* a, const Shown* b) { return a->pitch < b->pitch; });
        if (!p.up) std::reverse(notes.begin(), notes.end()); // Heads are stacked from the stem's far end.
        const char32_t code = p.length >= 3840 ? glyph::whole : p.length >= 1920 ? glyph::half : glyph::black;
        const float headWidth = p.length >= 3840 ? 1.7f : kHead;
        int previous = -1000;
        bool displaced = false;
        std::vector<float> accidentalAt;
        for (const auto* n : notes) {
            const auto s = spell(n->pitch, fifths, minor);
            const Ref ref{Ref::Kind::Note, n->id, 0};
            displaced = std::abs(s.step - previous) <= 1 && !displaced;
            previous = s.step;
            const float x = p.x + (displaced ? (p.up ? headWidth : -headWidth) : 0.0f), at = y + place(s.step, bass);
            symbol(code, x, at, ref);
            page_.boxes.push_back({x - 0.25f, at - 0.6f, headWidth + 0.5f, 1.2f, ref});
            for (float ledger = -1.0f; ledger >= place(s.step, bass) - 0.01f; ledger -= 1.0f) line(x - 0.4f, y + ledger, x + headWidth + 0.4f, y + ledger, 0.16f);
            for (float ledger = 5.0f; ledger <= place(s.step, bass) + 0.01f; ledger += 1.0f) line(x - 0.4f, y + ledger, x + headWidth + 0.4f, y + ledger, 0.16f);
            if (isDotted(p.length)) symbol(glyph::dot, p.x + headWidth + 0.45f + (displaced && p.up ? headWidth : 0.0f), at - (std::abs(std::fmod(place(s.step, bass), 1.0f)) < 0.01f ? 0.5f : 0.0f), ref);
            // An accidental is needed when the note differs from what is in force. A tied note repeats none.
            const int inForce = altered.contains(s.step) ? altered[s.step] : keyAlter(s.step % 7, fifths);
            if (n->start == p.start && s.alter != inForce) {
                float column = 0;
                for (const float other : accidentalAt) if (std::abs(other - at) < 2.6f) column += 1.0f;
                symbol(s.alter > 0 ? glyph::sharp : s.alter < 0 ? glyph::flat : glyph::natural, p.x - 1.25f - 1.05f * column - (displaced && !p.up ? headWidth : 0.0f), at, ref);
                accidentalAt.push_back(at);
                altered[s.step] = s.alter;
            }
            heads_[n->id].push_back({p.x, at, headWidth, p.up, static_cast<int>(page_.systems.size()), p.start, p.tiedToNext});
        }
    }

    float stemX(const Piece& p) const { return p.up ? p.x + kHead - 0.07f : p.x + 0.07f; }
    void drawStem(Piece& p, float y) {
        if (p.length >= 3840) { p.stemEnd = p.up ? p.headTop : p.headBottom; return; }
        // Stems reach at least the middle line.
        p.stemEnd = p.up ? std::min(p.headTop - kStemLength, 2.0f) : std::max(p.headBottom + kStemLength, 2.0f);
        const float x = stemX(p);
        line(x, y + (p.up ? p.headBottom - 0.15f : p.headTop + 0.15f), x, y + p.stemEnd, 0.13f);
        if (const int flags = flagsOf(p.length); flags > 0) symbol(glyph::flagUp8 + static_cast<char32_t>(2 * (flags - 1) + (p.up ? 0 : 1)), x - 0.06f, y + p.stemEnd);
    }

    void drawBeam(std::vector<Piece>& pieces, const std::vector<std::size_t>& group, float y) {
        auto &a = pieces[group.front()], &b = pieces[group.back()];
        const bool up = a.up;
        const float xa = stemX(a), xb = stemX(b);
        const auto tip = [&](const Piece& p) { return up ? p.headTop : p.headBottom; };
        const float slope = std::clamp((tip(b) - tip(a)) * 0.5f, -1.0f, 1.0f) / std::max(xb - xa, 1.0f);
        // Move the beam away until every stem is long enough.
        float base = up ? 1e9f : -1e9f;
        for (const auto i : group) {
            const float wanted = tip(pieces[i]) + (up ? -3.2f : 3.2f) - slope * (stemX(pieces[i]) - xa);
            base = up ? std::min(base, wanted) : std::max(base, wanted);
        }
        const auto beamAt = [&](float x) { return base + slope * (x - xa); };
        for (const auto i : group) {
            auto& p = pieces[i];
            p.stemEnd = beamAt(stemX(p));
            line(stemX(p), y + (up ? p.headBottom - 0.15f : p.headTop + 0.15f), stemX(p), y + p.stemEnd, 0.13f);
        }
        const float inward = up ? 0.75f : -0.75f;
        const auto bar = [&](float x1, float x2, int level) { const float o = y + inward * static_cast<float>(level) + (up ? 0.25f : -0.25f); page_.beams.push_back({x1 - 0.06f, beamAt(x1) + o, x2 + 0.06f, beamAt(x2) + o, 0.5f}); };
        bar(xa, xb, 0);
        for (int level = 1; level < 3; ++level)
            for (std::size_t k = 0; k < group.size(); ++k) {
                if (flagsOf(pieces[group[k]].length) <= level) continue;
                std::size_t end = k;
                while (end + 1 < group.size() && flagsOf(pieces[group[end + 1]].length) > level) ++end;
                const float x1 = stemX(pieces[group[k]]);
                if (end > k) bar(x1, stemX(pieces[group[end]]), level);
                else if (k > 0) bar(x1 - 1.1f, x1, level);
                else bar(x1, x1 + 1.1f, level);
                k = end;
            }
    }

    void drawTriplets(const std::vector<Piece>& pieces, float y) {
        std::map<std::pair<int, Tick>, std::vector<const Piece*>> groups;
        for (const auto& p : pieces) if (!p.wholeBar && isTriplet(p.length)) groups[{p.voice, p.start / kPpq}].push_back(&p);
        for (const auto& [key, g] : groups) {
            const Piece* lead = nullptr;
            float extreme = 1e9f;
            bool up = true;
            for (const auto* p : g) if (!p->rest) { if (lead == nullptr) { lead = p; up = p->up; extreme = up ? 1e9f : -1e9f; } extreme = up ? std::min(extreme, p->stemEnd) : std::max(extreme, p->stemEnd); }
            if (lead == nullptr) continue;
            const float x1 = g.front()->x, x2 = g.back()->x + kHead, at = y + extreme + (up ? -1.0f : 1.4f);
            symbol(glyph::tuplet3, 0.5f * (x1 + x2) - 0.5f, at + 0.3f);
            const bool beamed = std::all_of(g.begin(), g.end(), [](const Piece* p) { return p->beam != 0; });
            if (!beamed && g.size() > 1) { const float hook = up ? 0.6f : -0.6f; line(x1, at, 0.5f * (x1 + x2) - 0.8f, at, 0.13f); line(0.5f * (x1 + x2) + 0.8f, at, x2, at, 0.13f); line(x1, at, x1, at + hook, 0.13f); line(x2, at, x2, at + hook, 0.13f); }
        }
    }

    void drawArticulations(const Piece& p, float y, bool twoVoices) {
        std::uint8_t signs = 0;
        for (const auto* n : p.notes) if (n->start == p.start) signs |= n->articulations;
        if (signs == 0) return;
        const bool above = twoVoices ? p.voice == 0 : !p.up;
        const Ref ref{Ref::Kind::Note, p.notes.front()->id, 0};
        // On the side of the heads, clear of staff lines; in two voices, at the stem.
        const bool atStem = twoVoices;
        float at = above ? (atStem ? p.stemEnd : p.headTop) - 1.0f : (atStem ? p.stemEnd : p.headBottom) + 1.0f;
        const auto put = [&](Articulation a, char32_t code, float size, float centre) {
            if (!(signs & static_cast<std::uint8_t>(a))) return;
            if (at > -0.4f && at < 4.4f && std::abs(at - std::round(at)) < 0.1f) at += above ? -0.5f : 0.5f;
            symbol(code + (above ? 0u : 1u), p.x + 0.5f * kHead - centre, y + at, ref);
            at += above ? -size : size;
        };
        put(Articulation::Staccato, glyph::staccatoAbove, 0.8f, 0.17f);
        put(Articulation::Staccatissimo, glyph::staccatissimoAbove, 1.2f, 0.2f);
        put(Articulation::Tenuto, glyph::tenutoAbove, 0.8f, 0.67f);
        if (signs & (static_cast<std::uint8_t>(Articulation::Accent) | static_cast<std::uint8_t>(Articulation::Marcato))) at = above ? std::min(at, -0.9f) : std::max(at, 4.9f);
        put(Articulation::Accent, glyph::accentAbove, 1.2f, 0.68f);
        put(Articulation::Marcato, glyph::marcatoAbove, 1.3f, 0.47f);
        if (signs & static_cast<std::uint8_t>(Articulation::Fermata)) symbol(glyph::fermataAbove, p.x + 0.5f * kHead - 1.2f, y + std::min({-1.3f, p.headTop - 1.6f, above ? at - 0.3f : 9.0f, p.up ? p.stemEnd - 0.8f : 9.0f}), ref);
    }

    struct Head { float x, y, width; bool up; int system; Tick start; bool tied; };

    /// Ties between the parts of a long note on this system, including from the line before.
    void drawTies(int system) {
        for (auto& [id, list] : heads_) {
            if (list.back().system != system) continue;
            for (std::size_t i = 0; i < list.size(); ++i) {
                const auto& h = list[i];
                if (h.system == system && h.tied) {
                    const float bulge = h.up ? 0.9f : -0.9f, y = h.y + (h.up ? 0.6f : -0.6f), x1 = h.x + h.width + 0.05f;
                    const bool here = i + 1 < list.size() && list[i + 1].system == system;
                    page_.curves.push_back({x1, y, here ? list[i + 1].x - 0.05f : page_.systems.back().right - 0.2f, y, bulge, {}});
                }
                if (h.system == system && i > 0 && list[i - 1].system == system - 1 && list[i - 1].tied) {
                    const float y = h.y + (h.up ? 0.6f : -0.6f);
                    page_.curves.push_back({h.x - 1.6f, y, h.x - 0.05f, y, h.up ? 0.7f : -0.7f, {}});
                }
            }
        }
    }

    void drawMarks(int index, const std::vector<float>& ys, const std::vector<float>& below, float above) {
        const auto& sys = page_.systems.back();
        const Tick from = sys.stops.front().tick, to = sys.stops.back().tick;
        const auto lineOf = [&](TrackId track) { // Between the piano staves, or under the staff.
            std::size_t s = 0;
            if (track != 0) for (std::size_t i = 0; i < staves_.size(); ++i) if (staves_[i].track == track) { s = i; break; }
            if (staves_[s].joinedToNext) return 0.5f * (ys[s] + 4.0f + ys[s + 1]) + 0.4f;
            return ys[s] + 4.0f + std::max(3.0f, std::min(below[s], 6.0f) + 0.8f);
        };
        static constexpr char32_t p = 0xE520, m = 0xE521, f = 0xE522, sf = 0xE524;
        const auto letters = [](DynamicLevel l) -> std::vector<char32_t> {
            switch (l) {
                case DynamicLevel::Ppp: return {p, p, p}; case DynamicLevel::Pp: return {p, p}; case DynamicLevel::P: return {p}; case DynamicLevel::Mp: return {m, p};
                case DynamicLevel::Mf: return {m, f}; case DynamicLevel::F: return {f}; case DynamicLevel::Ff: return {f, f}; case DynamicLevel::Fff: return {f, f, f}; default: return {sf, f};
            }
        };
        std::vector<std::pair<float, float>> taken; // Dynamics on this system, so hairpins can stop short of them.
        for (std::size_t i = 0; i < score_.dynamics.size(); ++i) {
            const auto& d = score_.dynamics[i];
            if (d.tick < from || d.tick >= to) continue;
            const Ref ref{Ref::Kind::Dynamic, static_cast<std::uint32_t>(i), d.tick};
            float x = page_.xOf(index, static_cast<double>(d.tick)) - 0.3f;
            const float y = lineOf(d.track), startX = x;
            for (const auto c : letters(d.level)) { symbol(c, x, y + 0.4f, ref); x += c == m ? 1.75f : c == f ? 1.25f : c == sf ? 0.8f : 1.3f; }
            taken.push_back({startX, x + 0.4f});
            page_.boxes.push_back({startX - 0.4f, y - 1.3f, x - startX + 1.0f, 2.6f, ref});
        }
        for (std::size_t i = 0; i < score_.hairpins.size(); ++i) {
            const auto& h = score_.hairpins[i];
            if (h.end <= from || h.start >= to) continue;
            const Ref ref{Ref::Kind::Hairpin, static_cast<std::uint32_t>(i), h.start};
            float x1 = page_.xOf(index, static_cast<double>(std::max(h.start, from))), x2 = page_.xOf(index, static_cast<double>(std::min(h.end, to))) - 0.5f;
            for (const auto& [a, b] : taken) { if (a <= x1 + 0.5f && b > x1) x1 = b + 0.2f; if (a > x1 && a < x2 + 0.8f) x2 = std::min(x2, a - 0.4f); }
            x2 = std::max(x2, x1 + 1.5f);
            const float y = lineOf(h.track), total = static_cast<float>(h.end - h.start);
            const float open1 = 0.75f * static_cast<float>(std::max(h.start, from) - h.start) / total, open2 = 0.75f * static_cast<float>(std::min(h.end, to) - h.start) / total;
            const float a = h.crescendo ? open1 : 0.75f - open1, b = h.crescendo ? open2 : 0.75f - open2;
            line(x1, y - a, x2, y - b, 0.15f, ref);
            line(x1, y + a, x2, y + b, 0.15f, ref);
            page_.boxes.push_back({x1, y - 1.1f, x2 - x1, 2.2f, ref});
        }
        for (std::size_t i = 0; i < score_.slurs.size(); ++i) {
            const auto a = heads_.find(score_.slurs[i].first), b = heads_.find(score_.slurs[i].last);
            if (a == heads_.end() || a->second.front().system > index) continue;
            const Ref ref{Ref::Kind::Slur, static_cast<std::uint32_t>(i), 0};
            const auto& first = a->second.front();
            const bool ends = b != heads_.end() && b->second.front().system == index;
            const bool starts = first.system == index;
            if (!starts && !ends && (b != heads_.end() && b->second.front().system < index)) continue;
            // Above the notes, over the highest one it covers.
            const float x1 = starts ? first.x + 0.6f : sys.stops.front().x - 1.0f, x2 = ends ? b->second.front().x + 0.6f : sys.right - 0.3f;
            const float y1 = (starts ? first.y : b != heads_.end() && ends ? b->second.front().y : first.y) - (starts && first.up ? 4.0f : 1.1f), y2 = (ends ? b->second.front().y : first.y) - (ends && b->second.front().up ? 4.0f : 1.1f);
            float highest = std::min(y1, y2);
            const auto staff = std::find_if(staves_.begin(), staves_.end(), [&](const StaffPlan& s) { return s.ids.contains(score_.slurs[i].first); });
            if (staff != staves_.end()) for (const auto id : staff->ids) if (const auto h = heads_.find(id); h != heads_.end()) for (const auto& k : h->second) if (k.system == index && k.x > x1 && k.x < x2) highest = std::min(highest, k.y - (k.up ? 4.2f : 1.2f));
            const float reach = std::min(y1, y2) - highest;
            const float bulge = -std::clamp(1.2f + 0.04f * (x2 - x1) + 1.4f * reach, 1.2f, 7.0f);
            page_.curves.push_back({x1, y1, x2, y2, bulge, ref});
            page_.boxes.insert(page_.boxes.begin(), {x1, std::min(y1, y2) + bulge * 0.8f, x2 - x1, std::abs(bulge) * 0.8f + 0.4f, ref}); // Below the notes, which are easier to miss.
        }
        float slurTop = sys.top;
        for (const auto& c : page_.curves) if (c.ref.kind == Ref::Kind::Slur && c.y1 < sys.bottom && c.y1 > sys.top - 12.0f) slurTop = std::min(slurTop, std::min(c.y1, c.y2) + c.height);
        const float tempoY = std::min(sys.top - std::max(3.0f, above - 0.5f) - 0.6f, slurTop - 1.0f);
        for (const auto& t : tempoLabels(score_)) {
            if (t.end < from || t.tick >= to || (t.tick < from && t.end == t.tick)) continue;
            const Ref ref{Ref::Kind::Tempo, 0, t.tick};
            const float x = page_.xOf(index, static_cast<double>(std::max(t.tick, from))) - (t.tick == 0 ? 3.0f : 0.0f) + (t.tick == 0 && t.kind != TempoLabel::Kind::Metronome ? 9.0f : 0.0f);
            if (t.kind == TempoLabel::Kind::Metronome) {
                symbol(glyph::metronomeQuarter, x, tempoY, ref, 0.75f);
                char text[24];
                std::snprintf(text, sizeof text, "= %g", std::round(t.bpm * 10.0) / 10.0);
                page_.texts.push_back({x + 1.6f, tempoY, 2.0f, text, false, true, ref});
                page_.boxes.push_back({x - 0.3f, tempoY - 2.2f, 8.0f, 2.8f, ref});
            } else {
                const float x2 = page_.xOf(index, static_cast<double>(std::min(t.end, to))) - 0.6f;
                if (t.tick >= from) page_.texts.push_back({x, tempoY, 2.0f, t.kind == TempoLabel::Kind::Slower ? "rit." : "accel.", true, false, ref});
                for (float dash = x + (t.tick >= from ? 4.4f : 0.0f); dash + 0.8f < x2; dash += 1.6f) line(dash, tempoY - 0.3f, dash + 0.8f, tempoY - 0.3f, 0.12f, ref);
                page_.boxes.push_back({x - 0.3f, tempoY - 2.0f, std::max(4.5f, x2 - x), 2.6f, ref});
            }
        }
    }

    const Score& score_;
    const Options& options_;
    Page page_;
    std::vector<StaffPlan> staves_;
    std::vector<Bar> bars_;
    std::map<NoteId, std::vector<Head>> heads_;
};

} // namespace

Page engrave(const Score& score, const Options& options) {
    auto safe = options;
    safe.width = std::max(safe.width, 45.0f);
    return Builder(score, safe).build();
}

} // namespace va::notation
