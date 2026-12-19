#pragma once

namespace dspcore
{
    /** `fx{n}_type` runs 0 to 63 (spec amendment 1). Only the kinds in the table have a name. */
    inline constexpr int numFxTypes = 64;

    /** One row per kind: its stored value, display name, engine factory and default mix (%).
        `make` is null until the engine exists; a null `make` behaves exactly like a value with no row
        (pass-through, latency 0). This table is the only list of kind names (decision 013). */
    struct FxKindRow
    {
        int value;
        const char* name;
        std::unique_ptr<FxEngine> (*make)();
        float defaultMix;
        bool levelDependent = false;   // compressor, drive, limiter: a type fade fades its output, not its input (spec 4)
    };

    /** The factory a row points at. */
    template <typename Engine>
    std::unique_ptr<FxEngine> makeFxEngine() { return std::make_unique<Engine>(); }

    /** Rows 0-7, spec 3.3. Default mix per spec: EQ 100 (3.3.1), Compressor 100 (3.3.2), Delay 30 (3.3.3),
        Reverb 25 (3.3.4), Chorus 50 (3.3.5), Phaser 50 (3.3.6), Drive 100 (3.3.7), Limiter 100 (3.3.8).
        Values 8-63 have no row. */
    inline constexpr std::array<FxKindRow, 8> fxKindTable {{
        { 0, "EQ",         makeFxEngine<EqEngine>,         100.0f },
        { 1, "Compressor", makeFxEngine<CompressorEngine>, 100.0f, true },
        { 2, "Delay",      makeFxEngine<DelayEngine>,       30.0f },
        { 3, "Reverb",     makeFxEngine<ReverbEngine>,      25.0f },
        { 4, "Chorus",     makeFxEngine<ChorusEngine>,      50.0f },
        { 5, "Phaser",     makeFxEngine<PhaserEngine>,      50.0f },
        { 6, "Drive",      makeFxEngine<DriveEngine>,      100.0f, true },
        { 7, "Limiter",    makeFxEngine<LimiterEngine>,    100.0f, true }
    }};

    /** The row for `value` in `table`, or nullptr. */
    inline const FxKindRow* findKindIn (std::span<const FxKindRow> table, int value) noexcept
    {
        for (const auto& row : table)
            if (row.value == value)
                return &row;

        return nullptr;
    }

    inline const FxKindRow* findKind (int value) noexcept { return findKindIn (fxKindTable, value); }
}
