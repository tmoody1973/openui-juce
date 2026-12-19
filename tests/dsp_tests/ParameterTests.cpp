#include <dsp_core/dsp_core.h>

#include <cmath>
#include <regex>
#include <set>

namespace
{
    // One row of the spec's tables (docs/dsp-spec.md 3.1-3.5 and 2.4): ID template, min, max, default.
    // {n} is a pad / fx number, {d} a synth number, {o} an oscillator number.
    struct SpecRow { const char* idTemplate; double lo, hi, def; };

    constexpr SpecRow padRows[] = {
        { "pad{n}_level", -60, 6, 0 },        { "pad{n}_pan", -1, 1, 0 },
        { "pad{n}_pitch", -24, 24, 0 },       { "pad{n}_start", 0, 100, 0 },
        { "pad{n}_attack", 0, 1000, 0 },      { "pad{n}_decay", 10, 10000, 10000 },
        { "pad{n}_cutoff", 20, 20000, 20000 }, { "pad{n}_resonance", 0, 1, 0 },
        { "pad{n}_mute", 0, 1, 0 } };

    constexpr SpecRow synthRows[] = {
        { "synth{d}_osc{o}_wave", 0, 2, 0 },     { "synth{d}_osc{o}_octave", -2, 2, 0 },
        { "synth{d}_osc{o}_detune", -50, 50, 0 }, { "synth{d}_osc1_level", -60, 0, 0 },
        { "synth{d}_osc2_level", -60, 0, -60 },  { "synth{d}_attack", 1, 10000, 5 },
        { "synth{d}_decay", 1, 10000, 200 },     { "synth{d}_sustain", 0, 1, 0.7 },
        { "synth{d}_release", 1, 10000, 200 },   { "synth{d}_cutoff", 20, 20000, 20000 },
        { "synth{d}_resonance", 0, 1, 0 },       { "synth{d}_filter", 0, 2, 0 },
        { "synth{d}_level", -60, 6, 0 } };

    constexpr SpecRow fxRows[] = {
        { "fx{n}_type", 0, 63, 0 }, { "fx{n}_mix", 0, 100, 100 }, { "fx{n}_bypass", 0, 1, 0 },
        { "fx{n}_input", 0, 16, 0 } };

    constexpr SpecRow globalRows[] = {
        { "pads_level", -60, 6, 0 }, { "pads_lofi", 0, 1, 0 }, { "pads_cap", 0, 1, 0 },
        { "seq_tempo", 40, 240, 92 }, { "seq_swing", 50, 75, 50 }, { "seq_length", 1, 64, 16 },
        { "seq_repeat", 0, 6, 0 }, { "seq_play", 0, 1, 0 },
        { "master_volume", -60, 6, 0 }, { "master_limiter", 0, 1, 1 },
        { "pads_bypass", 0, 1, 0 } };

    // fx p-values are normalised 0..1; defaults are the EQ row's, normalised (design 7).
    const double fxPDefaults[6] = { 0.5, std::log (6.0) / std::log (25.0), 0.5,
                                    std::log (5.0) / std::log (40.0), 0.5, std::log (4.0) / std::log (9.0) };

    juce::String expand (const char* idTemplate, int n, int d, int o)
    {
        return juce::String (idTemplate).replace ("{n}", juce::String (n))
                                        .replace ("{d}", juce::String (d))
                                        .replace ("{o}", juce::String (o));
    }

    struct ExpectedParam { juce::String id; double lo, hi, def; };

    std::vector<ExpectedParam> expectedParameters()
    {
        std::vector<ExpectedParam> out;

        for (int n = 1; n <= 16; ++n)
            for (auto& r : padRows)
                out.push_back ({ expand (r.idTemplate, n, 0, 0), r.lo, r.hi, r.def });

        for (int d = 1; d <= 3; ++d)
            for (auto& r : synthRows)
            {
                const bool perOsc = juce::String (r.idTemplate).contains ("{o}");

                for (int o = 1; o <= (perOsc ? 2 : 1); ++o)
                    out.push_back ({ expand (r.idTemplate, 0, d, o), r.lo, r.hi, r.def });
            }

        for (int n = 1; n <= 8; ++n)
        {
            for (auto& r : fxRows)
                out.push_back ({ expand (r.idTemplate, n, 0, 0), r.lo, r.hi, r.def });

            for (int p = 1; p <= 6; ++p)
                out.push_back ({ "fx" + juce::String (n) + "_p" + juce::String (p), 0, 1, fxPDefaults[p - 1] });
        }

        for (auto& r : globalRows)
            out.push_back ({ r.idTemplate, r.lo, r.hi, r.def });

        // Rack (2.4): order pads 1, synth1-3 2-4, fx1-8 5-12; bypass off.
        out.push_back ({ "pads_position", 1, 12, 1 });

        for (int d = 1; d <= 3; ++d)
        {
            out.push_back ({ "synth" + juce::String (d) + "_position", 1, 12, (double) (1 + d) });
            out.push_back ({ "synth" + juce::String (d) + "_bypass", 0, 1, 0 });
        }

        for (int n = 1; n <= 8; ++n)
            out.push_back ({ "fx" + juce::String (n) + "_position", 1, 12, (double) (4 + n) });

        return out;
    }
}

