#pragma once

namespace dspcore
{
    /** A kind's defaults, normalised as the parameters hold them (spec 3.3.1-3.3.8 "Default" columns and
        "Mix default"). Unused p-values are 0. */
    struct FxDefaults
    {
        std::array<float, numFxParams> p {};
        float mix = 100.0f;
    };

    /** The defaults of kind `type`, or nullopt for a value with no kind. */
    std::optional<FxDefaults> fxDefaultsFor (int type);

    /** Message thread. Sets the slot's type and that kind's p1-p6 and mix defaults (spec 3.3 parameter table:
        "per type"), each with a change gesture. False, and nothing changed, for a type with no kind. The type
        parameter changing alone never brings defaults (controller ruling: the host's automation is the
        authority over automated values). */
    bool setFxTypeWithDefaults (const FxRefs& fx, int type);
}
