#pragma once
// Factory presets. Each one is a line of text:   CATEGORY/NAME/PATTERN/id=value id=value ...
//   - id is a parameter id from ParamSpec.h (cutoff, resonance, f2type, ...)
//   - value is a number in real units, or the name of a choice (SAW, LP24, COMB_+ ...; underscores stand for spaces)
//   - PATTERN is a factory pattern number, or - to keep the current pattern
//   - mNname=NAME names macro N; mN=TARGET:amount,TARGET:amount connects it (each target uses one of the 8 matrix
//     slots, in order). TARGET is a name from the MOD list (CUTOFF, F.DEC, DLY_MIX ...), amount is -1..1.
//   - HEARTBREAK only: dN=x..X.x.. is the drum lane of pad N (x hit, X accent). padNsmp=NAME picks a library sound.
// Anything not named stays at its default. A line that does not parse is reported by presetdata::errors()
// and checked by the offline tests. No JUCE dependency.

#include <cctype>
#include <cstdlib>
#include <string>
#include <vector>
#include "ParamSpec.h"
#include "DrumLibrary.h"
#include <vector>

struct PresetValue { int idx; float value; };

struct Preset
{
    std::string name, category;
    std::vector<PresetValue> values;
    int pattern = -1;        // factory pattern index, or -1 to keep the current pattern
    std::string macroName[4];          // empty = "MACRO n"
    std::string lane[8];               // HEARTBREAK: drum lanes ("x..X"), empty = pad left empty
    bool hasDrums = false;             // true when the preset defines drum lanes (they replace the current ones)
};

#if ACID_HEARTBREAK
 #include "HbPresetData.h"      // the kits: namespace presetdata { lines() }
#else
 #include "SynthPresetData.h"   // the synth sounds
#endif

namespace presetdata
{
    inline std::vector<std::string>& errors() { static std::vector<std::string> e; return e; }

    inline std::string normalise (std::string s)
    {
        for (auto& c : s) c = c == '_' ? ' ' : (char) std::toupper ((unsigned char) c);
        return s;
    }

    // number, or the name of one of the parameter's choices
    inline bool parseValue (const ParamSpec& sp, const std::string& tok, float& out)
    {
        char* end = nullptr;
        const double d = std::strtod (tok.c_str(), &end);
        if (end != tok.c_str() && *end == 0)
        {
            out = (float) d;
            return true;
        }
        if (sp.type != PType::Choice || sp.choices == nullptr) return false;

        const std::string want = normalise (tok);
        std::string cur;
        int idx = 0, firstWordMatch = -1, firstWordHits = 0;
        const std::string all = std::string (sp.choices) + "|";
        for (char c : all)
        {
            if (c != '|') { cur += c; continue; }
            const std::string n = normalise (cur);
            if (n == want) { out = (float) idx; return true; }
            if (n.substr (0, n.find (' ')) == want) { firstWordMatch = idx; ++firstWordHits; }
            cur.clear();
            ++idx;
        }
        if (firstWordHits == 1) { out = (float) firstWordMatch; return true; }
        return false;
    }

    // position of a name from the MOD list (the same order as kMappable), or -1
    inline int mapPosition (const std::string& name)
    {
        const std::string want = normalise (name);
        std::string cur;
        int idx = 0;
        const std::string all = std::string (kSpecs[MX1_DST].choices) + "|";   // "OFF|" + the mappable names
        for (char c : all)
        {
            if (c != '|') { cur += c; continue; }
            if (idx > 0 && normalise (cur) == want) return idx - 1;
            cur.clear();
            ++idx;
        }
        return -1;
    }

    inline int findParam (const std::string& id)
    {
        for (int i = 0; i < kSeqEnd; ++i)
            if (id == kSpecs[i].id) return i;
        return -1;
    }

