#include "Panel.h"

#include <utility>
#include <vector>

namespace openui::render
{
    namespace
    {
        constexpr int panelTimerMs = 50;

        lang::Library panelLibrary (const juce::var& spec, const juce::StringArray& unregistered)
        {
            auto library = lang::Library::fromJson (spec, unregistered);
            jassert (library.has_value());   // the registry's own spec always parses
            return library.value_or (lang::Library{});
        }

        /** Clears `look` from every descendant of `root` that holds it explicitly. Called on one that only inherits it, `setLookAndFeel
            (nullptr)` changes nothing and sends nothing (juce_Component.cpp L2257), so the walk touches only the holders. */
        void panelClearLookBelow (juce::Component& root, const juce::LookAndFeel& look)
        {
            for (auto* child : root.getChildren())
            {
                if (&child->getLookAndFeel() == &look)
                    child->setLookAndFeel (nullptr);

                panelClearLookBelow (*child, look);
            }
        }
    }

    Panel::Panel (const ComponentRegistry& registry, lang::FunctionMap functions, lang::ToolProvider& tools)
        : Panel (registry, registry.librarySpec(), std::move (functions), tools)
    {
    }

    Panel::Panel (const ComponentRegistry& registry, juce::var librarySpec, lang::FunctionMap functions, lang::ToolProvider& tools)
        : Panel (registry, librarySpec, ComponentRegistry::unregisteredIn (librarySpec), std::move (functions), tools)
    {
    }

    Panel::Panel (const ComponentRegistry& registry, juce::var librarySpec, juce::StringArray unregistered, lang::FunctionMap functions, lang::ToolProvider& tools)
        : runtimeImpl (std::make_shared<lang::Runtime> (panelLibrary (librarySpec, unregistered), std::move (functions), tools)),
          servicesImpl (std::make_shared<PanelServices>()),
          reconcilerImpl (std::make_shared<Reconciler> (registry, librarySpec, unregistered)),
          vblank (this, [this] { if (dirty) reconcileNow(); })
    {
        JUCE_ASSERT_MESSAGE_THREAD
        servicesImpl->overlay = &overlayHost;   // (not in the initialiser: the services hold a ListenerList, which cannot be copied in)
        servicesImpl->images = &imageLoader;

        setLookAndFeel (&lookFor (currentTheme));   // light by default (decision 008)
        addAndMakeVisible (viewport);
        addChildComponent (overlayHost);   // hidden until something is shown
        viewport.setScrollBarsShown (true, false);

        runtimeImpl->onChange = [this] { markDirty(); };

        // Copy the host's callback first: it may delete this panel, and then it is destroyed while
        // it runs. Nothing of `this` is touched after it returns.
        runtimeImpl->onEvent = [this] (const lang::HostEvent& event)
        {
            auto callback = onEvent;

            if (callback)
                callback (event);
        };

        startTimer (panelTimerMs);
    }

    void Panel::setValueBindings (ValueBindings* bindings)
    {
        JUCE_ASSERT_MESSAGE_THREAD
        servicesImpl->bindings = bindings;
        servicesImpl->bindingClients.call ([] (BindingClient& c) { c.bindingsChanged(); });   // each drops or remakes its connection now
    }

    Panel::~Panel()
    {
        JUCE_ASSERT_MESSAGE_THREAD
        servicesImpl->overlay = nullptr;   // first: a pass still running, or a component destroyed after the overlay and the
        servicesImpl->images = nullptr;    // loader, finds no services instead of these members of a deleted panel
        servicesImpl->bindings = nullptr;  // the controls keep their connections until they are destroyed just below, while the host's
                                           // bindings (which outlive the panel) are still there
        runtimeImpl->onChange = nullptr;   // a control being destroyed must not reach a half-destroyed panel
        runtimeImpl->onEvent = nullptr;
        stopTimer();
        cancelPendingUpdate();
        setLookAndFeel (nullptr);   // JUCE: a look must outlive every component that uses it

        for (auto* look : { &lightLook, &darkLook, &contrastLook })   // and a descendant may hold one explicitly
            panelClearLookBelow (*this, *look);
        viewport.setViewedComponent (nullptr, false);   // the reconciler owns the root
        content.removeAllChildren();                    // and the host the footer
    }

