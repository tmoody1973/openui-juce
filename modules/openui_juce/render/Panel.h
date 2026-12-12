#pragma once

#include "ComponentRegistry.h"
#include "Reconciler.h"
#include "../lang/Runtime.h"

namespace openui::render
{
    /** The component a host puts on screen (design 6.6): it owns the Runtime and the Reconciler and
        shows the root control in a Viewport.

        Coalescing: a Runtime change only marks the panel dirty. While showing, one reconcile runs per
        display frame (a VBlankAttachment); while not showing, one per message-loop turn (an
        AsyncUpdater). Nothing reconciles inside `onChange`. A 50 ms timer ticks the Runtime's query
        refresh intervals.

        `onEvent` may delete the Panel: the Runtime allows it, and the Panel touches nothing of its
        own after calling into the Runtime. Message thread only; every public method asserts it. */
    class Panel : public juce::Component,
                  private juce::Timer,
                  private juce::AsyncUpdater
    {
    public:
        /** Uses `registry.librarySpec()`. `registry` must outlive the panel, as must `tools`. */
        Panel (const ComponentRegistry&, lang::FunctionMap, lang::ToolProvider&);

        /** Takes the library spec from the caller (the one the program is evaluated against). */
        Panel (const ComponentRegistry&, juce::var librarySpec, lang::FunctionMap, lang::ToolProvider&);

        ~Panel() override;

        /** The Runtime's stream calls. `streaming` (RenderContext::streaming) is true from the first
            push or beginPatch until end or endPatch. */
        void push (const juce::String& chunk);
        void end();
        void beginPatch();
        void pushPatch (const juce::String& chunk);
        void endPatch();
        void applyPatch (const juce::String& text);
        void setState (const juce::String& name, const juce::var&);
        void applyPersisted (const juce::var& saved);

        bool isStreaming() const;

        /** Called for each host event an action sends. The callback may delete this panel. */
        std::function<void (const lang::HostEvent&)> onEvent;

        /** In order: the program's errors, query and mutation failures, action failures, then the
            warnings of the reconciler's last pass. The reconciler part is as of the last pass; call
            flushForTesting() to refresh it in tests. */
        std::vector<lang::Diagnostic> diagnostics() const;

        /** Reconciles now if a change is waiting. For tests and hosts that must read the result at once.
            Never call it from inside the Runtime's drain (an onEvent, an onChange or a tool callback): the
            reconcile could destroy the component whose callback is on the stack. It asserts that you did not. */
        void flushForTesting();

        lang::Runtime& runtime();
        Reconciler& reconciler();

        void resized() override;

    private:
        void markDirty();
        void reconcileNow();
        void layoutRoot();
        void settlePending();
        void timerCallback() override;
        void handleAsyncUpdate() override;
        void visibilityChanged() override;
        void parentHierarchyChanged() override;

        // Shared so a pass in flight can keep them alive if a control's callback deletes the panel.
        std::shared_ptr<lang::Runtime> runtimeImpl;
        std::shared_ptr<Reconciler> reconcilerImpl;
        juce::Viewport viewport;
        std::vector<lang::Diagnostic> reconcilerNotes;
        bool dirty = false, streaming = false, reconciling = false;
        juce::VBlankAttachment vblank;   // last: it calls back into the panel

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Panel)
    };
}