class ParameterTests final : public juce::UnitTest
{
public:
    ParameterTests() : juce::UnitTest ("Parameters", "dsp") {}

    void runTest() override
    {
        std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;
        const auto refs = dspcore::addParameters (params);

        testCounts (params);
        testIds (params);
        testRangesAndDefaults (params);
        testDefaultsSurviveTheRoundTrip (params);
        testSkew (params);
        testFxType (params);
        testFxInput (params);
        testRefs (refs);
    }

private:
    using Params = std::vector<std::unique_ptr<juce::RangedAudioParameter>>;

    static juce::RangedAudioParameter* find (const Params& params, const juce::String& id)
    {
        for (auto& p : params)
            if (p->getParameterID() == id)
                return p.get();

        return nullptr;
    }

    void testCounts (const Params& params)
    {
        beginTest ("counts");
        expectEquals ((int) params.size(), 298);

        // Order: pads 147, synths 48, fx 80, seq 5, master 2, rack 16.
        const int sizes[] = { 147, 48, 80, 5, 2, 16 };
        const char* const firsts[] = { "pad1_level", "synth1_osc1_wave", "fx1_type", "seq_tempo", "master_volume", "pads_position" };
        size_t at = 0;

        for (int g = 0; g < 6; ++g)
        {
            expect (at < params.size() && params[at]->getParameterID() == firsts[g], juce::String ("group ") + juce::String (g) + " starts at " + firsts[g]);
            at += (size_t) sizes[g];
        }

        expectEquals ((int) at, 298);
    }

    void testIds (const Params& params)
    {
        beginTest ("idsUniqueAndWellFormed");
        const std::regex shape (R"(^(pad([1-9]|1[0-6])_|pads_|synth[1-3]_(osc[12]_)?|fx[1-8]_|seq_|master_|(pads|synth[1-3]|fx[1-8])_position$))");
        std::set<juce::String> seen;

        for (auto& p : params)
        {
            const auto id = p->getParameterID();
            expect (seen.insert (id).second, "duplicate ID " + id);
            expect (std::regex_search (id.toStdString(), shape), "malformed ID " + id);
        }
    }

    void testRangesAndDefaults (const Params& params)
    {
        beginTest ("rangesAndDefaultsMatchSpec");
        const auto expected = expectedParameters();
        expectEquals ((int) expected.size(), 298);   // the table covers every parameter exactly once

        for (auto& e : expected)
        {
            auto* p = find (params, e.id);

            if (p == nullptr) { expect (false, "missing " + e.id); continue; }

            const auto& range = p->getNormalisableRange();
            const double tol = juce::jmax (1e-3, std::abs (e.hi) * 1e-6);
            expect (std::abs (range.start - e.lo) <= tol, e.id + " min " + juce::String (range.start));
            expect (std::abs (range.end - e.hi) <= tol, e.id + " max " + juce::String (range.end));

            // fx p-values are 0..1 themselves, so compare them directly and tightly.
            const bool isFxP = std::regex_match (e.id.toStdString(), std::regex ("fx[1-8]_p[1-6]"));
            const double def = isFxP ? (double) p->getDefaultValue() : (double) range.convertFrom0to1 (p->getDefaultValue());
            expect (std::abs (def - e.def) <= (isFxP ? 1e-6 : tol),
                    e.id + " default " + juce::String (def) + " expected " + juce::String (e.def));
        }
    }

