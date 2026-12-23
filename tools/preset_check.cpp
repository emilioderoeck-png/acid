// Renders the presets of a text file (tools/presets/*.txt) the way they are meant to be played and prints figures for the sound designer.
//   g++ -std=c++17 -O2 -I../Source/DSP preset_check.cpp -o preset_check && ./preset_check presets/10_acid.txt [volumes.tsv]   (tools/calibrate.py does this for the whole bank)
// With a second argument it writes the volume that brings each preset to its category's level.
#include <complex>
#include <cstdio>
#include <fstream>
#include <map>
#include <memory>
#include "Presets.h"
#include "EngineGlue.h"

static const int SR = 44100;
struct Out { std::vector<float> l, r; };

// sequencer presets: one held key. Others: a short phrase with soft, medium and hard notes (chords for pads, keys, stabs and ambient)
static Out play (const Preset& p, int vel, float m1, float m2, float seconds = 8.0f)
{
    float v[P_COUNT]; presetToValues (p, v); v[VOLUME] = 0.3f; v[MACRO1] = m1; v[MACRO2] = m2;
    const std::string& c = p.category;
    const bool seq = v[SEQ_ON] > 0.5f, chord = ! seq && (c == "PAD" || c == "AMBIENT" || c == "KEYS" || c == "STAB");
    const bool low = c == "ACID" || c == "BASS" || c == "SEQ" || c == "PERC";
    v[POLY] = chord ? 1.0f : 0.0f;
    auto pat = std::make_unique<AtomicPattern>(); pat->assignAll (defaultPattern()); if (p.pattern >= 0) loadFactoryPattern (*pat, p.pattern);
    auto e = std::make_unique<AcidEngine>(); e->prepare (SR, pat.get());
    AcidEngine::Transport t; t.bpm = 125.0;
    const int n = (int) (seconds * SR); Out o; o.l.resize ((size_t) n); o.r.resize ((size_t) n);
    const int root = low ? 36 : 60;
    const int line[8] = { 0, 0, 12, 7, 0, 3, 10, 5 }, dyn[8] = { 0, -30, 27, -20, 0, -40, 27, 0 };
    const bool slow = c == "PAD" || c == "AMBIENT" || c == "FX";
    const int noteLen = slow ? SR * 4 : SR / 2, hold = slow ? SR * 3 : (int) (SR * 0.36);
    for (int i = 0; i < n; ++i)
    {
        if (i % 128 == 0) e->beginBlock (buildSynthParams (v, v, 0.0f, v), makeSeqParams (v), makeGenSettings (v), t);
        if (seq) { if (i == 0) e->noteOn (root, vel); }
        else
        {
            const int k = i / noteLen, at = i % noteLen, base = root + line[k % 8], vv = std::clamp (vel + dyn[k % 8], 1, 127);
            if (at == 0)    { e->noteOn (base, vv); if (chord) { e->noteOn (base + 3, vv); e->noteOn (base + 7, vv); e->noteOn (base + 10, vv); } }
            if (at == hold) { e->noteOff (base);    if (chord) { e->noteOff (base + 3);    e->noteOff (base + 7);    e->noteOff (base + 10); } }
        }
        e->renderSample (o.l[(size_t) i], o.r[(size_t) i]);
    }
    return o;
}

