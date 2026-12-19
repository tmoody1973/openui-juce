#pragma once

#include <juce_core/juce_core.h>

#include <functional>

namespace sixteen
{
    /** The cards follow the rack (Tarik's decision at the M7 part 2a final review: "cards move too"; CLAUDE.md 4.3, audio
        follows the order shown). Returns `root`'s statement with its Device children re-sorted into rack position order, as a
        patch statement for the program, or empty when they are in order already or `root` is not `Component([children], ...)`.
        `positionOf (name)` is the rack position of the Device that statement `name` renders, 0 for anything else. The rule: the
        Devices fill the places Devices held in the list, in position order (equal positions keep their order); every other
        child keeps its place. Only the children list changes; the rest of the statement keeps its text. */
    juce::String rackOrderPatch (const juce::String& program, const std::function<int (const juce::String& name)>& positionOf);
}
