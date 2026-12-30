// Command-line front end: inspects, converts and renders without a GUI or audio device.
#include "core/app/Session.h"
#include "core/audio/DiagnosticTone.h"
#include "core/piano/SampledPiano.h"
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
int usage() {
    std::puts("Usage:\n"
              "  va_cli info    <file.mid|file.vaproj>\n"
              "  va_cli convert <input> <output.vaproj|output.mid>   (.mid = as written)\n"
              "  va_cli perform <input> <output.mid>                 (tempo and dynamics applied)\n"
              "  va_cli render  <input> <output.wav> [sampleRate] [piano folder]    (test tone without a piano folder)");
    return 2;
}
int fail(const std::string& message) { std::fprintf(stderr, "Error: %s\n", message.c_str()); return 1; }
} // namespace

int main(int argc, char** argv) {
    if (argc < 3) return usage();
    const std::string command = argv[1];
    std::shared_ptr<const va::PianoBank> bank;
    if (command == "render" && argc > 5) {
        auto loaded = va::PianoBank::load(argv[5]);
        if (!loaded) return fail(loaded.error());
        bank = std::move(loaded).value();
    }
    const auto controls = std::make_shared<va::PianoControls>();
    va::Session session([&]() -> std::unique_ptr<va::Instrument> {
        if (bank) return std::make_unique<va::SampledPiano>(bank, controls);
        return std::make_unique<va::DiagnosticTone>();
    });
    const auto opened = session.open(argv[2]);
    if (!opened) return fail(opened.error());
    for (const auto& w : opened.value().warnings) std::fprintf(stderr, "Note: %s\n", w.c_str());
    const auto& project = session.store().project();
    const auto& score = *project.score;

    if (command == "info") {
        const auto end = score.length();
        std::printf("%s\n  %zu tracks, %zu notes, %d bars, %.1f s, starts at %.1f BPM\n", project.title.c_str(), score.tracks.size(),
                    score.noteCount(), score.meter.positionAt(end > 0 ? end - 1 : 0).bar, score.tempo.secondsAt(static_cast<double>(end)), score.tempo.bpmAt(0));
        for (const auto& t : score.tracks)
            std::printf("  %-24s %6zu notes %6zu controllers%s\n", t.name.empty() ? "(unnamed)" : t.name.c_str(), t.notes.size(), t.controls.size(), t.muted ? "  muted" : "");
        return 0;
    }
    if (argc < 4) return usage();
    const std::filesystem::path output = argv[3];
    if (command == "convert" || command == "perform") {
        const bool midi = output.extension() == ".mid";
        if (!midi && (command == "perform" || output.extension() != ".vaproj")) return usage();
        const auto status = midi ? session.exportMidi(output, command == "perform") : session.save(output);
        return status ? 0 : fail(status.error());
    }
    if (command == "render") {
        const double rate = argc > 4 ? std::atof(argv[4]) : 48000.0;
        if (!(rate >= 8000.0 && rate <= 384000.0)) return fail("Sample rate must be between 8000 and 384000");
        const auto audio = session.render(rate);
        if (!audio) return fail(audio.error());
        if (const auto s = va::writeWav(output, audio.value()); !s) return fail(s.error());
        std::printf("%.1f s, peak %.3f\n", static_cast<double>(audio.value().left.size()) / rate, static_cast<double>(audio.value().peak()));
        return 0;
    }
    return usage();
}
