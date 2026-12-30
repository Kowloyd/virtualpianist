#include "core/piano/PianoBank.h"
#include "core/common/FileIO.h"
#include "third_party/nlohmann/json.hpp"
#include <algorithm>
#include <atomic>
#include <mutex>
#include <thread>

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wpedantic"
#pragma GCC diagnostic ignored "-Wunused-function"
#elif defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#include "third_party/dr_flac/dr_flac.h"
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace va {
namespace {

Result<PianoSample> decode(const std::filesystem::path& path) {
    const auto bytes = readFile(path, 64u * 1024u * 1024u);
    if (!bytes) return Error{bytes.error()};
    unsigned int channels = 0, rate = 0;
    drflac_uint64 frames = 0;
    auto* pcm = drflac_open_memory_and_read_pcm_frames_s16(bytes.value().data(), bytes.value().size(), &channels, &rate, &frames, nullptr);
    if (pcm == nullptr) return Error{"Not a valid FLAC file: " + pathText(path)};
    PianoSample s;
    const bool usable = channels == 2 && rate == 48000 && frames > 16 && frames < 48000u * 60u;
    if (usable) s.data.assign(pcm, pcm + frames * 2);
    drflac_free(pcm, nullptr);
    if (!usable) return Error{"Unexpected audio format: " + pathText(path)};
    return s;
}

} // namespace

std::size_t PianoBank::bytes() const noexcept {
    std::size_t n = 0;
    const auto add = [&](const PianoSample& s) { n += s.data.size() * sizeof(std::int16_t); };
    for (const auto& z : zones) for (const auto& l : z.layers) add(l.sample);
    for (const auto* group : {&releases, &pedalDown, &pedalUp}) for (const auto& s : *group) add(s);
    return n;
}

Result<std::shared_ptr<const PianoBank>> PianoBank::load(const std::filesystem::path& folder) {
    const auto text = readFile(folder / "piano.json", 4u * 1024u * 1024u);
    if (!text) return Error{text.error()};
    auto bank = std::make_shared<PianoBank>();
    struct Job { std::filesystem::path path; PianoSample* into; };
    std::vector<Job> jobs;
    try {
        const auto j = nlohmann::json::parse(text.value().begin(), text.value().end());
        if (j.at("format") != "va-piano" || j.at("version") != 1) return Error{"Unsupported piano format"};
        const auto file = [&](const nlohmann::json& name) {
            const auto n = name.get<std::string>();
            if (n.find_first_of("/\\") != std::string::npos) throw std::runtime_error("invalid file name");
            return folder / "samples" / n;
        };
        bank->name = j.at("name").get<std::string>();
        bank->credit = j.at("credit").get<std::string>();
        bank->velocities = j.at("velocities").get<std::vector<int>>();
        if (bank->velocities.empty() || !std::is_sorted(bank->velocities.begin(), bank->velocities.end())) return Error{"The piano has no valid velocity layers"};
        const auto& notes = j.at("notes");
        if (notes.empty() || notes.size() > 128) return Error{"The piano has no notes"};
        bank->zones.resize(notes.size());
        for (std::size_t i = 0; i < notes.size(); ++i) {
            auto& zone = bank->zones[i];
            zone.key = notes[i].at("key").get<int>();
            const auto& layers = notes[i].at("layers");
            if (layers.size() != bank->velocities.size() || zone.key < 0 || zone.key > 127 || (i > 0 && zone.key <= bank->zones[i - 1].key)) return Error{"The piano's note list is damaged"};
            zone.layers.resize(layers.size());
            for (std::size_t l = 0; l < layers.size(); ++l) {
                auto& layer = zone.layers[l];
                layer.level = layers[l].at("level").get<float>();
                layer.target = layers[l].at("target").get<float>();
                layer.bright = layers[l].at("bright").get<float>();
                layer.targetBright = layers[l].at("targetBright").get<float>();
                jobs.push_back({file(layers[l].at("file")), &layer.sample});
            }
        }
        const std::pair<const char*, std::vector<PianoSample>*> groups[] = {{"releases", &bank->releases}, {"pedalDown", &bank->pedalDown}, {"pedalUp", &bank->pedalUp}};
        for (const auto& [name, group] : groups) {
            group->resize(j.at(name).size());
            for (std::size_t i = 0; i < group->size(); ++i) jobs.push_back({file(j.at(name)[i]), &(*group)[i]});
        }
    } catch (const std::exception& e) {
        return Error{std::string("The piano description is damaged: ") + e.what()};
    }
    // dr_flac examines the processor on first use, without protection against several threads.
    static std::once_flag once;
    std::call_once(once, [] { drflac__init_cpu_caps(); });
    std::atomic<std::size_t> next{0};
    std::vector<std::string> errors(jobs.size());
    std::vector<std::thread> workers;
    for (unsigned t = 0; t < std::clamp(std::thread::hardware_concurrency(), 1u, 8u); ++t)
        workers.emplace_back([&] {
            for (std::size_t i = next++; i < jobs.size(); i = next++) {
                if (auto s = decode(jobs[i].path)) *jobs[i].into = std::move(s).value();
                else errors[i] = s.error();
            }
        });
    for (auto& w : workers) w.join();
    for (const auto& e : errors) if (!e.empty()) return Error{e};
    return std::shared_ptr<const PianoBank>(std::move(bank));
}

} // namespace va
