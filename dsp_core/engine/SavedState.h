#pragma once

namespace dspcore
{
    /** Where a pad's sample came from (design 6.10.3): a factory kit name, a file path, or nothing. */
    struct PadSampleRef
    {
        enum class Kind { none, factory, file };
        Kind kind = Kind::none;
        juce::String value;   // the factory name ("kick_deep") or the full path

        bool operator== (const PadSampleRef&) const = default;
    };

    /** Everything but the parameters (design 6.10.3): the rack, each pad's sample reference, the patterns. */
    struct RackState
    {
        std::array<bool, numDeviceIds> active {};
        std::array<PadSampleRef, numPads> pads {};
        std::array<Sequencer::Pattern, numPads> patterns {};
    };

    namespace savedstate
    {
        inline const juce::Identifier root { "Sixteen" }, params { "Params" }, rack { "Rack" }, padsNode { "Pads" },
                                      patternsNode { "Patterns" }, panel { "Panel" }, connections { "Connections" };

        /** A `Sixteen` tree with Rack, Pads, Patterns and empty Panel and Connections. The caller adds Params. */
        juce::ValueTree write (const RackState&);

        /** Reads what write() wrote; missing parts come back empty (nothing active, no sources, empty patterns). */
        RackState read (const juce::ValueTree&);

        /** One flag per device id as a string of '0' and '1' (the Panel node's `placed` and `removed` properties). */
        using DeviceFlags = std::array<std::atomic<bool>, numDeviceIds>;
        juce::String writeFlags (const DeviceFlags&);

        /** Reads what writeFlags() wrote into `flags`; a missing or short string reads as false (an older save has no such
            property: nothing placed, nothing removed). */
        void readFlags (const juce::String&, DeviceFlags& flags);
    }
}
