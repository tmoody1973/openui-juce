#include <algorithm>
#include <map>

namespace openui::audio
{
    //==========================================================================
    void PadActivity::set (int pad, bool isDown_)
    {
        if (pad < 1 || pad > 16 || down[(size_t) (pad - 1)] == isDown_)
            return;

        down[(size_t) (pad - 1)] = isDown_;
        listeners.call ([pad, isDown_] (Listener& l) { l.padActivityChanged (pad, isDown_); });
    }

    bool PadActivity::isDown (int pad) const
    {
        return pad >= 1 && pad <= 16 && down[(size_t) (pad - 1)];
    }

    juce::String kitDisplayName (const juce::String& manifestName)
    {
        const auto spaced = manifestName.replaceCharacter ('_', ' ').trim();
        return spaced.substring (0, 1).toUpperCase() + spaced.substring (1);
    }

    //==========================================================================
    namespace
    {
        constexpr int padCount = 16, gridColumns = 4, gapPx = 2;

        // docs/mockups/light/2-pads.html: the grid is `width: 452px; flex: none`, top-left, so pads stay about 111 px
        // square whatever room the panel gives it. ponytail: fixed 452 px; scale with the window if large screens want it.
        constexpr int gridWidthPx = 452;

        /** A whole number from 1 to 16 as the program wrote it, else 0. */
        int padNumberOf (const juce::var& v)
        {
            // The value comes from the model: range-check before narrowing.
            if (v.isInt() || v.isInt64())
            {
                const auto n = (juce::int64) v;
                return n >= 1 && n <= padCount ? (int) n : 0;
            }

            if (v.isDouble())
            {
                const auto d = (double) v;
                return std::isfinite (d) && d >= 1.0 && d <= (double) padCount && d == std::floor (d) ? (int) d : 0;
            }

            return 0;
        }
    }

    //==========================================================================
    Pad::Pad (PadServices& s) : services (s)
    {
        if (services.activity != nullptr)
            services.activity->addListener (this);
    }

    Pad::~Pad()
    {
        if (heldNote != 0 && services.post)
            services.post (heldNote, 0);

        if (services.activity != nullptr)
            services.activity->removeListener (this);
    }

    bool Pad::isHeld() const
    {
        return mouseHeld || activityHeld || juce::Time::getMillisecondCounterHiRes() < litSince + minimumLitMs;
    }

    juce::String Pad::labelText() const
    {
        if (labelProp.isNotEmpty())
            return labelProp;

        return padNumber >= 1 && services.soundName ? services.soundName (padNumber) : juce::String();
    }

    void Pad::setArriving (bool a)
    {
        if (arriving != a)
        {
            arriving = a;
            repaint();
        }
    }

    void Pad::update (const render::ComponentProps& p, const render::RenderContext&)
    {
        const auto n = padNumberOf (p.props["pad"]);
        const auto numberChanged = n != padNumber;
        padNumber = n;
        labelProp = p.props["label"].toString();
        repaint();

        if (numberChanged && onNumberChanged)
            onNumberChanged();
    }

    void Pad::light()
    {
        litSince = juce::Time::getMillisecondCounterHiRes();
        startTimer (minimumLitMs + 5);
        repaint();
    }

    void Pad::timerCallback()
    {
        stopTimer();
        repaint();
    }

    void Pad::padActivityChanged (int pad, bool down)
    {
        if (pad != padNumber)
            return;

        activityHeld = down;

        if (down)
            light();
        else
            repaint();
    }

    void Pad::mouseDown (const juce::MouseEvent& e)
    {
        if (padNumber < 1 || ! services.post)
            return;

        const auto h = (float) juce::jmax (1, getHeight());
        const auto velocity = juce::jlimit (1, 127, juce::roundToInt (1.0f + 126.0f * (1.0f - e.position.y / h)));

        mouseHeld = true;
        heldNote = 35 + padNumber;   // latched: the note-off goes to this note even if the number changes
        light();
        services.post (35 + padNumber, velocity);
    }

    void Pad::mouseUp (const juce::MouseEvent&)
    {
        if (! mouseHeld)
            return;

        const auto note = heldNote;
        mouseHeld = false;
        heldNote = 0;
        repaint();

        if (services.post)
            services.post (note, 0);
    }

