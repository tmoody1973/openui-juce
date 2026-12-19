namespace dspcore
{
    namespace
    {
        enum class FxCurve { linear, log, mid, steps, toggle };
        enum class FxUnit { db, hz, ms, percent, ratio, plain, sync, onOff };

        struct FxSetting
        {
            const char* name = nullptr;   // null: unused
            FxCurve curve = FxCurve::linear;
            float lo = 0.0f, hi = 1.0f, mid = 0.0f;
            FxUnit unit = FxUnit::plain;
        };

        using C = FxCurve;
        using U = FxUnit;

        // Spec 3.3.1-3.3.8, the same ranges and curves the engines map p1-p6 with (EqEngine.cpp, CompressorEngine.h,
        // DelayEngine.cpp, ReverbEngine.h, ChorusEngine.h, PhaserEngine.h, DriveEngine.cpp, LimiterEngine.h). Rows by kind value.
        const std::array<std::array<FxSetting, numFxParams>, 8> fxSettings {{
            {{ { "Low gain", C::linear, -18, 18, 0, U::db }, { "Low freq", C::log, 20, 500, 0, U::hz },
               { "Mid gain", C::linear, -18, 18, 0, U::db }, { "Mid freq", C::log, 200, 8000, 0, U::hz },
               { "High gain", C::linear, -18, 18, 0, U::db }, { "High freq", C::log, 2000, 18000, 0, U::hz } }},
            {{ { "Threshold", C::linear, -60, 0, 0, U::db }, { "Ratio", C::mid, 1, 20, 4, U::ratio },
               { "Attack", C::log, 0.1f, 100, 0, U::ms }, { "Release", C::log, 10, 1000, 0, U::ms },
               { "Make-up", C::linear, 0, 24, 0, U::db }, {} }},
            {{ { "Time", C::log, 1, 2000, 0, U::ms }, { "Feedback", C::linear, 0, 95, 0, U::percent },
               { "Damping", C::log, 1000, 20000, 0, U::hz }, { "Sync", C::steps, 0, 4, 0, U::sync },
               { "Ping-pong", C::toggle, 0, 1, 0, U::onOff }, {} }},
            {{ { "Room size", C::linear, 0, 1, 0, U::plain }, { "Damping", C::linear, 0, 1, 0, U::plain },
               { "Width", C::linear, 0, 1, 0, U::plain }, { "Freeze", C::toggle, 0, 1, 0, U::onOff }, {}, {} }},
            {{ { "Rate", C::log, 0.01f, 10, 0, U::hz }, { "Depth", C::linear, 0, 1, 0, U::plain },
               { "Centre delay", C::linear, 1, 30, 0, U::ms }, { "Feedback", C::linear, -0.95f, 0.95f, 0, U::plain }, {}, {} }},
            {{ { "Rate", C::log, 0.01f, 10, 0, U::hz }, { "Depth", C::linear, 0, 1, 0, U::plain },
               { "Centre frequency", C::log, 100, 5000, 0, U::hz }, { "Feedback", C::linear, -0.95f, 0.95f, 0, U::plain }, {}, {} }},
            {{ { "Drive", C::linear, 0, 36, 0, U::db }, { "Tone", C::log, 1000, 20000, 0, U::hz },
               { "Output trim", C::linear, -24, 6, 0, U::db }, {}, {}, {} }},
            {{ { "Threshold", C::linear, -24, 0, 0, U::db }, { "Release", C::log, 1, 1000, 0, U::ms }, {}, {}, {}, {} }}
        }};

        const juce::StringArray fxSyncSteps { "Free", "1/16", "1/8", "Dotted 1/8", "1/4" };   // spec 3.3.3, fxmap::steps5's order

        const FxSetting* fxSettingOf (int type, int p) noexcept
        {
            if (findKind (type) == nullptr || type < 0 || type >= (int) fxSettings.size() || p < 0 || p >= numFxParams)
                return nullptr;

            const auto& s = fxSettings[(size_t) type][(size_t) p];
            return s.name != nullptr ? &s : nullptr;
        }

        /** The unit value at 0..1 `v`: the engines' own curves. */
        double fxUnitValue (const FxSetting& s, float v)
        {
            switch (s.curve)
            {
                case C::log:    return fxmap::logarithmic (v, s.lo, s.hi);
                case C::mid:    return fxmap::skewedMid (v, s.lo, s.hi, s.mid);
                case C::steps:  return fxmap::steps5 (v);
                case C::toggle: return v >= 0.5f ? 1.0 : 0.0;
                case C::linear: break;
            }

            return fxmap::linear (v, s.lo, s.hi);
        }

        /** The 0..1 value of unit value `x`, the inverse of fxUnitValue, clamped. */
        float fxNormalised (const FxSetting& s, double x)
        {
            double v = 0.0;

            switch (s.curve)
            {
                case C::log:    v = std::log (x / s.lo) / std::log ((double) s.hi / s.lo); break;
                case C::mid:    v = std::pow ((x - s.lo) / (s.hi - s.lo), std::log (0.5) / std::log (((double) s.mid - s.lo) / (s.hi - s.lo))); break;
                case C::steps:  v = x / 4.0; break;
                case C::toggle: v = x >= 0.5 ? 1.0 : 0.0; break;
                case C::linear: v = (x - s.lo) / (s.hi - s.lo); break;
            }

            return std::isfinite (v) ? (float) juce::jlimit (0.0, 1.0, v) : 0.0f;
        }

        juce::String fxWhole (double x)  { return juce::String (std::llround (x)); }
    }

    int fxUsedSettings (int type) noexcept
    {
        int used = 0;

        while (used < numFxParams && fxSettingOf (type, used) != nullptr)
            ++used;

        return used;
    }

    juce::String fxSettingName (int type, int p)
    {
        const auto* s = fxSettingOf (type, p);
        return s != nullptr ? juce::String (s->name) : juce::String();
    }

    juce::String fxSettingText (int type, int p, float value)
    {
        const auto* s = fxSettingOf (type, p);

        if (s == nullptr)
            return juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x93"));   // spec 3.3: "the display shows '–'"

        const auto x = fxUnitValue (*s, value);

        switch (s->unit)
        {
            case U::db:
            {
                const auto tenths = std::round (x * 10.0) / 10.0;
                return juce::exactlyEqual (tenths, 0.0) ? juce::String ("0 dB") : (tenths > 0.0 ? "+" : "") + juce::String (tenths, 1) + " dB";
            }
            case U::hz:
            {
                if (std::llround (x) >= 1000)
                    return juce::String (x / 1000.0, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " kHz";

                return (x < 10.0 ? juce::String (x, 2) : fxWhole (x)) + " Hz";
            }
            case U::ms:      return (x < 10.0 ? juce::String (x, 1) : fxWhole (x)) + " ms";
            case U::percent: return fxWhole (x) + "%";
            case U::ratio:   return juce::String (x, 1) + ":1";
            case U::sync:    return fxSyncSteps[(int) x];
            case U::onOff:   return x >= 0.5 ? "On" : "Off";
            case U::plain:   break;
        }

        const auto text = juce::String (x, 2);
        return text == "-0.00" ? juce::String ("0.00") : text;
    }

    float fxSettingValue (int type, int p, const juce::String& text)
    {
        const auto* s = fxSettingOf (type, p);

        if (s == nullptr)
            return 0.0f;

        const auto t = text.trim();

        if (s->unit == U::sync)
            return fxNormalised (*s, juce::jmax (0, fxSyncSteps.indexOf (t, true)));

        if (s->unit == U::onOff)
            return t.equalsIgnoreCase ("On") ? 1.0f : 0.0f;

        return fxNormalised (*s, t.getDoubleValue() * (t.containsIgnoreCase ("kHz") ? 1000.0 : 1.0));
    }
}
