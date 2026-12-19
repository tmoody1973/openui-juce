namespace dspcore
{
namespace
{
    using ParamVector = std::vector<std::unique_ptr<juce::RangedAudioParameter>>;

    constexpr int paramVersion = 1;   // AU needs a non-zero version hint; bump when an ID changes meaning

    // "Mid X" in the spec: the value at normalised 0.5.
    juce::NormalisableRange<float> paramRange (float lo, float hi, float mid = -1.0f)
    {
        juce::NormalisableRange<float> range (lo, hi);

        if (mid >= 0.0f)
            range.setSkewForCentre (mid);

        return range;
    }

    template <typename T, typename... Args>
    T* paramAdd (ParamVector& out, Args&&... args)
    {
        auto p = std::make_unique<T> (std::forward<Args> (args)...);
        auto* raw = p.get();
        out.push_back (std::move (p));
        return raw;
    }

    juce::AudioParameterFloat* paramFloat (ParamVector& out, const juce::String& id, const juce::String& name,
                                           juce::NormalisableRange<float> range, float def, const juce::String& unit,
                                           juce::AudioParameterFloatAttributes attributes = {})
    {
        // A restore goes through the parameter's convertTo0to1 / convertFrom0to1, which snap to legal values (APVTS,
        // hosts; juce_RangedAudioParameter.cpp:48-58), so the default must be a fixed point of that trip or a
        // restored engine starts a few ULP away from the saved one (synth attack 5 -> 4.99999809).
        const auto trip = [&range] (float v)
        {
            return range.snapToLegalValue (range.convertFrom0to1 (range.convertTo0to1 (range.snapToLegalValue (v))));
        };

        for (int i = 0; i < 4 && ! juce::exactlyEqual (trip (def), def); ++i)
            def = trip (def);

        return paramAdd<juce::AudioParameterFloat> (out, juce::ParameterID (id, paramVersion), name, range, def,
                                                    attributes.withLabel (unit));
    }

    juce::AudioParameterInt* paramInt (ParamVector& out, const juce::String& id, const juce::String& name,
                                       int lo, int hi, int def, const juce::String& unit,
                                       std::function<juce::String (int, int)> text = nullptr)
    {
        auto attributes = juce::AudioParameterIntAttributes().withLabel (unit);

        if (text != nullptr)
            attributes = attributes.withStringFromValueFunction (std::move (text));

        return paramAdd<juce::AudioParameterInt> (out, juce::ParameterID (id, paramVersion), name, lo, hi, def, attributes);
    }

    juce::AudioParameterBool* paramBool (ParamVector& out, const juce::String& id, const juce::String& name, bool def)
    {
        return paramAdd<juce::AudioParameterBool> (out, juce::ParameterID (id, paramVersion), name, def);
    }

    juce::AudioParameterChoice* paramChoice (ParamVector& out, const juce::String& id, const juce::String& name,
                                             const juce::StringArray& choices, int def)
    {
        return paramAdd<juce::AudioParameterChoice> (out, juce::ParameterID (id, paramVersion), name, choices, def);
    }

    // dB parameters are linear in dB (no skew), mapped as NormalisableRange (lo, hi) maps them. Their 0 dB default is
    // not a fixed point of the restore trip (-60..6 gives back +1.8e-6 dB, a gain of 1.0000002), so the range's legal
    // values hold the default itself: a value within a millionth of the span of it is the default, and a restored
    // 0 dB stays unity.
    juce::NormalisableRange<float> dbRange (float lo, float hi, float def)
    {
        const auto near = (hi - lo) * 1.0e-6f;
        return { lo, hi,
                 [] (float s, float e, float n) { return s + (e - s) * n; },
                 [] (float s, float e, float v) { return (v - s) / (e - s); },
                 [def, near] (float s, float e, float v) { return std::abs (v - def) <= near ? def : juce::jlimit (s, e, v); } };
    }

    juce::AudioParameterFloat* paramDb (ParamVector& out, const juce::String& id, const juce::String& name, float lo, float hi, float def)
    {
        return paramFloat (out, id, name, dbRange (lo, hi, def), def, "dB");
    }

    PadRefs paramsPad (ParamVector& out, int n)
    {
        const juce::String prefix = "Pad " + juce::String (n) + " ";
        auto id = [n] (const char* s) { return ids::pad (n, s); };

        PadRefs r {};
        r.level     = paramDb (out, id ("level"), prefix + "Level", -60.0f, 6.0f, 0.0f);
        r.pan       = paramFloat (out, id ("pan"), prefix + "Pan", paramRange (-1.0f, 1.0f), 0.0f, {});
        r.pitch     = paramFloat (out, id ("pitch"), prefix + "Pitch", paramRange (-24.0f, 24.0f), 0.0f, "st");
        r.start     = paramFloat (out, id ("start"), prefix + "Start", paramRange (0.0f, 100.0f), 0.0f, "%");
        r.attack    = paramFloat (out, id ("attack"), prefix + "Attack", paramRange (0.0f, 1000.0f, 50.0f), 0.0f, "ms");
        r.decay     = paramFloat (out, id ("decay"), prefix + "Decay", paramRange (10.0f, 10000.0f, 500.0f), 10000.0f, "ms");
        r.cutoff    = paramFloat (out, id ("cutoff"), prefix + "Cutoff", paramRange (20.0f, 20000.0f, 1000.0f), 20000.0f, "Hz");
        r.resonance = paramFloat (out, id ("resonance"), prefix + "Reso", paramRange (0.0f, 1.0f), 0.0f, {});
        r.mute      = paramBool (out, id ("mute"), prefix + "Mute", false);
        return r;
    }

    PadsRefs paramsPadsGlobal (ParamVector& out)
    {
        return { paramDb (out, "pads_level", "Pads Level", -60.0f, 6.0f, 0.0f),
                 paramBool (out, "pads_lofi", "Lo-fi", false),
                 paramBool (out, "pads_cap", "26 s limit", false) };
    }

    OscRefs paramsOsc (ParamVector& out, int d, int o)
    {
        const juce::String prefix = "Synth " + juce::String (d) + " Osc " + juce::String (o) + " ";
        auto id = [d, o] (const char* s) { return ids::synthOsc (d, o, s); };

        OscRefs r {};
        r.wave   = paramChoice (out, id ("wave"), prefix + "Waveform", { "Saw", "Square", "Sine" }, 0);
        r.octave = paramInt (out, id ("octave"), prefix + "Octave", -2, 2, 0, "oct");
        r.detune = paramFloat (out, id ("detune"), prefix + "Detune", paramRange (-50.0f, 50.0f), 0.0f, "ct");
        r.level  = paramDb (out, id ("level"), prefix + "Level", -60.0f, 0.0f, o == 1 ? 0.0f : -60.0f);
        return r;
    }

    SynthRefs paramsSynth (ParamVector& out, int d)
    {
        const juce::String prefix = "Synth " + juce::String (d) + " ";
        auto id = [d] (const char* s) { return ids::synth (d, s); };

        SynthRefs r {};
        r.osc[0]    = paramsOsc (out, d, 1);
        r.osc[1]    = paramsOsc (out, d, 2);
        r.attack    = paramFloat (out, id ("attack"), prefix + "Attack", paramRange (1.0f, 10000.0f, 200.0f), 5.0f, "ms");
        r.decay     = paramFloat (out, id ("decay"), prefix + "Decay", paramRange (1.0f, 10000.0f, 200.0f), 200.0f, "ms");
        r.sustain   = paramFloat (out, id ("sustain"), prefix + "Sustain", paramRange (0.0f, 1.0f), 0.7f, {});
        r.release   = paramFloat (out, id ("release"), prefix + "Release", paramRange (1.0f, 10000.0f, 200.0f), 200.0f, "ms");
        r.cutoff    = paramFloat (out, id ("cutoff"), prefix + "Cutoff", paramRange (20.0f, 20000.0f, 1000.0f), 20000.0f, "Hz");
        r.resonance = paramFloat (out, id ("resonance"), prefix + "Reso", paramRange (0.0f, 1.0f), 0.0f, {});
        r.filter    = paramChoice (out, id ("filter"), prefix + "Filter", { "Low-pass", "Band", "High" }, 0);
        r.level     = paramDb (out, id ("level"), prefix + "Level", -60.0f, 6.0f, 0.0f);
        return r;
    }

    // fx{n}_input choices, fixed for good (design 7).
    juce::StringArray paramFxInputChoices()
    {
        juce::StringArray c { "Auto", "Pads", "Synth 1", "Synth 2", "Synth 3",
                              "Synth 1 pre-filter", "Synth 2 pre-filter", "Synth 3 pre-filter" };

        for (int n = 1; n <= numFx; ++n)
            c.add ("Fx " + juce::String (n));

        c.add ("Input");
        return c;
    }

    // Kind names come from the one table of kinds (FxKind.h); a value with no row shows an en dash.
    juce::String paramFxTypeText (int type, int)
    {
        const auto* row = findKind (type);
        return row != nullptr ? juce::String (row->name) : juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x93"));
    }

    FxRefs paramsFx (ParamVector& out, int n)
    {
        const juce::String prefix = "Fx " + juce::String (n) + " ";
        // The EQ row's defaults, normalised: 0 dB, 120 Hz, 0 dB, 1 kHz, 0 dB, 8 kHz (spec 3.3.1).
        const auto pDefaults = fxDefaultsFor (0)->p;
        FxRefs r {};
        r.type = paramInt (out, ids::fx (n, "type"), prefix + "Type", 0, 63, 0, {}, paramFxTypeText);

        // Decision 024: the text follows the slot's current type (spec 3.3.x units, the engine's curve); the values stay 0..1.
        // A host may ask from any thread: the type is read with one atomic load (AudioParameterInt::get).
        for (int p = 0; p < numFxParams; ++p)
        {
            const auto text = juce::AudioParameterFloatAttributes()
                                  .withStringFromValueFunction ([type = r.type, p] (float v, int length)
                                  {
                                      const auto t = fxSettingText (type->get(), p, v);
                                      return length > 0 ? t.substring (0, length) : t;
                                  })
                                  .withValueFromStringFunction ([type = r.type, p] (const juce::String& t) { return fxSettingValue (type->get(), p, t); });

            r.p[(size_t) p] = paramFloat (out, ids::fx (n, ("p" + juce::String (p + 1)).toRawUTF8()),
                                          prefix + "P" + juce::String (p + 1), paramRange (0.0f, 1.0f), pDefaults[(size_t) p], {}, text);
        }

        r.mix    = paramFloat (out, ids::fx (n, "mix"), prefix + "Mix", paramRange (0.0f, 100.0f), 100.0f, "%");
        r.bypass = paramBool (out, ids::fx (n, "bypass"), prefix + "Bypass", false);
        r.input  = paramChoice (out, ids::fx (n, "input"), prefix + "Input", paramFxInputChoices(), 0);
        return r;
    }

    SeqRefs paramsSeq (ParamVector& out)
    {
        SeqRefs r {};
        r.tempo  = paramFloat (out, "seq_tempo", "Tempo", paramRange (40.0f, 240.0f), 92.0f, "BPM");
        r.swing  = paramFloat (out, "seq_swing", "Swing", paramRange (50.0f, 75.0f), 50.0f, "%");
        r.length = paramInt (out, "seq_length", "Length", 1, 64, 16, "steps");
        r.repeat = paramChoice (out, "seq_repeat", "Repeat", { "Off", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" }, 0);
        r.play   = paramBool (out, "seq_play", "Play", false);
        return r;
    }

    MasterRefs paramsMaster (ParamVector& out)
    {
        return { paramDb (out, "master_volume", "Master Volume", -60.0f, 6.0f, 0.0f),
                 paramBool (out, "master_limiter", "Limiter", true) };
    }

    // Default order: pads 1, synth 1-3 at 2-4, fx 1-8 at 5-12 (design 7).
    RackRefs paramsRack (ParamVector& out)
    {
        RackRefs r {};
        r.padsPosition = paramInt (out, "pads_position", "Pads Position", 1, 12, 1, {});

        for (int d = 1; d <= numSynths; ++d)
            r.synthPosition[(size_t) (d - 1)] = paramInt (out, ids::synth (d, "position"), "Synth " + juce::String (d) + " Position", 1, 12, 1 + d, {});

        for (int n = 1; n <= numFx; ++n)
            r.fxPosition[(size_t) (n - 1)] = paramInt (out, ids::fx (n, "position"), "Fx " + juce::String (n) + " Position", 1, 12, 4 + n, {});

        r.padsBypass = paramBool (out, "pads_bypass", "Pads Bypass", false);

        for (int d = 1; d <= numSynths; ++d)
            r.synthBypass[(size_t) (d - 1)] = paramBool (out, ids::synth (d, "bypass"), "Synth " + juce::String (d) + " Bypass", false);

        return r;
    }
}

ParamRefs addParameters (std::vector<std::unique_ptr<juce::RangedAudioParameter>>& out)
{
    ParamRefs refs {};

    for (int n = 1; n <= numPads; ++n)
        refs.pad[(size_t) (n - 1)] = paramsPad (out, n);

    refs.pads = paramsPadsGlobal (out);

    for (int d = 1; d <= numSynths; ++d)
        refs.synth[(size_t) (d - 1)] = paramsSynth (out, d);

    for (int n = 1; n <= numFx; ++n)
        refs.fx[(size_t) (n - 1)] = paramsFx (out, n);

    refs.seq = paramsSeq (out);
    refs.master = paramsMaster (out);
    refs.rack = paramsRack (out);
    return refs;
}
}