    void Pad::paint (juce::Graphics& g)
    {
        const auto& t = theme::themeOf (*this);
        const auto held = isHeld();
        const auto bounds = getLocalBounds().toFloat();

        g.setColour (held ? t.accent : t.key);
        g.fillRoundedRectangle (bounds, t.radiusSmall);

        const auto inner = getLocalBounds().reduced (10, 9);
        const auto numberInk = held ? t.ink : t.keyMuted;

        g.setColour (numberInk);
        g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 11.0f, juce::Font::plain)));
        g.drawText (juce::String (padNumber), inner, juce::Justification::topLeft, false);

        g.setColour (held ? t.ink : t.keyInk);
        g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::plain)));
        g.drawText (labelText(), inner, juce::Justification::bottomLeft, true);

        const auto tag = held ? juce::String ("PLAYING") : arriving ? juce::String ("ARRIVING") : juce::String();

        if (tag.isNotEmpty())
        {
            g.setColour (numberInk);
            g.setFont (juce::Font (juce::FontOptions (9.0f, juce::Font::bold)));
            g.drawText (tag, inner, juce::Justification::topRight, false);
        }

        if (arriving && ! held)
        {
            g.setColour (t.accent);
            g.drawRoundedRectangle (bounds.reduced (1.0f), t.radiusSmall, 2.0f);
        }
    }

    //==========================================================================
    namespace
    {
        class PadGridComponent;

        /** The live grids of each host's services, oldest first (message thread only). The oldest owns the 16 pads; a later
            one is diagnosed and stays empty, so two grids never fight over the pad count. */
        std::map<const PadServices*, std::vector<PadGridComponent*>>& liveGrids()
        {
            static std::map<const PadServices*, std::vector<PadGridComponent*>> grids;
            return grids;
        }

        /** Four by four, placed by each Pad's own number: 13 to 16 on the top row, 1 to 4 on the bottom. */
        class PadGridComponent final : public render::RenderedComponent
        {
        public:
            explicit PadGridComponent (PadServices& s) : services (s)  { liveGrids()[&services].push_back (this); }

            ~PadGridComponent() override
            {
                auto& mine = liveGrids()[&services];
                mine.erase (std::remove (mine.begin(), mine.end(), this), mine.end());

                if (mine.empty())
                    liveGrids().erase (&services);
                else if (auto* next = mine.front(); next != nullptr && wasFirst)
                    render::afterPass (*next, [next] { next->rebuild(); });   // the next grid takes over the pads
            }

            void update (const render::ComponentProps&, const render::RenderContext& ctx) override
            {
                runtime = ctx.runtime;

                if (ctx.streaming && ! streaming)
                    reported.clear();   // a new reply: its problems are its own, even when an earlier reply had the same

                streaming = ctx.streaming;
                markNewest();
                queueReport();
            }

            void setSlotChildren (const juce::String&, const std::vector<juce::Component*>& children) override
            {
                candidates.clear();

                for (auto* c : children)
                    if (auto* pad = dynamic_cast<Pad*> (c))
                    {
                        candidates.emplace_back (pad);
                        pad->onNumberChanged = [safe = juce::Component::SafePointer<PadGridComponent> (this)]
                        {
                            if (safe != nullptr)
                                safe->rebuild();
                        };
                    }

                rebuild();
            }

            int getPreferredHeight (int width) override
            {
                const auto cell = cellSize (width);
                return cell * gridColumns + gapPx * (gridColumns - 1);
            }

            int getPreferredWidth (int maxWidth) override  { return std::min (maxWidth, gridWidthPx); }
            bool keepsWidthInRow() const override  { return true; }   // the mockup's grid is `flex: none`

            // A parent may stretch the grid to its full width (the Panel's root, a stretching Stack); the pads still
            // take only the 452 px at the top-left, as the mockup's `flex: none` grid does.
            void resized() override
            {
                const auto cell = cellSize (getWidth());

                for (auto& slot : slots)
                    if (slot != nullptr)
                    {
                        const auto n = slot->number() - 1;
                        const auto row = gridColumns - 1 - n / gridColumns, col = n % gridColumns;
                        slot->setBounds (col * (cell + gapPx), row * (cell + gapPx), cell, cell);
                    }
            }

        private:
            static int cellSize (int width)
            {
                return juce::jmax (1, (std::min (width, gridWidthPx) - gapPx * (gridColumns - 1)) / gridColumns);
            }

            bool isFirst() const  { return liveGrids()[&services].front() == this; }

            void rebuild()
            {
                std::array<Pad*, padCount> seen {};
                std::vector<Pad*> shown;
                problems.clear();
                wasFirst = isFirst();

                if (! wasFirst)
                    problems.add (secondGridProblem);

                for (auto& c : candidates)
                {
                    auto* pad = c.getComponent();

                    if (pad == nullptr || ! wasFirst)
                        continue;

                    const auto n = pad->number();

                    if (n < 1 || n > padCount)
                        problems.add ("Pad needs a whole number from 1 to " + juce::String (padCount) + "; this one was dropped.");
                    else if (seen[(size_t) (n - 1)] != nullptr)
                        problems.add ("Pad " + juce::String (n) + " is written twice; only the first is shown.");
                    else
                    {
                        seen[(size_t) (n - 1)] = pad;
                        shown.push_back (pad);
                    }
                }

                std::vector<juce::Component*> mount (shown.begin(), shown.end());
                remountSlot (*this, mounted, mount);

                slots.clear();

                for (auto* p : shown)
                    slots.emplace_back (p);

                markNewest();
                resized();
                queueReport();

                if (wasFirst && services.onPadsShown && (int) shown.size() != lastShown)
                {
                    lastShown = (int) shown.size();
                    services.onPadsShown (lastShown);
                }
            }

            /** Only the pad written last is "arriving", and only while the reply is still coming. */
            void markNewest()
            {
                Pad* last = slots.empty() ? nullptr : slots.back().getComponent();

                for (auto& s : slots)
                    if (s != nullptr)
                        s->setArriving (streaming && s.getComponent() == last);
            }

            /** While a reply streams, a half-written statement can read as a real problem (`p10 = Pad(1` is a second
                pad 1), so problems are held back and reported after the first pass that is not streaming, as that pass
                left them. */
            void queueReport()
            {
                if (! streaming && runtime != nullptr)
                    render::afterPass (*this, [this] { reportNew(); });
            }

            /** Each problem is reported once until it goes away. */
            void reportNew()
            {
                if (streaming)
                    return;

                juce::StringArray fresh;

                for (auto& p : problems)
                    if (! reported.contains (p))
                        fresh.add (p);

                reported = problems;

                for (auto& message : fresh)
                {
                    lang::Diagnostic d;
                    d.source = "host";
                    d.code = "runtime-error";
                    d.component = message == secondGridProblem ? "PadGrid" : "Pad";
                    d.message = message;
                    runtime->reportHostDiagnostic (d);
                }
            }

            inline static const juce::String secondGridProblem { "A second PadGrid was ignored; only the first is shown." };

            PadServices& services;
            bool wasFirst = true;   // as of the last rebuild
            lang::Runtime* runtime = nullptr;
            bool streaming = false;
            int lastShown = -1;
            std::vector<juce::Component::SafePointer<Pad>> candidates, slots;
            std::vector<juce::Component::SafePointer<juce::Component>> mounted;
            juce::StringArray problems, reported;   // as the last rebuild found them; as last reported
        };
    }

    //==========================================================================
    void registerPadComponents (render::ComponentRegistry& registry, PadServices& services)
    {
        const auto padSchema = juce::JSON::parse (R"({"type":"object","properties":{"pad":{"type":"integer","minimum":1,"maximum":16},"label":{"type":"string"}},"required":["pad"],"additionalProperties":false})");

        auto gridSchema = juce::JSON::parse (R"({"type":"object","properties":{"pads":{"type":"array","items":{"$ref":"#/$defs/Pad"}}},"required":["pads"],"additionalProperties":false})");

        registry.add ({ "Pad", padSchema,
                        "One drum pad, numbered 1 to 16. It plays its loaded sound when hit. label defaults to that sound's name.",
                        {},
                        [&services] { return std::make_unique<Pad> (services); } });

        registry.add ({ "PadGrid", gridSchema,
                        "A four-by-four grid of Pads, placed by each Pad's number: 13 to 16 on the top row, 1 to 4 on the bottom.",
                        { "pads" },
                        [&services] { return std::make_unique<PadGridComponent> (services); } });
    }
}