    inline Preset parse (const char* line)
    {
        Preset p;
        const std::string s (line);
        const size_t a = s.find ('/'), b = s.find ('/', a + 1), c = s.find ('/', b + 1);
        if (a == std::string::npos || b == std::string::npos || c == std::string::npos)
        {
            errors().push_back (std::string ("bad preset line: ") + line);
            return p;
        }
        p.category = s.substr (0, a);
        p.name = s.substr (a + 1, b - a - 1);
        const std::string pat = s.substr (b + 1, c - b - 1);
        p.pattern = pat == "-" ? -1 : std::atoi (pat.c_str());

        const std::string body = s.substr (c + 1);
        int slot = 0;
        size_t i = 0;
        while (i < body.size())
        {
            while (i < body.size() && body[i] == ' ') ++i;
            if (i >= body.size()) break;
            size_t j = i;
            while (j < body.size() && body[j] != ' ') ++j;
            const std::string tok = body.substr (i, j - i);
            i = j;

            const size_t eq = tok.find ('=');
            const std::string key = eq == std::string::npos ? tok : tok.substr (0, eq);
            const std::string val = eq == std::string::npos ? std::string() : tok.substr (eq + 1);

            // ---- macro name / macro targets / drum lane / pad sound
            if (key.size() >= 2 && key[0] == 'm' && key[1] >= '1' && key[1] < (char) ('1' + kNumMacros) && (key.size() == 2 || key.substr (2) == "name"))
            {
                const int m = key[1] - '1';
                if (key.size() > 2) { p.macroName[m] = normalise (val); continue; }
                size_t q = 0;
                bool ok = true;
                while (q < val.size() && ok)
                {
                    size_t e = val.find (',', q);
                    if (e == std::string::npos) e = val.size();
                    const std::string t = val.substr (q, e - q);
                    q = e + 1;
                    const size_t colon = t.find (':');
                    const int pos = colon == std::string::npos ? -1 : mapPosition (t.substr (0, colon));
                    char* end = nullptr;
                    const double amt = colon == std::string::npos ? 0.0 : std::strtod (t.c_str() + colon + 1, &end);
                    if (pos < 0 || end == nullptr || *end != 0 || slot >= kNumMatrixSlots || amt < -1.0 || amt > 1.0)
                    {
                        errors().push_back (p.category + "/" + p.name + ": cannot connect macro to '" + t + "'");
                        ok = false;
                        break;
                    }
                    p.values.push_back ({ MX1_SRC + slot * 3,     (float) (m + 1) });
                    p.values.push_back ({ MX1_SRC + slot * 3 + 1, (float) (pos + 1) });
                    p.values.push_back ({ MX1_SRC + slot * 3 + 2, (float) amt });
                    ++slot;
                }
                continue;
            }
#if ACID_HEARTBREAK
            if (key.size() == 2 && key[0] == 'd' && key[1] >= '1' && key[1] <= '8')
            {
                p.lane[key[1] - '1'] = val;
                p.hasDrums = true;
                continue;
            }
            if (key.size() == 7 && key.compare (0, 3, "pad") == 0 && key.compare (4, 3, "smp") == 0 && key[3] >= '1' && key[3] <= '8')
            {
                float sv = -1.0f;
                const std::string want = normalise (val);
                for (int k = 0; k < kNumDrumSamples; ++k)           // names first: "909" is a sound, not a number
                    if (normalise (drumSampleName (k)) == want) { sv = (float) k; break; }
                if (sv < 0.0f && want == "USER") sv = (float) kUserSample;
                if (sv < 0.0f)
                {
                    errors().push_back (p.category + "/" + p.name + ": no drum sound called '" + val + "'");
                    continue;
                }
                p.values.push_back ({ PAD1_SMP + (key[3] - '1') * kPadStride, sv });
                continue;
            }
#endif

            const int idx = eq == std::string::npos ? -1 : findParam (key);
            float v = 0.0f;
            if (idx < 0 || ! parseValue (kSpecs[idx], tok.substr (eq + 1), v))
            {
                errors().push_back (p.category + "/" + p.name + ": cannot read '" + tok + "'");
                continue;
            }
            const auto& sp = kSpecs[idx];
            if (v < sp.min || v > sp.max)
                errors().push_back (p.category + "/" + p.name + ": " + tok + " is outside " + std::to_string (sp.min) + ".." + std::to_string (sp.max));
            p.values.push_back ({ idx, v < sp.min ? sp.min : (v > sp.max ? sp.max : v) });
        }
        return p;
    }
}

inline const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> presets = []
    {
        std::vector<Preset> v;
        for (const char* l : presetdata::lines()) v.push_back (presetdata::parse (l));
        return v;
    }();
    return presets;
}

// category names in the order they first appear
inline const std::vector<std::string>& presetCategories()
{
    static const std::vector<std::string> cats = []
    {
        std::vector<std::string> c;
        for (const auto& p : factoryPresets())
        {
            bool known = false;
            for (const auto& x : c) if (x == p.category) known = true;
            if (! known) c.push_back (p.category);
        }
        return c;
    }();
    return cats;
}

// defaults first, then the preset's own values
inline void presetToValues (const Preset& p, float* values)
{
    for (int i = 0; i < P_COUNT; ++i) values[i] = kSpecs[i].def;
    for (const auto& v : p.values) values[v.idx] = v.value;
}