    void Panel::push (const juce::String& chunk)
    {
        JUCE_ASSERT_MESSAGE_THREAD
        streaming = true;
        runtimeImpl->push (chunk);
    }

    void Panel::end()
    {
        JUCE_ASSERT_MESSAGE_THREAD
        streaming = false;
        markDirty();   // the flag changed even if the Runtime reports nothing
        runtimeImpl->end();
    }

    void Panel::beginPatch()
    {
        JUCE_ASSERT_MESSAGE_THREAD
        streaming = true;
        runtimeImpl->beginPatch();
    }

    void Panel::pushPatch (const juce::String& chunk)
    {
        JUCE_ASSERT_MESSAGE_THREAD
        runtimeImpl->pushPatch (chunk);
    }

    void Panel::endPatch()
    {
        JUCE_ASSERT_MESSAGE_THREAD
        streaming = false;
        markDirty();
        runtimeImpl->endPatch();
    }

    void Panel::applyPatch (const juce::String& text)
    {
        JUCE_ASSERT_MESSAGE_THREAD
        runtimeImpl->applyPatch (text);
    }

    void Panel::setState (const juce::String& name, const juce::var& value)
    {
        JUCE_ASSERT_MESSAGE_THREAD
        runtimeImpl->setState (name, value);
    }

    void Panel::applyPersisted (const juce::var& saved)
    {
        JUCE_ASSERT_MESSAGE_THREAD
        runtimeImpl->applyPersisted (saved);
    }

    void Panel::setTheme (theme::Theme newTheme)
    {
        JUCE_ASSERT_MESSAGE_THREAD

        if (newTheme == currentTheme)
            return;

        panelClearLookBelow (*this, lookFor (currentTheme));   // none should hold it; any that does would stay on it
        currentTheme = newTheme;
        setLookAndFeel (&lookFor (newTheme));   // reaches every child: sendLookAndFeelChange, juce_Component.cpp L2272-2286
    }

    theme::Theme Panel::theme() const
    {
        JUCE_ASSERT_MESSAGE_THREAD
        return currentTheme;
    }

    theme::OpenUILookAndFeel& Panel::lookFor (theme::Theme t)
    {
        switch (t)
        {
            case theme::Theme::dark:          return darkLook;
            case theme::Theme::highContrast:  return contrastLook;
            case theme::Theme::light:         break;
        }

        return lightLook;
    }

    bool Panel::isStreaming() const
    {
        JUCE_ASSERT_MESSAGE_THREAD
        return streaming;
    }

    std::vector<lang::Diagnostic> Panel::diagnostics() const
    {
        JUCE_ASSERT_MESSAGE_THREAD
        auto all = runtimeImpl->current().errors;

        const auto toolFailures = runtimeImpl->toolErrors();
        all.insert (all.end(), toolFailures.begin(), toolFailures.end());
        all.insert (all.end(), runtimeImpl->actionErrors().begin(), runtimeImpl->actionErrors().end());
        all.insert (all.end(), reconcilerNotes.begin(), reconcilerNotes.end());

        return all;
    }

    void Panel::flushForTesting()
    {
        JUCE_ASSERT_MESSAGE_THREAD
        jassert (! runtimeImpl->isDraining());

        if (dirty)
            reconcileNow();
    }

    lang::Runtime& Panel::runtime()
    {
        JUCE_ASSERT_MESSAGE_THREAD
        return *runtimeImpl;
    }

    Reconciler& Panel::reconciler()
    {
        JUCE_ASSERT_MESSAGE_THREAD
        return *reconcilerImpl;
    }

    void Panel::resized()
    {
        viewport.setBounds (getLocalBounds());
        overlayHost.setBounds (getLocalBounds());
        layoutRoot();
    }

    void Panel::markDirty()
    {
        dirty = true;
        settlePending();
    }

