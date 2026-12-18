#pragma once

#include <openui_juce/openui_juce.h>

namespace openui::audio
{
    /** `Knob(value, label?, min?, max?, size?)`: a rotary control with its name printed under it and its value under that
        (docs/mockups/light/NOTES.md, screen 2), registered through the same API a third party would use (R11).

        `value` is a `$variable`. When the host owns that name (a parameter, through the Panel's ValueBindings) the knob takes
        its range, unit and skew from the parameter and ignores any `min` and `max` the program wrote; a drag is one begin /
        move / end gesture on the host, a key, the wheel or a double click one complete. Otherwise the knob is a plain 0 to 1
        control (or `min` to `max`) that writes the variable itself. */
    void registerKnob (render::ComponentRegistry&);
}
