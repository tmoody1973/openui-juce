#pragma once

#include "ComponentRegistry.h"
#include "ImageLoader.h"
#include "OverlayHost.h"
#include "Reconciler.h"
#include "../lang/Runtime.h"
#include "../theme/Theme.h"

namespace openui::render
{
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

    /** The component a host puts on screen (design 6.6): it owns the Runtime and the Reconciler and
        shows the root control in a Viewport.

        Coalescing: a Runtime change only marks the panel dirty. While showing, one reconcile runs per
        display frame (a VBlankAttachment); while not showing, one per message-loop turn (an
        AsyncUpdater). Nothing reconciles inside `onChange`. A 50 ms timer ticks the Runtime's query
        refresh intervals.

        `onEvent` may delete the Panel: the Runtime allows it, and the Panel touches nothing of its
        own after calling into the Runtime. Message thread only; every public method asserts it.

        Look (design 6.2): the Panel owns one `theme::OpenUILookAndFeel` per theme for its whole life and sets the one for
        `theme()` on itself, so every control under it reads that theme's tokens (`theme::themeOf`). Light is the default
        (decision 008); `setTheme` switches at run time and allocates nothing. A host that wants a look of its own calls
        `Panel::setLookAndFeel` itself, which replaces the theme's look for the whole subtree (`themeOf` then answers the light
        tokens); it must parent ComboBox pop-ups as `OpenUILookAndFeel::getOptionsForComboBoxPopupMenu` does. A look set on an
        ANCESTOR of the Panel does not reach the Panel's children, because the Panel's own look is nearer. The Panel paints its
        look's `ResizableWindow::backgroundColourId` (the `panel` token under every theme), so a host look whose window colour
        is transparent gives a transparent Panel. */
    class Panel : public juce::Component,
                  private juce::Timer,
                  private juce::AsyncUpdater
    {
    public:
        /** Uses `registry.librarySpec()`. `registry` must outlive the panel, as must `tools`. */
        Panel (const ComponentRegistry&, lang::FunctionMap, lang::ToolProvider&);

        /** Takes the library spec from the caller (the one the program is evaluated against). */
        Panel (const ComponentRegistry&, juce::var librarySpec, lang::FunctionMap, lang::ToolProvider&);

    private:
        /** `unregistered` is worked out once, from `librarySpec`, for the lang layer and the Reconciler alike. */
        Panel (const ComponentRegistry&, juce::var librarySpec, juce::StringArray unregistered, lang::FunctionMap, lang::ToolProvider&);

    public:

        ~Panel() override;

        /** Appends the next piece of a reply, of any length: a chunk may end mid-name or mid-string. Controls appear as their
            statements arrive, at the next reconcile, never inside the call (see Coalescing above). After end(), a push starts
            a new program in place of the old one. */
        void push (const juce::String& chunk);

        /** The reply is complete: a statement still open is closed and the program is final. */
        void end();

        /** A follow-up reply that edits the current program by statement name (R8) instead of replacing it. Stream it with
            pushPatch and finish with endPatch; the store is never cleared and untouched controls keep their values. */
        void beginPatch();
        void pushPatch (const juce::String& chunk);
        void endPatch();

        /** A whole edit at once: beginPatch(), pushPatch (text), endPatch(). */
        void applyPatch (const juce::String& text);

        /** Writes a `$variable` as a control would. `name` keeps its `$` ("$volume"). Applied in the Runtime's queue, not at
            once; bound controls update at the next reconcile. */
        void setState (const juce::String& name, const juce::var&);

        /** Restores saved state over the program's declared defaults: `saved` is an object of `"$name": value` pairs, such
            as a host kept from an earlier session. Never deletes a variable. */
        void applyPersisted (const juce::var& saved);

        /** True from the first push or beginPatch until end or endPatch; controls see it as RenderContext::streaming. */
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

        /** The parser, evaluator and state store behind the Panel. Owned by the Panel; use it for what the Panel does not
            wrap (the store, the current program text), on the message thread. */
        lang::Runtime& runtime();

        /** The live controls, one per statement name: `reconciler().find ("volume")` is the control for `volume = ...`.
            Owned by the Panel; a control may be destroyed at the next reconcile, so do not keep its pointer. */
        Reconciler& reconciler();

        void resized() override;

        /** Escape closes an open Select pop-up, else an open Modal (OverlayHost::keyPressed, the one place that rule lives).
            The focused ComboBox gets the key first and does not use it; JUCE's own route to the menu is not reliable for a
            menu parented inside the window. */
        bool keyPressed (const juce::KeyPress& key) override  { return overlayHost.keyPressed (key); }

        /** A host's own component shown after the generated content, inside the scrolling area, `gapAbove` px under the
            root and as wide as it, so it scrolls with the panel and never covers a control. It keeps the height it has and
            takes no space while hidden. Not owned, and held by SafePointer: a footer the host deletes first is let go of, and
            the root is the scrolled content again at the next layout. Call it again after the footer's visibility or height changes: the content is laid out again. With no footer
            the viewport shows the root itself; with one, a holder of the root and the footer. */
        void setFooter (juce::Component* footer, int gapAbove = 0);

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

        /** The host's external values (audio parameters). Not owned: it must outlive the Panel, or be removed first with
            `setValueBindings (nullptr)`, which drops every control's connection before it returns. Controls whose `$variable`
            the host describes then take their range and text from it (see ValueBindings.h). */
        void setValueBindings (ValueBindings*);

        /** Replaces the network fetch for images requested after the call (tests feed bytes without the network).
            The fetch runs on an image worker and is handed no cancel signal: ~Panel waits for a fetch in progress
            (ImageLoader::~ImageLoader, pool.removeAllJobs (true, -1)), so a host fetch must time out on its own, or
            closing the Panel blocks the message thread until it returns. */
        void setImageFetcher (ImageLoader::Fetch fetch)  { imageLoader.setFetcher (std::move (fetch)); }

        /** The image URLs still waiting for an answer (tests wait for 0 before they look at a picture). */
        int pendingImagesForTesting() const  { return imageLoader.pendingCount(); }

        /** Switches every control under the Panel to `theme`'s look. Nothing is created and nothing rebuilds; controls repaint.
            A descendant that holds the old theme's look explicitly is cleared first, so none stays on it. The current theme
            does nothing. */
        void setTheme (theme::Theme);
        theme::Theme theme() const;

        /** Fills with the look's window colour, so the text colours the look gives always have the ground they were chosen for. */
        void paint (juce::Graphics&) override;

    private:
        void markDirty();
        void reconcileNow();
        void layoutRoot();
        void showContent();
        void settlePending();
        void timerCallback() override;
        void handleAsyncUpdate() override;
        void visibilityChanged() override;
        void parentHierarchyChanged() override;
        theme::OpenUILookAndFeel& lookFor (theme::Theme);

        // Shared so a pass in flight can keep them alive if a control's callback deletes the panel. The services come
        // before the reconciler: its components may read them until they are destroyed (R11 rule 5), and ~Panel() nulls
        // their two pointers first, so a component that outlives the Panel finds them null, never dangling.
        std::shared_ptr<lang::Runtime> runtimeImpl;
        std::shared_ptr<PanelServices> servicesImpl;
        std::shared_ptr<Reconciler> reconcilerImpl;

        // Before the children: they use them. One per theme for the Panel's whole life, so a switch allocates nothing.
        theme::OpenUILookAndFeel lightLook { theme::Theme::light }, darkLook { theme::Theme::dark },
                                 contrastLook { theme::Theme::highContrast };
        theme::Theme currentTheme = theme::Theme::light;
        juce::Component content;                    // with a footer: what the viewport shows, the root and then the footer
        juce::Component::SafePointer<juce::Component> shownRoot;   // the root the last pass returned (the reconciler owns it)
        juce::Component::SafePointer<juce::Component> footer;   // the host's; null again if the host deletes it
        int footerGap = 0;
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
