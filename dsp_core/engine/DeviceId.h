#pragma once

namespace dspcore
{
    /** The rack's slots (CLAUDE.md 4.3) plus the master and the effect target's audio input. */
    enum class DeviceId { pads, synth1, synth2, synth3, fx1, fx2, fx3, fx4, fx5, fx6, fx7, fx8, master, input };

    constexpr int numDeviceIds = (int) DeviceId::input + 1;

    constexpr DeviceId synthId (int index) noexcept { return (DeviceId) ((int) DeviceId::synth1 + index); }   // 0-based
    constexpr DeviceId fxId (int index) noexcept    { return (DeviceId) ((int) DeviceId::fx1 + index); }      // 0-based

    /** The saved-state name of a device: "pads", "synth1" ... "fx8", "master", "input". */
    inline juce::String deviceName (DeviceId id)
    {
        const auto i = (int) id;

        if (id == DeviceId::pads)    return "pads";
        if (id == DeviceId::master)  return "master";
        if (id == DeviceId::input)   return "input";
        if (i < (int) DeviceId::fx1) return "synth" + juce::String (i - (int) DeviceId::synth1 + 1);
        return "fx" + juce::String (i - (int) DeviceId::fx1 + 1);
    }

    /** The device with that saved-state name, or nullopt. */
    inline std::optional<DeviceId> deviceFromName (const juce::String& name)
    {
        for (int i = 0; i < numDeviceIds; ++i)
            if (deviceName ((DeviceId) i) == name)
                return (DeviceId) i;

        return std::nullopt;
    }
}
