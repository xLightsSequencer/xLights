/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Audio analysis for automation clients: getAudioFeatures (loudness envelope,
// band energies, onsets, beats, ranked highlights of the open sequence's
// audio) and addAnalysisTimingTrack (saves beats, onsets or highlights as a
// timing track through addTimingTrack's edit path).
//
// The whole-track results are cached per audio file (see CacheFor) so asking
// about several windows of one song analyses it once.

#include "SeqAutomationInternal.h"

#include "Element.h"
#include "SequenceFile.h"
#include "xLightsShowContext.h"
#include "../media/AudioManager.h"
#include "../media/OnsetDetector.h"
#include "../media/TempoDetector.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <list>
#include <memory>
#include <mutex>
#include <set>

namespace SeqAuto {

namespace {

using nlohmann::json;

// The loudness grid the whole-track statistics and the highlight search use.
constexpr int kBaseStepMS = 100;
constexpr int kDefaultResolutionMS = 100;
constexpr int kMinResolutionMS = 10;
constexpr size_t kMaxLoudnessPoints = 1000;
constexpr size_t kMaxOnsetsReturned = 1000;
constexpr size_t kMaxBeatsReturned = 2000;
constexpr int kMaxHighlights = 100;
constexpr int kDefaultHighlights = 10;
constexpr int kDefaultHighlightSpacingMS = 500;
constexpr double kOnsetHighlightStrength = 0.7;
constexpr double kMinOnsetStrength = 0.02;
constexpr double kPeakMinLevel = 0.5;
constexpr double kPeakProminence = 0.1;
constexpr double kStepChange = 0.25;
constexpr int kMaxHighlightLengthMS = 2000;
constexpr size_t kCacheEntries = 4;
constexpr double kPi = 3.14159265358979323846;

double Round3(double v) {
    return std::round(v * 1000.0) / 1000.0;
}

struct Steps {
    std::vector<float> rms, peak, low, mid, high;
};

// Loudness (RMS and absolute peak) and, when asked, low/mid/high band RMS for
// `count` steps of `stepMS` starting at `startMS`. The bands come from two
// two-pole low-pass filters (250 Hz and 4 kHz): low = below the first, high = above the
// second, mid = between. They are approximate and cheap, enough to say which
// part of the spectrum a moment is made of.
void ComputeSteps(const float* x, long n, long rate, long long startMS, int stepMS, size_t count, bool bands, Steps& out) {
    out.rms.assign(count, 0.0f);
    out.peak.assign(count, 0.0f);
    if (bands) {
        out.low.assign(count, 0.0f);
        out.mid.assign(count, 0.0f);
        out.high.assign(count, 0.0f);
    }
    if (x == nullptr || n <= 0 || rate <= 0) return;
    const double perMS = double(rate) / 1000.0;
    const double a1 = 1.0 - std::exp(-2.0 * kPi * 250.0 / double(rate));
    const double a2 = 1.0 - std::exp(-2.0 * kPi * 4000.0 / double(rate));
    double lp1 = 0.0, lp1b = 0.0, lp2 = 0.0, lp2b = 0.0;
    auto filter = [&](double v) {
        lp1 += a1 * (v - lp1);
        lp1b += a1 * (lp1 - lp1b);
        lp2 += a2 * (v - lp2);
        lp2b += a2 * (lp2 - lp2b);
    };
    if (bands) {
        // Let the filters settle on the audio just before the window.
        const long first = std::clamp((long)std::llround(double(startMS) * perMS), 0L, n);
        for (long i = std::max(0L, first - (long)(rate / 20)); i < first; ++i) {
            filter(double(x[i]));
        }
    }
    for (size_t k = 0; k < count; ++k) {
        const long s0 = std::clamp((long)std::llround(double(startMS + (long long)k * stepMS) * perMS), 0L, n);
        const long s1 = std::clamp((long)std::llround(double(startMS + (long long)(k + 1) * stepMS) * perMS), 0L, n);
        if (s1 <= s0) continue;
        double sum = 0.0, sumLow = 0.0, sumMid = 0.0, sumHigh = 0.0;
        float pk = 0.0f;
        for (long i = s0; i < s1; ++i) {
            const double v = x[i];
            sum += v * v;
            pk = std::max(pk, (float)std::fabs(v));
            if (bands) {
                filter(v);
                const double mid = lp2b - lp1b;
                const double high = v - lp2b;
                sumLow += lp1b * lp1b;
                sumMid += mid * mid;
                sumHigh += high * high;
            }
        }
        const double len = double(s1 - s0);
        out.rms[k] = (float)std::sqrt(sum / len);
        out.peak[k] = pk;
        if (bands) {
            out.low[k] = (float)std::sqrt(sumLow / len);
            out.mid[k] = (float)std::sqrt(sumMid / len);
            out.high[k] = (float)std::sqrt(sumHigh / len);
        }
    }
}

struct Onset {
    long ms = 0;
    double strength = 0.0; // 0..1, the strongest onset of the track is 1
};

// Everything computed for one audio file. Components are filled in when first
// needed.
struct Analysis {
    const AudioManager* am = nullptr;
    std::string file;
    long size = 0;
    long rate = 0;
    long long mtime = 0;

    const float* samples = nullptr; // valid while the audio manager is
    long long durationMS = 0;

    bool haveBase = false;
    Steps base;
    float maxRms = 0, maxPeak = 0;

    bool haveOnsets = false;
    std::vector<Onset> onsets;

    bool haveTempo = false;
    TempoResult tempo;
};

std::mutex g_cacheMutex;
std::list<std::shared_ptr<Analysis>> g_cache; // most recently used first
int g_analysisRuns = 0;

long long FileTime(const std::string& file) {
    std::error_code ec;
    auto t = std::filesystem::last_write_time(file, ec);
    if (ec) return 0;
    return (long long)t.time_since_epoch().count();
}

// The cached analysis for this audio (a new empty one when it hasn't been
// analysed). Keyed by the file, its length, rate and modification time as
// well as the AudioManager, so a file edited on disk, or a manager freed and
// another made at the same address, doesn't give old results.
std::shared_ptr<Analysis> CacheFor(AudioManager* am) {
    const std::string file = am->FileName();
    const long long mtime = FileTime(file);
    std::lock_guard<std::mutex> lock(g_cacheMutex);
    for (auto it = g_cache.begin(); it != g_cache.end(); ++it) {
        const Analysis& a = **it;
        if (a.am == am && a.file == file && a.size == am->GetTrackSize() && a.rate == am->GetRate() && a.mtime == mtime) {
            auto hit = *it;
            g_cache.erase(it);
            g_cache.push_front(hit);
            hit->samples = am->GetRawLeftDataPtr(0);
            return hit;
        }
    }
    auto a = std::make_shared<Analysis>();
    a->am = am;
    a->file = file;
    a->size = am->GetTrackSize();
    a->rate = am->GetRate();
    a->mtime = mtime;
    a->durationMS = a->rate > 0 ? (long long)a->size * 1000 / a->rate : 0;
    a->samples = am->GetRawLeftDataPtr(0);
    g_cache.push_front(a);
    while (g_cache.size() > kCacheEntries) g_cache.pop_back();
    return a;
}

// Why the audio can't be analysed now, or "".
std::string AudioProblem(AudioManager* am) {
    if (am == nullptr) return "No audio is loaded for this track.";
    if (!am->IsOk()) return "The audio file could not be loaded: " + am->GetResultMessage();
    if (am->GetTrackSize() <= 0 || am->GetRate() <= 0) return "The audio is empty.";
    if (!am->IsDataLoaded()) return "The audio is still loading; try again in a moment.";
    return "";
}

// Fills the base loudness grid. Returns true if it ran now (not cached).
bool EnsureBase(AudioManager* am, Analysis& a) {
    if (a.haveBase) return false;
    const size_t count = (size_t)((a.durationMS + kBaseStepMS - 1) / kBaseStepMS);
    ComputeSteps(a.samples, a.size, a.rate, 0, kBaseStepMS, count, false, a.base);
    auto maxOf = [](const std::vector<float>& v) { return v.empty() ? 0.0f : *std::max_element(v.begin(), v.end()); };
    a.maxRms = maxOf(a.base.rms);
    a.maxPeak = maxOf(a.base.peak);
    a.haveBase = true;
    ++g_analysisRuns;
    return true;
}

bool EnsureOnsets(AudioManager* am, Analysis& a) {
    if (a.haveOnsets) return false;
    OnsetDetectorOptions opts;
    const std::vector<long> ms = DetectOnsets(am, opts);
    const OnsetEnvelope env = ComputeOnsetEnvelope(am, opts);
    std::vector<double> raw;
    double top = 0.0;
    const double perFrame = env.sampleRate > 0 ? 1000.0 * double(env.hopSize) / double(env.sampleRate) : 0.0;
    for (long t : ms) {
        double f = 0.0;
        if (perFrame > 0.0 && !env.flux.empty()) {
            const long i = std::clamp((long)std::lround((double(t) - perFrame * 0.5) / perFrame), 0L, (long)env.flux.size() - 1);
            f = env.flux[(size_t)i];
        }
        raw.push_back(f);
        top = std::max(top, f);
    }
    a.onsets.clear();
    for (size_t i = 0; i < ms.size(); ++i) {
        const double strength = top > 0.0 ? std::min(1.0, raw[i] / top) : 0.0;
        // Numerical noise in a clean passage can pass the detector's relative threshold.
        if (strength >= kMinOnsetStrength) a.onsets.push_back({ ms[i], strength });
    }
    a.haveOnsets = true;
    ++g_analysisRuns;
    return true;
}

bool EnsureTempo(AudioManager* am, Analysis& a) {
    if (a.haveTempo) return false;
    a.tempo = DetectTempo(am);
    a.haveTempo = true;
    ++g_analysisRuns;
    return true;
}

// ---- highlights ------------------------------------------------------------
//
// Deterministic and simple. On the track-normalised 100 ms loudness grid n[]
// (RMS / the loudest step) and its 3-step moving average s[]:
//   peak  a local maximum of s at least 0.5 high that stands 0.1 or more above
//         the average of the 2 s around it. Score: s.
//   onset an onset (spectral flux) with strength >= 0.7. Score: strength.
//   rise  the biggest jump up of the next 300 ms vs the previous 300 ms
//         (>= 0.25) within +-300 ms. Score: the jump.
//   drop  the same going down. Score: the size of the drop.
// Candidates are ranked by score (ties: earlier first) and taken greedily,
// skipping any within minSpacingMS of one already taken. Length: a drop is
// 300 ms; the others last while s stays above half its starting level, from
// 100 ms to 2 s.

struct Highlight {
    long long ms = 0;
    long long lengthMS = 0;
    double score = 0.0;
    std::string kind;
    std::string why;
};

std::vector<Highlight> FindHighlights(const Analysis& a, long long startMS, long long endMS, int maxCount, int minSpacingMS) {
    std::vector<Highlight> out;
    const int N = (int)a.base.rms.size();
    if (N == 0 || a.maxRms <= 0.0f) return out;
    std::vector<double> n(N), s(N);
    for (int i = 0; i < N; ++i) n[i] = a.base.rms[i] / a.maxRms;
    auto nAt = [&](int i) { return n[std::clamp(i, 0, N - 1)]; };
    for (int i = 0; i < N; ++i) s[i] = (nAt(i - 1) + nAt(i) + nAt(i + 1)) / 3.0;
    auto sAt = [&](int i) { return s[std::clamp(i, 0, N - 1)]; };
    auto delta = [&](int i) {
        return (nAt(i) + nAt(i + 1) + nAt(i + 2)) / 3.0 - (nAt(i - 3) + nAt(i - 2) + nAt(i - 1)) / 3.0;
    };

    std::vector<Highlight> cand;
    auto fmt = [](double v) {
        std::string t = std::to_string(Round3(v));
        t.erase(t.find_last_not_of('0') + 1);
        if (!t.empty() && t.back() == '.') t.pop_back();
        return t;
    };
    const int i0 = (int)std::max(0LL, startMS / kBaseStepMS);
    const int i1 = (int)std::min<long long>(N, (endMS + kBaseStepMS - 1) / kBaseStepMS);
    for (int i = i0; i < i1; ++i) {
        // peak
        if (sAt(i) >= kPeakMinLevel && sAt(i) >= sAt(i - 1) && sAt(i) > sAt(i + 1)) {
            double mean = 0.0;
            for (int j = i - 10; j <= i + 10; ++j) mean += sAt(j);
            mean /= 21.0;
            if (sAt(i) - mean >= kPeakProminence) {
                cand.push_back({ (long long)i * kBaseStepMS + kBaseStepMS / 2, 0, sAt(i), "peak",
                                 "loudness peak (" + fmt(sAt(i)) + " of the track's loudest)" });
            }
        }
        // rise / drop
        const double d = delta(i);
        if (d >= kStepChange) {
            bool best = true;
            for (int j = i - 3; j <= i + 3 && best; ++j) {
                if (j < i) best = d > delta(j);
                else if (j > i) best = d >= delta(j);
            }
            if (best) cand.push_back({ (long long)i * kBaseStepMS, 0, d, "rise", "sudden rise (+" + fmt(d) + " loudness within 0.3 s)" });
        } else if (-d >= kStepChange) {
            bool best = true;
            for (int j = i - 3; j <= i + 3 && best; ++j) {
                if (j < i) best = -d > -delta(j);
                else if (j > i) best = -d >= -delta(j);
            }
            if (best) cand.push_back({ (long long)i * kBaseStepMS, 0, -d, "drop", "sudden drop (-" + fmt(-d) + " loudness within 0.3 s)" });
        }
    }
    for (const Onset& o : a.onsets) {
        if (o.ms >= startMS && o.ms < endMS && o.strength >= kOnsetHighlightStrength) {
            // Weighted by how loud the music is there: onset strength is only
            // relative to the track's strongest onset, so a song's ordinary
            // beats would otherwise outrank its big moments.
            const int at = (int)std::min<long long>(N - 1, o.ms / kBaseStepMS);
            const double loud = std::max({ sAt(at), sAt(at + 1), sAt(at + 2) });
            cand.push_back({ o.ms, 0, o.strength * (0.25 + 0.75 * loud), "onset",
                             "strong onset (strength " + fmt(o.strength) + ", loudness " + fmt(loud) + ")" });
        }
    }
    for (Highlight& c : cand) {
        if (c.ms < startMS || c.ms >= endMS) c.score = -1.0;
    }
    std::erase_if(cand, [](const Highlight& c) { return c.score < 0.0; });
    std::stable_sort(cand.begin(), cand.end(), [](const Highlight& x, const Highlight& y) {
        if (x.score != y.score) return x.score > y.score;
        if (x.ms != y.ms) return x.ms < y.ms;
        return x.kind < y.kind;
    });
    for (Highlight& c : cand) {
        if ((int)out.size() >= maxCount) break;
        bool near = false;
        for (const Highlight& h : out) {
            if (std::llabs(h.ms - c.ms) < minSpacingMS) {
                near = true;
                break;
            }
        }
        if (near) continue;
        if (c.kind == "drop") {
            c.lengthMS = 300;
        } else {
            const int at = (int)std::min<long long>(N - 1, c.ms / kBaseStepMS);
            const double ref = std::max({ sAt(at), sAt(at + 1), sAt(at + 2) });
            int j = at;
            while (j < N && sAt(j) >= 0.5 * ref && (long long)(j - at) * kBaseStepMS < kMaxHighlightLengthMS) ++j;
            c.lengthMS = std::max<long long>(kBaseStepMS, (long long)(j - at) * kBaseStepMS);
        }
        c.lengthMS = std::min(c.lengthMS, std::max<long long>(1, a.durationMS - c.ms));
        out.push_back(c);
    }
    return out;
}

// ---- the audio a command works on ---------------------------------------------

struct Source {
    AudioManager* am = nullptr;
    std::string name;
    std::string file;
};

// Resolves the "track" argument ("" or "Main" = the sequence's own audio).
SeqAutomationResult FindSource(ISeqAutomationHost& host, const json& args, Source& out) {
    std::string err;
    const std::string track = StringOr(args, "track", "", err);
    if (!err.empty()) return BadArgs(err);
    SequenceFile* sf = host.Show().GetOpenSequenceFile();
    if (sf == nullptr) return Error(503, "No sequence file is open.");
    std::string lower = track;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    if (lower.empty() || lower == "main") {
        out.am = sf->GetMedia();
        out.name = "Main";
        out.file = sf->GetMediaFile();
        if (out.am == nullptr) {
            return Error(503, "This sequence has no audio loaded" +
                                  (out.file.empty() ? std::string(" (it has no media file).") : " (" + out.file + " is missing or could not be opened)."));
        }
    } else {
        int found = -1;
        for (int i = 0; i < sf->GetAltTrackCount(); ++i) {
            std::string n = sf->GetAltTrackDisplayName(i);
            std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            if (n == lower) found = i;
        }
        if (found < 0) return NotFound("No audio track named '" + track + "'; getAudioTracks lists them.");
        out.am = sf->GetAltTrackMedia(found);
        out.name = sf->GetAltTrackDisplayName(found);
        out.file = sf->GetAltTrack(found).path;
        if (out.am == nullptr) return Error(503, "The audio of track '" + out.name + "' is not loaded.");
    }
    if (std::string p = AudioProblem(out.am); !p.empty()) return Error(503, p);
    return Ok();
}

struct Window {
    long long start = 0;
    long long end = 0;
};

SeqAutomationResult ReadWindow(const json& args, const Analysis& a, Window& w) {
    std::string err;
    auto s = GetInt(args, "start", err);
    auto e = GetInt(args, "end", err);
    if (!err.empty()) return BadArgs(err);
    w.start = s ? *s : 0;
    w.end = e ? *e : a.durationMS;
    if (w.start < 0) return BadArgs("'start' must be 0 or more.");
    if (w.end > a.durationMS) w.end = a.durationMS;
    if (w.start >= w.end) {
        return BadArgs("The window " + std::to_string(w.start) + "-" + std::to_string(w.end) + " ms is empty; the audio is " +
                       std::to_string(a.durationMS) + " ms long.");
    }
    return Ok();
}

json Rounded(const std::vector<float>& v, double scale) {
    json a = json::array();
    for (float f : v) a.push_back(Round3(scale > 0.0 ? std::min(1.0, double(f) / scale) : 0.0));
    return a;
}

json HighlightJson(const Highlight& h, int rank) {
    return json{ { "rank", rank }, { "ms", h.ms }, { "lengthMS", h.lengthMS }, { "score", Round3(h.score) }, { "kind", h.kind }, { "why", h.why } };
}

// The values in [start, end) of an ascending list.
template <typename T, typename Get>
std::vector<T> InWindow(const std::vector<T>& v, const Window& w, Get get) {
    std::vector<T> out;
    for (const T& x : v) {
        const long long ms = get(x);
        if (ms >= w.start && ms < w.end) out.push_back(x);
    }
    return out;
}

SeqAutomationResult CmdGetAudioFeatures(ISeqAutomationHost& host, const json& args) {
    Source src;
    if (auto r = FindSource(host, args, src); r.code != 200) return r;
    std::string err;
    const long long resArg = IntOr(args, "resolutionMS", kDefaultResolutionMS, err);
    const long long maxH = IntOr(args, "maxHighlights", kDefaultHighlights, err);
    const long long spacing = IntOr(args, "minSpacingMS", kDefaultHighlightSpacingMS, err);
    auto includeArg = GetStringList(args, "include", err);
    if (!err.empty()) return BadArgs(err);
    if (resArg < kMinResolutionMS) return BadArgs("'resolutionMS' must be at least " + std::to_string(kMinResolutionMS) + ".");
    if (maxH < 1 || maxH > kMaxHighlights) return BadArgs("'maxHighlights' must be between 1 and " + std::to_string(kMaxHighlights) + ".");
    if (spacing < 0) return BadArgs("'minSpacingMS' must be 0 or more.");

    std::set<std::string> include;
    if (includeArg) {
        for (const auto& s : *includeArg) {
            if (s != "loudness" && s != "bands" && s != "onsets" && s != "beats" && s != "highlights") {
                return BadArgs("Unknown 'include' item '" + s + "'; use loudness, bands, onsets, beats, highlights.");
            }
            include.insert(s);
        }
    } else {
        include = { "loudness", "onsets", "beats", "highlights" };
    }

    auto a = CacheFor(src.am);
    Window w;
    if (auto r = ReadWindow(args, *a, w); r.code != 200) return r;

    bool ranNow = false;
    const bool wantOnsets = include.count("onsets") || include.count("highlights");
    ranNow |= EnsureBase(src.am, *a);
    if (wantOnsets) ranNow |= EnsureOnsets(src.am, *a);
    if (include.count("beats")) ranNow |= EnsureTempo(src.am, *a);

    json body;
    body["track"] = src.name;
    body["file"] = src.file;
    body["durationMS"] = a->durationMS;
    body["start"] = w.start;
    body["end"] = w.end;
    body["cached"] = !ranNow;
    json notes = json::array();

    if (include.count("loudness") || include.count("bands")) {
        long long res = resArg;
        const long long span = w.end - w.start;
        if ((size_t)((span + res - 1) / res) > kMaxLoudnessPoints) {
            res = (span + (long long)kMaxLoudnessPoints - 1) / (long long)kMaxLoudnessPoints;
            res = (res + 9) / 10 * 10;
            notes.push_back("resolutionMS was coarsened from " + std::to_string(resArg) + " to " + std::to_string(res) + " so the reply stays under " +
                            std::to_string(kMaxLoudnessPoints) + " points; ask for a shorter window for finer detail.");
        }
        const size_t count = (size_t)((span + res - 1) / res);
        Steps st;
        ComputeSteps(a->samples, a->size, a->rate, w.start, (int)res, count, include.count("bands") > 0, st);
        if (include.count("loudness")) {
            body["loudness"] = json{ { "resolutionMS", res }, { "startMS", w.start }, { "rms", Rounded(st.rms, a->maxRms) }, { "peak", Rounded(st.peak, a->maxPeak) } };
        }
        if (include.count("bands")) {
            body["bands"] = json{ { "resolutionMS", res },
                                  { "startMS", w.start },
                                  { "low", Rounded(st.low, a->maxRms) },
                                  { "mid", Rounded(st.mid, a->maxRms) },
                                  { "high", Rounded(st.high, a->maxRms) } };
        }
    }
    if (include.count("onsets")) {
        std::vector<Onset> in = InWindow(a->onsets, w, [](const Onset& o) { return (long long)o.ms; });
        json items = json::array();
        const size_t total = in.size();
        if (in.size() > kMaxOnsetsReturned) {
            std::stable_sort(in.begin(), in.end(), [](const Onset& x, const Onset& y) { return x.strength > y.strength; });
            in.resize(kMaxOnsetsReturned);
            std::sort(in.begin(), in.end(), [](const Onset& x, const Onset& y) { return x.ms < y.ms; });
            notes.push_back("Only the " + std::to_string(kMaxOnsetsReturned) + " strongest of " + std::to_string(total) + " onsets are listed; ask for a shorter window for all.");
        }
        for (const Onset& o : in) items.push_back(json{ { "ms", o.ms }, { "strength", Round3(o.strength) } });
        body["onsets"] = json{ { "count", total }, { "items", items } };
    }
    if (include.count("beats")) {
        std::vector<long> in = InWindow(a->tempo.beatMS, w, [](long b) { return (long long)b; });
        json beats = json::array();
        for (size_t i = 0; i < in.size() && i < kMaxBeatsReturned; ++i) beats.push_back(in[i]);
        if (in.size() > kMaxBeatsReturned) notes.push_back("Only the first " + std::to_string(kMaxBeatsReturned) + " beats are listed; ask for a shorter window.");
        json b{ { "bpm", Round3(a->tempo.bpm) }, { "confidence", Round3(a->tempo.confidence) }, { "count", in.size() }, { "ms", beats } };
        if (a->tempo.bpm <= 0.0f) b["note"] = "No steady tempo was found (too short, or no rhythmic material).";
        body["beats"] = b;
    }
    if (include.count("highlights")) {
        auto hs = FindHighlights(*a, w.start, w.end, (int)maxH, (int)spacing);
        json arr = json::array();
        for (size_t i = 0; i < hs.size(); ++i) arr.push_back(HighlightJson(hs[i], (int)i + 1));
        body["highlights"] = arr;
    }
    if (!notes.empty()) body["notes"] = notes;
    return Ok(body);
}

// ---- addAnalysisTimingTrack -----------------------------------------------------

struct RawMark {
    long long start = 0;
    long long end = 0;
    std::string label;
};

// Snaps marks to the frame grid and makes them non-overlapping: a mark ends no
// later than the next one starts, and one that would collapse is dropped.
json BuildMarks(ISeqAutomationHost& host, std::vector<RawMark> raw) {
    std::sort(raw.begin(), raw.end(), [](const RawMark& x, const RawMark& y) { return x.start < y.start; });
    const int frame = std::max(1, FrameMS(host));
    std::vector<RawMark> snapped;
    for (RawMark& m : raw) {
        m.start = SnapMS(host, m.start);
        m.end = SnapMS(host, m.end);
        if (!snapped.empty() && snapped.back().start == m.start) continue;
        snapped.push_back(m);
    }
    json out = json::array();
    for (size_t i = 0; i < snapped.size(); ++i) {
        RawMark& m = snapped[i];
        long long end = m.end;
        if (end <= m.start) end = m.start + frame;
        if (i + 1 < snapped.size() && end > snapped[i + 1].start) end = snapped[i + 1].start;
        if (end <= m.start) continue;
        out.push_back(json{ { "start", m.start }, { "end", end }, { "label", m.label } });
    }
    return out;
}

SeqAutomationResult CmdAddAnalysisTimingTrack(ISeqAutomationHost& host, const json& args) {
    Source src;
    if (auto r = FindSource(host, args, src); r.code != 200) return r;
    std::string err;
    auto name = GetString(args, "name", err);
    auto what = GetString(args, "what", err);
    const std::string ifExists = StringOr(args, "ifExists", "error", err);
    const long long maxH = IntOr(args, "maxHighlights", kDefaultHighlights, err);
    const long long spacing = IntOr(args, "minSpacingMS", kDefaultHighlightSpacingMS, err);
    if (!err.empty()) return BadArgs(err);
    if (!name || name->empty()) return BadArgs("'name' is required.");
    if (!what || (*what != "beats" && *what != "onsets" && *what != "highlights")) return BadArgs("'what' must be \"beats\", \"onsets\" or \"highlights\".");
    if (ifExists != "error" && ifExists != "replace" && ifExists != "unique") return BadArgs("'ifExists' must be \"error\", \"replace\" or \"unique\".");
    if (maxH < 1 || maxH > kMaxHighlights) return BadArgs("'maxHighlights' must be between 1 and " + std::to_string(kMaxHighlights) + ".");
    if (spacing < 0) return BadArgs("'minSpacingMS' must be 0 or more.");

    auto a = CacheFor(src.am);
    Window w;
    if (auto r = ReadWindow(args, *a, w); r.code != 200) return r;

    const SeqAutomationCommand* addTrack = FindSeqAutomationCommand("addTimingTrack");
    if (addTrack == nullptr || addTrack->handler == nullptr) return Error(500, "addTimingTrack is not available.");

    std::vector<RawMark> raw;
    json extra = json::object();
    if (*what == "beats") {
        EnsureBase(src.am, *a);
        EnsureTempo(src.am, *a);
        if (a->tempo.bpm <= 0.0f || a->tempo.beatMS.empty()) return Refused("No steady tempo was found in the audio, so there are no beats to save.");
        const std::vector<long> in = InWindow(a->tempo.beatMS, w, [](long b) { return (long long)b; });
        const long long period = (long long)std::llround(60000.0 / a->tempo.bpm);
        for (size_t i = 0; i < in.size(); ++i) {
            const long long next = i + 1 < in.size() ? in[i + 1] : in[i] + period;
            raw.push_back({ in[i], next, "" });
        }
        extra["bpm"] = Round3(a->tempo.bpm);
        extra["confidence"] = Round3(a->tempo.confidence);
    } else if (*what == "onsets") {
        EnsureBase(src.am, *a);
        EnsureOnsets(src.am, *a);
        for (const Onset& o : InWindow(a->onsets, w, [](const Onset& x) { return (long long)x.ms; })) raw.push_back({ o.ms, o.ms + 200, "" });
    } else {
        EnsureBase(src.am, *a);
        EnsureOnsets(src.am, *a);
        for (const Highlight& h : FindHighlights(*a, w.start, w.end, (int)maxH, (int)spacing)) raw.push_back({ h.ms, h.ms + h.lengthMS, h.kind });
    }
    json marks = BuildMarks(host, raw);
    if (marks.empty()) return Refused("No " + *what + " were found in " + std::to_string(w.start) + "-" + std::to_string(w.end) + " ms, so no track was added.");

    json add{ { "name", *name }, { "marks", marks }, { "ifExists", ifExists }, { "snap", false }, { "label", LabelOr(args, "Add Audio Analysis Track") } };
    SeqAutomationResult r = addTrack->handler(host, add);
    if (r.code == 200) {
        r.body["what"] = *what;
        r.body["marks"] = (int)marks.size();
        for (auto it = extra.begin(); it != extra.end(); ++it) r.body[it.key()] = it.value();
    }
    return r;
}

json Schema(const std::string& s) {
    return json::parse(s);
}

} // namespace

int AudioAnalysisRuns() {
    std::lock_guard<std::mutex> lock(g_cacheMutex);
    return g_analysisRuns;
}

void ClearAudioAnalysisCache() {
    std::lock_guard<std::mutex> lock(g_cacheMutex);
    g_cache.clear();
}

void RegisterAudioCommands(std::vector<SeqAutomationCommand>& out) {
    out.push_back({ "getAudioFeatures",
                    "Listen to the open sequence's audio (read-only). For a time window of the main audio, or of an "
                    "alternate track from getAudioTracks, returns any of: 'loudness' (RMS and peak per resolutionMS step, "
                    "0..1 against the loudest moment of the whole track so windows compare; steps are coarsened, with a "
                    "note, past 1000 points), 'bands' (low <250 Hz / mid / high >4 kHz loudness, on the same 0..1 scale as 'loudness' so "
                    "they compare with each other), 'onsets' (ms and 0..1 strength of percussive hits), 'beats' (bpm, confidence and beat "
                    "times) and 'highlights'. Highlights are the strongest moments, best first: loudness peaks, strong "
                    "onsets (strength >= 0.7) and sudden rises or drops of >= 0.25 loudness within 0.3 s, each with ms, "
                    "lengthMS, score (0..1), kind (peak|onset|rise|drop) and a 'why'; no two closer than minSpacingMS. "
                    "Use it to place effects on the music, e.g. sparks on the highlights. Whole-track analysis is cached "
                    "per audio file, so the first call on a long song is slower. 503 while the audio is missing or "
                    "still loading.",
                    Schema(R"({"type":"object","properties":{
                        "start":{"type":"integer","description":"Window start in ms (default 0)."},
                        "end":{"type":"integer","description":"Window end in ms (default: the end of the audio)."},
                        "track":{"type":"string","description":"Alternate audio track name; omit or \"Main\" for the sequence's own audio."},
                        "resolutionMS":{"type":"integer","minimum":10,"default":100,"description":"Loudness/bands step."},
                        "include":{"type":"array","items":{"type":"string","enum":["loudness","bands","onsets","beats","highlights"]},"description":"What to return (default: loudness, onsets, beats, highlights); ask for less to keep the reply small."},
                        "maxHighlights":{"type":"integer","minimum":1,"maximum":100,"default":10},
                        "minSpacingMS":{"type":"integer","minimum":0,"default":500,"description":"Minimum gap between highlights."}}})"),
                    &CmdGetAudioFeatures, false, false, true });

    out.push_back({ "addAnalysisTimingTrack",
                    "Analyse the audio (as getAudioFeatures does) and save the result as a new timing track: 'beats' "
                    "(one mark per beat), 'onsets' (a short mark per hit) or 'highlights' (a mark per highlight, labelled "
                    "with its kind). Limit it to a window with start/end. Refused if no beats/onsets/highlights are found, "
                    "or if the name is taken unless ifExists is \"replace\" or \"unique\". One undo step, like addTimingTrack.",
                    Schema(R"({"type":"object","properties":{
                        "name":{"type":"string","description":"The new timing track's name."},
                        "what":{"type":"string","enum":["beats","onsets","highlights"]},
                        "start":{"type":"integer","description":"Window start in ms (default 0)."},
                        "end":{"type":"integer","description":"Window end in ms (default: the end of the audio)."},
                        "track":{"type":"string","description":"Alternate audio track name; omit for the sequence's own audio."},
                        "ifExists":{"type":"string","enum":["error","replace","unique"],"description":"If the name is taken: fail (default), replace its marks, or add as name-1."},
                        "maxHighlights":{"type":"integer","minimum":1,"maximum":100,"default":10,"description":"For highlights."},
                        "minSpacingMS":{"type":"integer","minimum":0,"default":500,"description":"For highlights."},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["name","what"]})"),
                    &CmdAddAnalysisTimingTrack, true, true, true });
}

} // namespace SeqAuto