    // Showing: the next vblank reconciles. Not showing: the message loop does.
    void Panel::settlePending()
    {
        if (dirty && ! isShowing())
            triggerAsyncUpdate();
    }

    void Panel::handleAsyncUpdate()
    {
        if (dirty)
            reconcileNow();
    }

    void Panel::paint (juce::Graphics& g)
    {
        g.fillAll (findColour (juce::ResizableWindow::backgroundColourId));
    }

    void Panel::visibilityChanged()          { settlePending(); }
    void Panel::parentHierarchyChanged()     { settlePending(); }

    void Panel::timerCallback()
    {
        runtimeImpl->tick (juce::Time::getMillisecondCounterHiRes() / 1000.0);
    }

    void Panel::reconcileNow()
    {
        if (reconciling)   // called from inside a pass (a control's update): the next pass picks it up
        {
            dirty = true;
            return;
        }

        // A control's callback may delete this panel mid-pass. These keep the runtime and reconciler
        // alive until the pass returns; after that nothing of the panel is touched.
        const auto runtime = runtimeImpl;
        const auto services = servicesImpl;   // before the reconciler: destroyed after its components
        const auto reconciler = reconcilerImpl;
        const juce::Component::SafePointer<Panel> self (this);
        dirty = false;
        cancelPendingUpdate();

        // A control inside this panel that has the keyboard focus. The reconciler gives focus back
        // after a move, but not when the root itself is replaced: the new root is not parented yet.
        juce::Component::SafePointer<juce::Component> focused (juce::Component::getCurrentlyFocusedComponent());

        if (focused != nullptr && ! isParentOf (focused))
            focused = nullptr;

        RenderContext context;
        context.runtime = runtime.get();
        context.streaming = streaming;
        context.services = services.get();

        auto* previousRoot = shownRoot.getComponent();
        reconciling = true;

        // Resets the flag on every exit (a throwing control included), unless the panel is gone.
        struct ReconcilingReset
        {
            bool& flag;
            const juce::Component::SafePointer<Panel>& panel;
            ~ReconcilingReset()  { if (panel != nullptr) flag = false; }
        } resetReconciling { reconciling, self };

        // Own the two things reconcile() reads, not a reference to the Runtime's member: a control's update() may call
        // setState, which re-evaluates and replaces Runtime::evaluated mid-walk. `root` is a refcounted var, so this
        // keeps the ComponentValue tree alive for the whole pass at the cost of a refcount bump. m3-rulings.md Ruling 29.
        lang::Evaluated passTree;
        passTree.root = runtime->current().root;
        passTree.entry = runtime->current().entry;
        auto* root = reconciler->reconcile (passTree, runtime->store(), context);

        if (self == nullptr)
            return;

        reconcilerNotes = reconciler->diagnostics();

        // m3-rulings.md Ruling 12: a control that changes size outside a pass asks for a layout through its root.
        // Inside a pass the layout below already follows, so the handler does nothing then.
        if (auto* rendered = dynamic_cast<RenderedComponent*> (root))
            rendered->onPreferredSizeChanged = [self]
            {
                if (self != nullptr && ! self->reconciling)
                    self->layoutRoot();
            };

        if (root != previousRoot)
        {
            shownRoot = root;
            showContent();
            layoutRoot();

            if (self == nullptr)
                return;   // layout ran a control's callback that deleted this panel

            auto* nowFocused = juce::Component::getCurrentlyFocusedComponent();

            if (focused != nullptr && (nowFocused == nullptr || isParentOf (nowFocused)) && focused->isShowing()
                && focused->isEnabled() && focused->getWantsKeyboardFocus())
                focused->grabKeyboardFocus();
        }
        else
        {
            layoutRoot();
        }

        if (self == nullptr)
            return;   // grabKeyboardFocus or a layout callback deleted this panel: touch nothing more

        // m3-rulings.md Ruling 24: a field's typed text bound to a `$variable` mid-stream is written here, outside the pass (it evaluates).
        // The write marks the panel dirty, so the next pass shows the variable. Last: a callback may delete this panel.
        runtime->settleCarries();
    }