    // A host or a saved state restores a value through the parameter's convertTo0to1 / convertFrom0to1 (APVTS does;
    // they snap to legal values, juce_RangedAudioParameter.cpp:48-58), so a default
    // that is not a fixed point of that trip comes back a few ULP off (synth attack 5 -> 4.99999809) and a restored
    // engine drifts from the one that was saved (R2).
    void testDefaultsSurviveTheRoundTrip (const Params& params)
    {
        beginTest ("defaultsSurviveTheRoundTrip");
        int checked = 0, off = 0;

        for (auto& p : params)
            if (auto* f = dynamic_cast<juce::AudioParameterFloat*> (p.get()))
            {
                const float v = f->get();
                const float back = f->convertFrom0to1 (f->convertTo0to1 (v));
                ++checked;

                if (! juce::exactlyEqual (back, v))
                {
                    ++off;
                    expect (false, f->getParameterID() + " default " + juce::String (v, 9) + " comes back " + juce::String (back, 9));
                }
            }

        logMessage ("float parameters checked " + juce::String (checked) + ", off after the round trip " + juce::String (off));

        auto* volume = dynamic_cast<juce::AudioParameterFloat*> (find (params, "master_volume"));
        expect (volume != nullptr && juce::exactlyEqual (volume->get(), 0.0f), "a 0 dB default stays exactly 0 dB (unity)");
    }

    void testSkew (const Params& params)
    {
        beginTest ("skewMidPoints");
        const struct { const char* id; double mid; } mids[] = {
            { "pad1_attack", 50 }, { "pad1_decay", 500 }, { "pad1_cutoff", 1000 },
            { "synth1_cutoff", 1000 }, { "synth1_attack", 200 }, { "synth1_decay", 200 }, { "synth1_release", 200 } };

        for (auto& m : mids)
        {
            auto* p = find (params, m.id);
            expect (p != nullptr, m.id);

            if (p != nullptr)
                expectWithinAbsoluteError ((double) p->getNormalisableRange().convertFrom0to1 (0.5f), m.mid, 1e-3);
        }

        // Linear parameters have no skew.
        for (auto* id : { "pad1_resonance", "pad1_level", "synth1_osc1_level", "master_volume" })
        {
            auto* p = find (params, id);
            expect (p != nullptr, id);

            if (p != nullptr)
            {
                const auto& r = p->getNormalisableRange();
                expectWithinAbsoluteError ((double) r.convertFrom0to1 (0.5f), 0.5 * (r.start + r.end), 1e-4);
            }
        }
    }

    void testFxType (const Params& params)
    {
        beginTest ("fxTypeIsInteger0To63");
        auto* type = dynamic_cast<juce::AudioParameterInt*> (find (params, "fx1_type"));
        expect (type != nullptr, "fx1_type is an AudioParameterInt");

        if (type == nullptr)
            return;

        const juce::RangedAudioParameter& base = *type;   // getText is public on the base
        expectEquals (type->getRange().getStart(), 0);
        expectEquals (type->getRange().getEnd(), 63);
        expectWithinAbsoluteError (type->convertTo0to1 (7.0f), 7.0f / 63.0f, 1e-6f);
        expectEquals (base.getText (type->convertTo0to1 (3.0f), 32), juce::String ("Reverb"));
        expectEquals (base.getText (type->convertTo0to1 (9.0f), 32), juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x93")));
    }

    void testFxInput (const Params& params)
    {
        beginTest ("fxInputChoices");
        auto* input = dynamic_cast<juce::AudioParameterChoice*> (find (params, "fx1_input"));
        expect (input != nullptr, "fx1_input is an AudioParameterChoice");

        if (input == nullptr)
            return;

        expectEquals (input->choices.size(), 17);
        expectEquals (input->choices[0], juce::String ("Auto"));
        expectEquals (input->choices[16], juce::String ("Input"));
        expectEquals (input->getIndex(), 0);
    }

    void testRefs (const dspcore::ParamRefs& refs)
    {
        beginTest ("typedRefsPointAtTheNamedParameter");
        expectEquals (refs.pad[2].cutoff->getParameterID(), juce::String ("pad3_cutoff"));
        expectEquals (refs.synth[0].osc[1].detune->getParameterID(), juce::String ("synth1_osc2_detune"));
        expectEquals (refs.fx[4].p[0]->getParameterID(), juce::String ("fx5_p1"));
        expectEquals (refs.fx[7].type->getParameterID(), juce::String ("fx8_type"));
        expectEquals (refs.seq.length->getParameterID(), juce::String ("seq_length"));
        expectEquals (refs.master.limiter->getParameterID(), juce::String ("master_limiter"));
        expectEquals (refs.pads.lofi->getParameterID(), juce::String ("pads_lofi"));
        expectEquals (refs.rack.synthPosition[2]->getParameterID(), juce::String ("synth3_position"));
        expectEquals (refs.rack.fxPosition[7]->getParameterID(), juce::String ("fx8_position"));
        expectEquals (refs.rack.padsBypass->getParameterID(), juce::String ("pads_bypass"));
    }
};

static ParameterTests parameterTests;
