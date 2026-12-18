#include "FormTestHarness.h"
#include "../fixture_runner/FixtureCase.h"

#include <iostream>
#include <set>

using namespace openui;
using namespace openui::formtest;

// Task 11, design 6.12: every conformance fixture streams one character at a time through a real
// Panel. Robustness only: no crash, no JUCE assertion, and the reconciler's map holds exactly the
// addresses of the evaluated tree, computed here by a separate walk (design 6.4 stated again).
// m3-rulings.md Ruling 18: all fixtures share spec/fixtures/1.0/library.json, as the conformance runner loads it.

namespace
{
    bool sweepHoldsComponent (const juce::var& v)
    {
        if (lang::asComponent (v) != nullptr)
            return true;

        if (const auto* items = v.getArray())
            for (const auto& item : *items)
                if (sweepHoldsComponent (item))
                    return true;

        return false;
    }

    void sweepWalk (const juce::var& value, const juce::String& address, std::set<juce::String>& out);

    void sweepMount (const juce::var& value, const juce::String& base, const std::vector<int>* written, std::set<juce::String>& out)
    {
        if (const auto* items = value.getArray())
        {
            for (int i = 0; i < items->size(); ++i)
            {
                const auto& item = (*items)[i];
                const auto* c = lang::asComponent (item);
                const auto index = written != nullptr && (size_t) i < written->size() ? (*written)[(size_t) i]
                                 : c != nullptr && c->sourceIndex >= 0 ? c->sourceIndex : i;
                auto address = base + "/" + juce::String (index);

                if (c != nullptr && c->name.isEmpty() && out.count (address) > 0)
                    address << "~" << i;

                if (item.isArray())
                    sweepMount (item, address, nullptr, out);
                else
                    sweepWalk (item, address, out);
            }
        }
        else
        {
            sweepWalk (value, base, out);   // a one-component slot has no index segment
        }
    }

    /** Every component prop that holds components is a slot; a named statement is its own address. */
    void sweepWalk (const juce::var& value, const juce::String& address, std::set<juce::String>& out)
    {
        const auto* c = lang::asComponent (value);

        if (c == nullptr)
            return;

        const auto addr = c->name.isNotEmpty() ? c->name : address;

        if (! out.insert (addr).second)
            return;   // a second reference renders nothing

        for (const auto& p : c->getProperties())
            if (sweepHoldsComponent (p.value))
            {
                const auto written = c->slotSourceIndex.find (p.name.toString());
                sweepMount (p.value, addr + "/" + p.name.toString(), written != c->slotSourceIndex.end() ? &written->second : nullptr, out);
            }
    }

    juce::String sweepProgram (const fixtures::FixtureCase& c)
    {
        if (! c.streaming)
            return c.dir.getChildFile ("input.oui").loadFileAsString();

        juce::String joined;

        const auto chunksVar = juce::JSON::parse (c.dir.getChildFile ("chunks.json"));   // named: the array dies with its var

        if (auto* chunks = chunksVar.getArray())
            for (const auto& chunk : *chunks)
                joined << chunk.toString();

        return joined;
    }

    /** The difference between the reconciler's addresses and the evaluated tree's, or "" when they are the same. */
    juce::String sweepCompare (render::Panel& panel)
    {
        const auto& evaluated = panel.runtime().current();
        std::set<juce::String> expected;
        sweepWalk (evaluated.root, evaluated.entry.isNotEmpty() ? evaluated.entry : juce::String ("(root)"), expected);
        std::set<juce::String> actual;

        for (const auto& a : panel.reconciler().addresses())
            actual.insert (a);

        if (expected == actual)
            return {};

        juce::StringArray extra, missing;

        for (const auto& a : actual)
            if (expected.count (a) == 0)
                extra.add (a);

        for (const auto& a : expected)
            if (actual.count (a) == 0)
                missing.add (a);

        return "extra [" + extra.joinIntoString (", ") + "] missing [" + missing.joinIntoString (", ") + "]";
    }
}

struct FixtureSweepTests : juce::UnitTest
{
    FixtureSweepTests() : juce::UnitTest ("Fixture sweep", "render") {}

    void runTest() override
    {
        beginTest ("fixture sweep: every fixture streams through a Panel and the reconciler holds exactly the final tree's addresses");
        {
            const juce::File root (OPENUI_FIXTURES_DIR);
            const auto spec = juce::JSON::parse (root.getChildFile ("library.json"));
            expect (spec.isObject(), "library.json loads");
            const auto cases = fixtures::discoverCases (root);
            expectEquals ((int) cases.size(), 59, "59 fixture folders");

            lang::FunctionMap functions;
            functions["Upper"] = [] (const juce::Array<juce::var>& args) { return juce::var (lang::toJsString (args[0]).toUpperCase()); };

            auto registry = fmRegistry();
            FmTools tools;
            int streamed = 0, skipped = 0, bad = 0;

            for (const auto& c : cases)
            {
                const auto label = c.area + "/" + c.name;

                if (c.validation)
                {
                    ++skipped;
                    std::cout << "fixture sweep SKIP " << label << ": validation.json only, no program to stream" << std::endl;
                    continue;
                }

                render::Panel panel (registry, spec, functions, tools);
                juce::Component window;
                window.setBounds (100, 100, 420, 640);
                window.addToDesktop (juce::ComponentPeer::windowHasTitleBar);
                window.setVisible (true);
                window.addAndMakeVisible (panel);
                panel.setBounds (window.getLocalBounds());

                juce::String problem;
                const auto check = [&] (const juce::String& when)
                {
                    const auto difference = sweepCompare (panel);

                    if (problem.isEmpty() && difference.isNotEmpty())
                        problem = when + ": " + difference;
                };

                const auto feed = [&] (const juce::String& text, bool patch)
                {
                    for (int i = 0; i < text.length(); ++i)
                    {
                        if (patch)
                            panel.pushPatch (text.substring (i, i + 1));
                        else
                            panel.push (text.substring (i, i + 1));

                        panel.flushForTesting();
                        check ((patch ? "patch char " : "char ") + juce::String (i));
                    }
                };

                feed (sweepProgram (c), false);
                panel.end();
                panel.flushForTesting();
                check ("after end");

                if (c.editing)
                {
                    panel.beginPatch();
                    feed (c.dir.getChildFile ("patch.oui").loadFileAsString(), true);
                    panel.endPatch();
                    panel.flushForTesting();
                    check ("after the patch");
                }

                window.removeAllChildren();
                window.removeFromDesktop();
                ++streamed;

                if (problem.isNotEmpty())
                {
                    ++bad;
                    expect (false, label + " - " + problem);
                }
            }

            expectEquals (bad, 0, "no fixture left the reconciler out of step with its tree");
            std::cout << "fixture sweep: " << streamed << " of 59";

            if (skipped > 0)
                std::cout << " (" << skipped << " skipped)";

            std::cout << std::endl;
        }
    }
};

static FixtureSweepTests fixtureSweepTests;
