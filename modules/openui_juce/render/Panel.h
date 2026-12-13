#pragma once

#include "ComponentRegistry.h"
#include "ImageLoader.h"
#include "OverlayHost.h"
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
        own after calling into the Runtime. Message thread only; every public method asserts it.

        Look: the Panel sets its own light LookAndFeel_V4 (decision 008: light is the default) so every control
        under it reads dark on light. A host that wants another look calls `Panel::setLookAndFeel` itself, which
        replaces this one for the whole subtree (`setLookAndFeel (nullptr)` then falls back to the look of the Panel's
        nearest ancestor that has one, and only when none has to the JUCE default look, which is dark
        (juce_Component.cpp L2246-2252); to return to the light default the host keeps its own `LookAndFeel_V4` with
        `getLightColourScheme()` and sets that). A look set on an ANCESTOR of the Panel does not reach the Panel's
        children, because the Panel's own look is nearer; call `Panel::setLookAndFeel`. The Panel paints its look's
        `ResizableWindow::backgroundColourId`, so a look whose window colour is transparent gives a transparent Panel
        (the host's ground must then suit the look's text). Milestone 5's theming supersedes all of this. */
    /** The Panel's tooltip window (a child of the Panel, never a desktop window). It answers only for components
        inside `owner` (final review ledger 119): JUCE's TooltipWindow asks whatever component is under the mouse,
        so without this a host component next to the Panel would get its tip drawn inside the Panel. */
    class PanelTooltips final : public juce::TooltipWindow
    {
    public:
        explicit PanelTooltips (juce::Component& ownerToUse)  : juce::TooltipWindow (&ownerToUse), owner (ownerToUse) {}

        /** juce_TooltipWindow.h L111. */
        juce::String getTipFor (juce::Component& c) override
        {
            return covers (owner, c) ? juce::TooltipWindow::getTipFor (c) : juce::String();
        }

        /** True when `c` is `owner` or inside it. JUCE's own lookup also needs the process in the foreground
            (juce_TooltipWindow.cpp L164), which a test cannot count on, so the rule is testable on its own. */
        static bool covers (const juce::Component& ownerToCheck, const juce::Component& c)
        {
            return &c == &ownerToCheck || ownerToCheck.isParentOf (&c);
        }

    private:
        juce::Component& owner;
    };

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

        /** Escape closes an open Select pop-up, else an open Modal (OverlayHost::keyPressed, the one place that rule lives).
            The focused ComboBox gets the key first and does not use it; JUCE's own route to the menu is not reliable for a
            menu parented inside the window. */
        bool keyPressed (const juce::KeyPress& key) override  { return overlayHost.keyPressed (key); }

        /** The overlay layer (design 6.3): a child above the viewport, hidden while nothing is shown. */
        OverlayHost& overlay()  { return overlayHost; }

        /** Web images (design 6.4), default on. Off: every image requested after the call shows its placeholder and nothing
            is fetched; a host sets it before loading a program.

            Limits a host should know (final review ledger 201):
            - Only https is fetched. On Linux JUCE fetches https only when built with JUCE_USE_CURL=1 (juce_core.h
              L145-153); this repository's targets set it to 0, so on Linux they show every web image as its placeholder.
            - Each Panel's ImageLoader runs 2 worker threads (ImageLoader::threads) for as long as the Panel lives.
            - No address is blocked: an https URL on a private or LAN address (10.x, 192.168.x, localhost) is fetched like
              any other. A host that shows untrusted programs and cares should turn web images off, or filter in a
              fetcher of its own (setImageFetcher). */
        void setWebImagesEnabled (bool shouldBeEnabled)  { imageLoader.setEnabled (shouldBeEnabled); }

        /** Replaces the network fetch for images requested after the call (tests feed bytes without the network).
            The fetch runs on an image worker and is handed no cancel signal: ~Panel waits for a fetch in progress
            (ImageLoader::~ImageLoader, pool.removeAllJobs (true, -1)), so a host fetch must time out on its own, or
            closing the Panel blocks the message thread until it returns. */
        void setImageFetcher (ImageLoader::Fetch fetch)  { imageLoader.setFetcher (std::move (fetch)); }

        /** Fills with the look's window colour, so the text colours the look gives always have the ground they were chosen for. */
        void paint (juce::Graphics&) override;

    private:
        void markDirty();
        void reconcileNow();
        void layoutRoot();
        void settlePending();
        void timerCallback() override;
        void handleAsyncUpdate() override;
        void visibilityChanged() override;
        void parentHierarchyChanged() override;

        // Shared so a pass in flight can keep them alive if a control's callback deletes the panel. The services come
        // before the reconciler: its components may read them until they are destroyed (R11 rule 5), and ~Panel() nulls
        // their two pointers first, so a component that outlives the Panel finds them null, never dangling.
        std::shared_ptr<lang::Runtime> runtimeImpl;
        std::shared_ptr<PanelServices> servicesImpl;
        std::shared_ptr<Reconciler> reconcilerImpl;
        /** The light look, with pop-ups that stay inside the window: JUCE builds a ComboBox's menu without a parent, which
            makes it a separate OS window (plugin hosts handle those badly). This one parents it to the top-level
            component the ComboBox sits in. A host that replaces the Panel's look must override
            `getOptionsForComboBoxPopupMenu` the same way, or every Select pops up in its own window. */
        struct PanelLook final : juce::LookAndFeel_V4
        {
            PanelLook() : juce::LookAndFeel_V4 (juce::LookAndFeel_V4::getLightColourScheme()) {}

            juce::PopupMenu::Options getOptionsForComboBoxPopupMenu (juce::ComboBox& box, juce::Label& label) override
            {
                return juce::LookAndFeel_V4::getOptionsForComboBoxPopupMenu (box, label).withParentComponent (box.getTopLevelComponent());
            }
        };

    private:
        PanelLook lightLook;   // before the children: they use it
        juce::Viewport viewport;
        OverlayHost overlayHost;   // after the viewport: above it. Destroyed before the reconciler's components, which hold it by SafePointer
        ImageLoader imageLoader;   // its destructor joins its workers; results still posted are dropped
        std::vector<lang::Diagnostic> reconcilerNotes;
        bool dirty = false, streaming = false, reconciling = false;
        PanelTooltips tooltips { *this };   // the URL warning's tip; answers only for the Panel's own components
        juce::VBlankAttachment vblank;   // last: it calls back into the panel

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Panel)
    };
}
