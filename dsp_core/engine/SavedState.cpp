namespace dspcore::savedstate
{
    namespace
    {
        const juce::Identifier stateDevice { "Device" }, statePad { "Pad" }, statePattern { "Pattern" },
                               stateId { "id" }, stateIndex { "index" }, stateFactory { "factory" },
                               statePath { "path" }, stateSteps { "steps" };

        juce::ValueTree stateWritePads (const std::array<PadSampleRef, numPads>& pads)
        {
            juce::ValueTree node { padsNode };

            for (int i = 0; i < numPads; ++i)
            {
                const auto& s = pads[(size_t) i];

                if (s.kind == PadSampleRef::Kind::none)
                    continue;

                juce::ValueTree pad { statePad };
                pad.setProperty (stateIndex, i + 1, nullptr);
                pad.setProperty (s.kind == PadSampleRef::Kind::factory ? stateFactory : statePath, s.value, nullptr);
                node.appendChild (pad, nullptr);
            }

            return node;
        }

        juce::ValueTree stateWritePatterns (const std::array<Sequencer::Pattern, numPads>& patterns)
        {
            juce::ValueTree node { patternsNode };

            for (int i = 0; i < numPads; ++i)
            {
                const auto& p = patterns[(size_t) i];

                if (std::all_of (p.begin(), p.end(), [] (uint8_t v) { return v == 0; }))
                    continue;

                juce::ValueTree pattern { statePattern };
                pattern.setProperty (stateIndex, i + 1, nullptr);
                pattern.setProperty (stateSteps, juce::String::toHexString (p.data(), (int) p.size(), 0), nullptr);
                node.appendChild (pattern, nullptr);
            }

            return node;
        }

        /** The 0-based pad of a child's 1-based `index`, or -1. */
        int stateIndexOf (const juce::ValueTree& child)
        {
            const int i = child.getProperty (stateIndex, 0);
            return i >= 1 && i <= numPads ? i - 1 : -1;
        }

        void stateReadPads (const juce::ValueTree& node, RackState& out)
        {
            for (const auto& child : node)
                if (const auto i = stateIndexOf (child); i >= 0)
                {
                    if (child.hasProperty (stateFactory))
                        out.pads[(size_t) i] = { PadSampleRef::Kind::factory, child[stateFactory].toString() };
                    else if (child.hasProperty (statePath))
                        out.pads[(size_t) i] = { PadSampleRef::Kind::file, child[statePath].toString() };
                }
        }

        void stateReadPatterns (const juce::ValueTree& node, RackState& out)
        {
            for (const auto& child : node)
                if (const auto i = stateIndexOf (child); i >= 0)
                {
                    juce::MemoryBlock bytes;
                    bytes.loadFromHexString (child[stateSteps].toString());
                    auto& p = out.patterns[(size_t) i];
                    p = {};
                    std::memcpy (p.data(), bytes.getData(), juce::jmin (bytes.getSize(), p.size()));

                    for (auto& v : p)
                        v = (uint8_t) juce::jmin<int> (v, 127);
                }
        }
    }

    juce::ValueTree write (const RackState& s)
    {
        juce::ValueTree tree { root }, rackNode { rack };

        for (int i = 0; i < numDeviceIds; ++i)
            if (s.active[(size_t) i])
                rackNode.appendChild (juce::ValueTree { stateDevice, { { stateId, deviceName ((DeviceId) i) } } }, nullptr);

        tree.appendChild (rackNode, nullptr);
        tree.appendChild (stateWritePads (s.pads), nullptr);
        tree.appendChild (stateWritePatterns (s.patterns), nullptr);
        tree.appendChild (juce::ValueTree { panel }, nullptr);         // Milestone 7: the panel's OpenUI Lang source
        tree.appendChild (juce::ValueTree { connections }, nullptr);   // Milestone 7: level-3 connections
        return tree;
    }

    RackState read (const juce::ValueTree& tree)
    {
        RackState s;

        for (const auto& child : tree.getChildWithName (rack))
            if (const auto id = deviceFromName (child[stateId].toString()))
                s.active[(size_t) *id] = true;

        stateReadPads (tree.getChildWithName (padsNode), s);
        stateReadPatterns (tree.getChildWithName (patternsNode), s);
        return s;
    }

    juce::String writeFlags (const DeviceFlags& flags)
    {
        juce::String out;

        for (const auto& flag : flags)
            out << (flag.load() ? '1' : '0');

        return out;
    }

    void readFlags (const juce::String& text, DeviceFlags& flags)
    {
        for (size_t i = 0; i < flags.size(); ++i)
            flags[i] = (int) i < text.length() && text[(int) i] == '1';
    }
}