    namespace
    {
        /** Lays out again, top-down, the components invalidatePreferredSize marked stale whose resized() has not run since:
            `laidOut` says it has (its size changed). Only the marked chain is visited: an unmarked RenderedComponent has
            nothing marked below it. Components that are not RenderedComponents (a Viewport and its holder) are passed through. */
        void panelRelayoutStale (juce::Component& c, bool laidOut)
        {
            auto* rendered = dynamic_cast<RenderedComponent*> (&c);

            if (rendered != nullptr && ! std::exchange (rendered->layoutStale, false))
                return;

            std::vector<juce::Rectangle<int>> before;

            for (auto* child : c.getChildren())
                before.push_back (child->getBounds());

            if (rendered != nullptr && ! laidOut)
                rendered->resized();

            // Re-entry: the resized() above, or one further down, can call invalidatePreferredSize(), whose Panel handler can run
            // layoutRoot() and so this function again before the loop below ends. That nested pass can add or remove children of
            // `c` (setSlotChildren removes a child that is no longer listed; it never deletes one, RenderedComponent.h). The loop
            // walks this copy, not the live list, so a change mid-loop cannot move it past the end or skip an entry, and every
            // pointer in it stays valid because the reconciler, not the parent, owns the components.
            const auto children = c.getChildren();

            for (int i = 0; i < children.size(); ++i)
                // A size change, not a move: JUCE calls resized() only when the size changes (juce_Component.cpp setBounds).
                panelRelayoutStale (*children[i], i < (int) before.size()
                                                      && children[i]->getBounds().withZeroOrigin() != before[(size_t) i].withZeroOrigin());
        }
    }

    void Panel::setFooter (juce::Component* newFooter, int gapAbove)
    {
        JUCE_ASSERT_MESSAGE_THREAD
        footer = newFooter;
        footerGap = gapAbove;
        showContent();
        layoutRoot();
    }

    /** What the viewport shows: the root alone, or with a footer the holder of both (the root at its top). */
    void Panel::showContent()
    {
        auto* root = shownRoot.getComponent();
        auto* f = footer.getComponent();

        if (f == nullptr)
        {
            content.removeAllChildren();
            viewport.setViewedComponent (root, false);
            return;
        }

        viewport.setViewedComponent (&content, false);   // no change, and no scroll reset, when it already shows it

        for (auto* child : juce::Array<juce::Component*> (content.getChildren()))   // a root the last pass replaced
            if (child != root && child != f)
                content.removeChildComponent (child);

        if (root != nullptr && root->getParentComponent() != &content)
        {
            content.addAndMakeVisible (root, 0);
            root->setTopLeftPosition (0, 0);
        }

        if (f->getParentComponent() != &content)
            content.addChildComponent (f);   // visible as the host has it
    }

    void Panel::layoutRoot()
    {
        auto* root = dynamic_cast<RenderedComponent*> (shownRoot.getComponent());

        if (root == nullptr)
        {
            content.setSize (0, 0);   // no program: nothing to scroll, the footer included
            return;
        }

        if (footer == nullptr && viewport.getViewedComponent() == &content)
            showContent();   // the host deleted its footer: the root is the content again

        // The height depends on the width, and a vertical scrollbar appearing or going changes the
        // width: size, re-read, and size again (the third pass settles it; a bar that flips every time cannot).
        const auto before = root->getBounds();

        for (int attempt = 0; attempt < 3; ++attempt)
        {
            const auto width = viewport.getMaximumVisibleWidth();
            root->setSize (width, root->getPreferredHeight (width));

            if (auto* f = footer.getComponent())
            {
                f->setBounds (0, root->getHeight() + footerGap, width, f->getHeight());
                content.setSize (width, f->isVisible() ? f->getBottom() : root->getHeight());
            }

            if (viewport.getMaximumVisibleWidth() == width)
                break;
        }

        // A child asked to be measured again but its container's size came out the same: lay the marked chain out again.
        panelRelayoutStale (*root, root->getBounds() != before);
    }
}