struct Fig { double level = 0, peak = 0, bright = 0, motion = 0, width = 0; std::vector<double> map; };
static Fig figures (const Out& o)
{
    Fig f; const int M = 4096, T = 48; const size_t n = o.l.size();
    double side = 0, mid = 0; std::vector<double> win;
    for (size_t a = 0; a + 4410 <= n; a += 4410) { double s = 0; for (size_t i = a; i < a + 4410; ++i) s += o.l[i] * o.l[i] + o.r[i] * o.r[i]; win.push_back (std::sqrt (s / 8820)); }
    std::sort (win.begin(), win.end()); double s = 0; int c = 0; for (size_t i = win.size() / 2; i < win.size(); ++i) { s += win[i] * win[i]; ++c; } f.level = std::sqrt (s / c);
    for (size_t i = 0; i < n; ++i) { f.peak = std::max ({ f.peak, (double) std::fabs (o.l[i]), (double) std::fabs (o.r[i]) }); mid += std::pow (o.l[i] + o.r[i], 2); side += std::pow (o.l[i] - o.r[i], 2); }
    f.width = std::sqrt (side / (mid + 1e-12));
    std::vector<double> cen; double tot = 0;
    for (int t = 0; t < T; ++t)
    {
        std::vector<std::complex<double>> a ((size_t) M); const size_t at = (size_t) t * (n - (size_t) M) / (size_t) T;
        for (int i = 0; i < M; ++i) a[(size_t) i] = 0.5 * (o.l[at + (size_t) i] + o.r[at + (size_t) i]) * (0.5 - 0.5 * std::cos (6.28318530718 * i / M));
        wt::detail::fft (a, false);
        double num = 0, den = 1e-14; std::vector<double> b (24, 1e-12);
        for (int k = 3; k < M / 2; ++k) { const double fr = k * (double) SR / M, e = std::norm (a[(size_t) k]); const int q = (int) (std::log2 (fr / 30.0) * 2.5); if (q >= 0 && q < 24) b[(size_t) q] += e; num += e * std::log2 (fr); den += e; }
        if (den > 1e-4) cen.push_back (num / den);
        for (double x : b) { f.map.push_back (x); tot += x; }
    }
    for (double& x : f.map) x = std::max (-45.0, 10.0 * std::log10 (x / (tot + 1e-12) * T));
    double m = 0; for (double x : cen) m += x / (double) cen.size(); double vv = 0; for (double x : cen) vv += (x - m) * (x - m) / (double) cen.size();
    f.bright = std::exp2 (m); f.motion = std::sqrt (vv);
    return f;
}
static double dist (const Fig& a, const Fig& b) { double d = 0; for (size_t i = 0; i < a.map.size(); ++i) d += std::pow (a.map[i] - b.map[i], 2); return std::sqrt (d / (double) a.map.size()); }

int main (int argc, char** argv)
{
    if (argc < 2) return 1;
    std::ifstream in (argv[1]); std::string ln; std::vector<Preset> ps; std::vector<std::string> keep;
    while (std::getline (in, ln)) if (! ln.empty() && ln[0] != '#') { keep.push_back (ln); ps.push_back (presetdata::parse (keep.back().c_str())); }
    for (const auto& e : presetdata::errors()) std::printf ("ERROR %s\n", e.c_str());
    static const std::map<std::string, double> target = { { "ACID", .13 }, { "BASS", .13 }, { "LEAD", .12 }, { "PAD", .10 }, { "AMBIENT", .09 }, { "PLUCK", .11 }, { "KEYS", .11 }, { "STAB", .12 }, { "SEQ", .12 }, { "PERC", .12 }, { "FX", .11 } };
    FILE* tsv = argc > 2 ? std::fopen (argv[2], "w") : nullptr;
    std::vector<Fig> fs;
    std::printf ("%-30s %6s %5s %7s %6s %5s %5s %5s %5s  %s\n", "preset", "volume", "peak", "bright", "motion", "width", "vel", "m1", "m2", "nearest in its category (under 5 = too alike)");
    for (const auto& p : ps) fs.push_back (figures (play (p, 100, 0, 0)));
    for (size_t i = 0; i < ps.size(); ++i)
    {
        const auto& p = ps[i]; const auto& f = fs[i];
        double best = 1e9; size_t bj = i; for (size_t j = 0; j < ps.size(); ++j) if (j != i && ps[j].category == p.category) { const double d = dist (f, fs[j]); if (d < best) { best = d; bj = j; } }
        const double tg = target.count (p.category) ? target.at (p.category) : 0.12, vol = 0.3 * tg / std::max (f.level, 1e-5);
        const double ve = dist (figures (play (p, 60, 0, 0, 4)), figures (play (p, 100, 0, 0, 4))), a = dist (f, figures (play (p, 100, 1, 0))), b = dist (f, figures (play (p, 100, 0, 1)));
        std::string warn;
        if (vol > 1.0) warn += " TOO-QUIET"; if (f.motion < 0.12) warn += " STATIC"; if (a < 3) warn += " M1-WEAK"; if (b < 3) warn += " M2-WEAK"; if (best < 5) warn += " TWIN"; if (f.peak / 0.3 * std::min (vol, 1.0) > 0.98) warn += " HOT";
        std::printf ("%-30s %6.3f %5.2f %5.0fHz %6.2f %5.2f %5.1f %5.1f %5.1f  %.1f %s%s\n", (p.category + "/" + p.name).c_str(), std::clamp (vol, 0.02, 1.0), f.peak * std::min (vol, 1.0) / 0.3, f.bright, f.motion, f.width, ve, a, b, best, bj == i ? "-" : ps[bj].name.c_str(), warn.c_str());
        std::string plain = p.name; for (char& ch : plain) if (ch == '_') ch = ' ';
        if (tsv) std::fprintf (tsv, "%s/%s\t%.4f\n", p.category.c_str(), plain.c_str(), std::clamp (vol, 0.02, 1.0));
    }
    if (tsv) std::fclose (tsv);
    return presetdata::errors().empty() ? 0 : 2;
}
