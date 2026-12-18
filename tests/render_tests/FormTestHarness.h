#pragma once

#include <openui_juce/openui_juce.h>

// Shared by FormTests.cpp and FormCarryTests.cpp (Task 9): a Panel over the standard components,
// optionally on a shown window so keyboard focus works, and helpers that type, click and read.

namespace openui::formtest
{
    /** Answers every tool call at once, with success. */
    struct FmTools final : lang::ToolProvider
    {
        juce::StringArray toolNames() const override  { return {}; }

        void call (const juce::String&, const juce::var&, std::function<void (lang::ToolResult)> done) override
        {
            done (lang::ToolResult{});
        }
    };

    /** WCAG 2 relative luminance. */
    inline double fmLuminance (juce::Colour c)
    {
        const auto lin = [] (float v) { return v <= 0.03928f ? (double) v / 12.92 : std::pow (((double) v + 0.055) / 1.055, 2.4); };
        return 0.2126 * lin (c.getFloatRed()) + 0.7152 * lin (c.getFloatGreen()) + 0.0722 * lin (c.getFloatBlue());
    }

    /** WCAG 2 contrast ratio of `text` (alpha respected) drawn over the opaque `ground`. */
    inline double fmContrast (juce::Colour text, juce::Colour ground)
    {
        const auto a = fmLuminance (ground.overlaidWith (text)), b = fmLuminance (ground);
        return (std::max (a, b) + 0.05) / (std::min (a, b) + 0.05);
    }

    inline render::ComponentRegistry fmRegistry()
    {
        render::ComponentRegistry r;
        render::registerStandardComponents (r);
        return r;
    }

    /** Lets everything already posted run. JUCE delivers a TextEditor's change callback, a button's click and the like as
        posted messages, and a fixed-length pump did not always outlast them on a loaded machine (the TypingCarry flake: the
        test streamed on before `onTextChange` had run). Messages are delivered in order, so one posted after the work, and
        seen to run, proves the earlier ones ran; `ms` is the minimum pump, as before. */
    inline void fmPump (int ms = 30)
    {
        auto reached = std::make_shared<bool> (false);
        juce::MessageManager::callAsync ([reached] { *reached = true; });
        const auto deadline = juce::Time::getMillisecondCounterHiRes() + 10000.0;
        juce::MessageManager::getInstance()->runDispatchLoopUntil (ms);

        while (! *reached && juce::Time::getMillisecondCounterHiRes() < deadline)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    }

    /** Runs the message loop until `done()` or `ms` have passed; true when `done()`. */
    inline bool fmWaitFor (std::function<bool()> done, int ms = 5000)
    {
        const auto deadline = juce::Time::getMillisecondCounterHiRes() + ms;

        while (! done() && juce::Time::getMillisecondCounterHiRes() < deadline)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);

        return done();
    }

    /** A small PNG made here (no binary file in the repo): what a canned image fetcher serves. */
    inline juce::MemoryBlock fmPng (int width = 6, int height = 4)
    {
        juce::Image image (juce::Image::RGB, width, height, true);
        image.clear (image.getBounds(), juce::Colour (0xff3366cc));
        juce::MemoryOutputStream out;
        juce::PNGImageFormat().writeImageToStream (image, out);
        return out.getMemoryBlock();
    }

    /** A fetcher that serves `fmPng()` for every URL at once: no network. */
    inline render::ImageLoader::Fetch fmCannedImages()
    {
        return [png = fmPng()] (const juce::URL&) { return std::optional<juce::MemoryBlock> (png); };
    }

    struct FmHarness
    {
        /** `shown`: put the panel on a desktop window (keyboard focus needs a peer). */
        explicit FmHarness (bool shown = false) : registry (fmRegistry()), panel (registry, {}, tools)
        {
            panel.onEvent = [this] (const lang::HostEvent& e) { events.push_back (e); };

            if (shown)
            {
                window.setBounds (100, 100, 420, 640);
                window.addToDesktop (juce::ComponentPeer::windowHasTitleBar);
                window.setVisible (true);
                window.toFront (true);
                window.addAndMakeVisible (panel);
                panel.setBounds (window.getLocalBounds());
            }
            else
            {
                panel.setSize (420, 640);
            }
        }

        ~FmHarness()
        {
            if (window.isOnDesktop())
            {
                window.removeAllChildren();
                window.removeFromDesktop();
            }
        }

        /** The whole program, finished. */
        void load (const juce::String& program)
        {
            panel.push (program);
            panel.end();
            panel.flushForTesting();
        }

        void patch (const juce::String& text)
        {
            panel.applyPatch (text);
            panel.flushForTesting();
        }

        render::RenderedComponent* at (const juce::String& address)  { return panel.reconciler().find (address); }

        juce::var formState (const juce::String& form)  { return panel.runtime().store().formState (form); }
        juce::var state (const juce::String& name)      { return panel.runtime().store().get (name); }

        juce::Component window;
        render::ComponentRegistry registry;
        FmTools tools;
        render::Panel panel;
        std::vector<lang::HostEvent> events;
    };

    template <typename T>
    T* fmFind (juce::Component* c)
    {
        if (c == nullptr)
            return nullptr;

        if (auto* t = dynamic_cast<T*> (c))
            return t;

        for (auto* child : c->getChildren())
            if (auto* t = fmFind<T> (child))
                return t;

        return nullptr;
    }

    inline juce::TextEditor* fmEditor (juce::Component* c)  { return fmFind<juce::TextEditor> (c); }
    inline juce::ComboBox* fmCombo (juce::Component* c)     { return fmFind<juce::ComboBox> (c); }

    /** Types as a person does (the editor's own insert, then its posted change message runs). */
    inline void fmType (FmHarness& h, juce::TextEditor& editor, const juce::String& text)
    {
        editor.insertTextAtCaret (text);
        fmPump();
        h.panel.flushForTesting();
    }

    /** Clicks the first button inside `c` (a posted click, as a keypress would) and lets it run. */
    inline void fmClick (FmHarness& h, juce::Component* c)
    {
        if (auto* b = fmFind<juce::Button> (c))
            b->triggerClick();

        fmPump();
        h.panel.flushForTesting();
    }

    /** The text the FormControl at `c` shows under its input ("" when the line is hidden). */
    inline juce::String fmHint (juce::Component* c)
    {
        if (c == nullptr)
            return "(no control)";

        for (auto* child : c->getChildren())
            if (child->getComponentID() == "hint")
                if (auto* l = dynamic_cast<juce::Label*> (child))
                    return l->isVisible() ? l->getText() : juce::String();

        return "(no hint label)";
    }

    inline juce::var fmField (const juce::var& formState, const juce::String& form, const juce::String& field)
    {
        return formState[juce::Identifier (form)][juce::Identifier (field)];
    }
}
