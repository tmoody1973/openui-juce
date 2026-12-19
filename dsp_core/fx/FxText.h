#pragma once

namespace dspcore
{
    /** How fx{n}_p1-p6 read for each kind (spec 3.3.1-3.3.8, decision 024): each setting's name, and its 0..1 value as text in
        the kind's unit, mapped through the same curve the engine uses (FxMapping.h), so the text always matches the sound.
        A setting the kind does not use reads as the spec's en dash. Any thread: no state, no allocation beyond the text. */

    /** How many settings kind `type` uses; they are always p1 up to that. 0 for a value with no kind. */
    int fxUsedSettings (int type) noexcept;

    /** The name of setting `p` (0-5) of kind `type` ("Low gain", "Attack"); empty when the kind does not use it. */
    juce::String fxSettingName (int type, int p);

    /** Setting `p` (0-5) of kind `type` at `value` (0..1) as text: "+2.0 dB", "1.2 kHz", "40 ms", "4.0:1", "1/8", "On", "0.50";
        the en dash when unused. */
    juce::String fxSettingText (int type, int p, float value);

    /** The inverse of fxSettingText: the 0..1 value that reads as `text` (clamped to the range); 0 when unused. */
    float fxSettingValue (int type, int p, const juce::String& text);
}
