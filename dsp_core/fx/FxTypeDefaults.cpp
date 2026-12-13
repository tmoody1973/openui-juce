namespace dspcore
{
    namespace
    {
        /** p on a "log" curve (fxmap::logarithmic) that gives `value`. */
        float fxDefaultLog (double value, double lo, double hi) { return (float) (std::log (value / lo) / std::log (hi / lo)); }

        /** p on a linear curve that gives `value`. */
        float fxDefaultLin (double value, double lo, double hi) { return (float) ((value - lo) / (hi - lo)); }
    }

    // The "Default" columns of spec 3.3.1-3.3.8, through each p's curve. Unused p-values are 0.
    std::optional<FxDefaults> fxDefaultsFor (int type)
    {
        const auto* row = findKind (type);

        if (row == nullptr)
            return std::nullopt;

        FxDefaults d;
        d.mix = row->defaultMix;
        auto& p = d.p;

        switch (type)
        {
            case 0:  p = { 0.5f, fxDefaultLog (120, 20, 500), 0.5f, fxDefaultLog (1000, 200, 8000), 0.5f, fxDefaultLog (8000, 2000, 18000) }; break;
            case 1:  p = { fxDefaultLin (-18, -60, 0), 0.5f, fxDefaultLog (10, 0.1, 100), fxDefaultLog (100, 10, 1000), 0.0f, 0.0f }; break;   // ratio 4 = mid
            case 2:  p = { fxDefaultLog (375, 1, 2000), fxDefaultLin (35, 0, 95), fxDefaultLog (8000, 1000, 20000), 0.5f, 0.0f, 0.0f }; break; // sync 1/8 = step 2
            case 3:  p = { 0.5f, 0.5f, 1.0f, 0.0f, 0.0f, 0.0f }; break;
            case 4:  p = { fxDefaultLog (1, 0.01, 10), 0.25f, fxDefaultLin (7, 1, 30), fxDefaultLin (0, -0.95, 0.95), 0.0f, 0.0f }; break;
            case 5:  p = { fxDefaultLog (0.5, 0.01, 10), 0.5f, fxDefaultLog (1000, 100, 5000), fxDefaultLin (0.3, -0.95, 0.95), 0.0f, 0.0f }; break;
            case 6:  p = { fxDefaultLin (12, 0, 36), fxDefaultLog (12000, 1000, 20000), fxDefaultLin (-6, -24, 6), 0.0f, 0.0f, 0.0f }; break;
            case 7:  p = { fxDefaultLin (-6, -24, 0), fxDefaultLog (100, 1, 1000), 0.0f, 0.0f, 0.0f, 0.0f }; break;
            default: break;   // a kind with a row but no column of defaults: all p = 0
        }

        return d;
    }

    /** A gesture only for a parameter a processor owns (an unowned one asserts,
        juce_AudioProcessorParameter.cpp:65-68). */
    static void fxDefaultSet (juce::RangedAudioParameter* p, float normalised)
    {
        const auto owned = p->getParameterIndex() >= 0;

        if (owned) p->beginChangeGesture();
        p->setValueNotifyingHost (normalised);
        if (owned) p->endChangeGesture();
    }

    bool setFxTypeWithDefaults (const FxRefs& fx, int type)
    {
        const auto d = fxDefaultsFor (type);

        if (! d.has_value())
            return false;

        fxDefaultSet (fx.type, fx.type->convertTo0to1 ((float) type));

        for (int i = 0; i < numFxParams; ++i)
            fxDefaultSet (fx.p[(size_t) i], d->p[(size_t) i]);

        fxDefaultSet (fx.mix, fx.mix->convertTo0to1 (d->mix));
        return true;
    }
}
