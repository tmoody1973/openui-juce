#include "StatusStrip.h"

#include <SixteenBrandData.h>

namespace sixteen::ui
{
    namespace
    {
        // docs/mockups/light/1-empty.html: .strip (padding 0 24, gap 16), .status (gap 8), .display (32 px, padding 0 10,
        // gap 12), .meter (96 px, two 4 px bars 3 px apart), .k (28 px, 2 px between keys).
        constexpr int padX = 24, gap = 16, statusGap = 8, square = 8;
        constexpr int displayHeight = 32, displayPad = 10, displayGap = 12, meterWidth = 96, bar = 4, barGap = 3;
        constexpr int keyHeight = 28, keyGap = 2, keyPad = 12, apiKeyGap = 8;   // Key stands apart from the Live | Replay pair
        // NOTES.md (Sixteen logo, Dec 18): sixteen-lockup.svg (mark + wordmark) replaces the typed word. The SVG is 3000 x 1000
        // with a light ground; only its content box (x 250..2750, y 254..715) is drawn, and the 4 x 4 grid inside is 430 units
        // tall, shown 29 px tall (Tarik).
        constexpr float lockupX = 250.0f, lockupY = 254.0f, lockupW = 2500.0f, lockupH = 461.0f, gridUnits = 430.0f, gridPx = 29.0f;
        constexpr float lockupScale = gridPx / gridUnits;
        constexpr double meterFloorDb = -60.0;   // ponytail: linear in dB from -60 to 0; a ballistic meter if the bars look jumpy

        juce::Font digitFont()  { return font (16.0f, 400, 0.0f, true); }

        // JUCE 9 parses SVG text with createFromSVGString (createFromSVG(XmlElement) is gone); it never loads external files.
        std::unique_ptr<juce::Drawable> loadLockup()
        {
            return juce::Drawable::createFromSVGString (juce::String::fromUTF8 (SixteenBrandData::sixteenlockup_svg, SixteenBrandData::sixteenlockup_svgSize));
        }

        int widthOf (const juce::Font& f, const juce::String& s)  { return (int) std::ceil (juce::GlyphArrangement::getStringWidth (f, s)); }
        int keyWidth (const juce::String& s)  { return widthOf (font (12.0f, 600), s) + 2 * keyPad; }
    }

    StatusStrip::StatusStrip()
        : lockup (loadLockup())
    {
        status.setFont (font (12.0f));
        status.setJustificationType (juce::Justification::centredLeft);
        status.setBorderSize ({});
        status.setText ("Idle", juce::dontSendNotification);
        addAndMakeVisible (status);

        live.setClickingTogglesState (false);
        replay.setClickingTogglesState (false);
        live.onClick = [this] { if (onLive != nullptr) onLive(); };
        replay.onClick = [this] { if (onReplay != nullptr) onReplay(); };
        apiKey.setClickingTogglesState (false);
        apiKey.onClick = [this] { if (onKey != nullptr) onKey(); };
        addAndMakeVisible (apiKey);
        addAndMakeVisible (live);
        addAndMakeVisible (replay);
        setLive (false);
        lookAndFeelChanged();
    }

    void StatusStrip::lookAndFeelChanged()
    {
        status.setColour (juce::Label::textColourId, openui::theme::themeOf (*this).ink);
    }

    // sendNotificationSync: only a listener of the label hears it (no one in the product; tests watch every status). It runs
    // inside a reconcile pass when the controller reports from one, so a listener must not touch the Panel.
    void StatusStrip::setStatus (bool isStreaming, const juce::String& text)
    {
        if (streaming != isStreaming)
        {
            streaming = isStreaming;
            repaint();
        }

        status.setText (text, juce::sendNotificationSync);
    }

    void StatusStrip::setTempo (double bpm)
    {
        const auto text = juce::String (juce::roundToInt (bpm));

        if (text != tempo)
        {
            tempo = text;
            repaint (displayArea());
        }
    }

    void StatusStrip::setMeter (double leftDb, double rightDb)
    {
        const auto fraction = [] (double db) { return (float) juce::jlimit (0.0, 1.0, (db - meterFloorDb) / -meterFloorDb); };
        const std::array<float, 2> next { fraction (leftDb), fraction (rightDb) };

        if (next != meter)
        {
            meter = next;
            repaint (displayArea());
        }
    }

    void StatusStrip::setLive (bool isLive)
    {
        live.setToggleState (isLive, juce::dontSendNotification);
        replay.setToggleState (! isLive, juce::dontSendNotification);
    }

    juce::Rectangle<int> StatusStrip::displayArea() const
    {
        const auto tempoWidth = widthOf (digitFont(), "888");
        const auto width = displayPad + tempoWidth + displayGap + widthOf (tinyFont(), "BPM") + displayGap + 1 + displayGap
                           + widthOf (tinyFont(), "OUT") + displayGap + meterWidth + displayPad;
        const auto right = getWidth() - padX - keyWidth ("Key") - apiKeyGap - keyWidth ("Live") - keyGap - keyWidth ("Replay") - gap;
        return { right - width, (getHeight() - displayHeight) / 2, width, displayHeight };
    }

    juce::Rectangle<float> StatusStrip::lockupArea() const
    {
        const auto w = lockupW * lockupScale, h = lockupH * lockupScale;
        return { (float) padX, ((float) getHeight() - h) / 2.0f, w, h };
    }

    int StatusStrip::ledX() const  { return (int) std::ceil (lockupArea().getRight()) + gap; }

    void StatusStrip::resized()
    {
        auto keys = getLocalBounds().withTrimmedRight (padX).withSizeKeepingCentre (getWidth() - 2 * padX, keyHeight);
        replay.setBounds (keys.removeFromRight (keyWidth ("Replay")));
        keys.removeFromRight (keyGap);
        live.setBounds (keys.removeFromRight (keyWidth ("Live")));
        keys.removeFromRight (apiKeyGap);
        apiKey.setBounds (keys.removeFromRight (keyWidth ("Key")));

        const auto statusX = ledX() + square + statusGap;
        status.setBounds (statusX, 0, juce::jmax (0, displayArea().getX() - gap - statusX), getHeight());
    }

    void StatusStrip::paint (juce::Graphics& g)
    {
        const auto& t = openui::theme::themeOf (*this);
        g.fillAll (t.ground);
        g.setColour (t.hairline);
        g.fillRect (0, getHeight() - 1, getWidth(), 1);   // border-bottom: 1px solid var(--hair)

        if (lockup != nullptr)
        {
            // Map the content box (not the whole viewBox) onto lockupArea() and clip to it, so the ground border is not drawn.
            const auto area = lockupArea();
            juce::Graphics::ScopedSaveState saved (g);
            g.reduceClipRegion (area.getSmallestIntegerContainer());
            lockup->draw (g, 1.0f, juce::AffineTransform::translation (-lockupX, -lockupY)
                                       .scaled (lockupScale).translated (area.getX(), area.getY()));
        }

        // The status square: filled accent while streaming, else a 1.5 px muted outline (.led).
        const auto led = juce::Rectangle<float> ((float) ledX(), (float) (getHeight() - square) / 2.0f, (float) square, (float) square);

        if (streaming)
        {
            g.setColour (t.accent);
            g.fillRect (led);
        }
        else
        {
            g.setColour (t.muted);
            g.drawRect (led.reduced (0.75f), 1.5f);
        }

        // The display: tempo in mono digits over faint unlit 8s, BPM, a divider, OUT and the two meter bars.
        const auto display = displayArea();
        g.setColour (t.display);
        g.fillRoundedRectangle (display.toFloat(), t.radiusMedium);

        auto x = display.getX() + displayPad;
        const auto tempoWidth = widthOf (digitFont(), "888");
        g.setFont (digitFont());
        g.setColour (t.segOff);
        g.drawText ("888", x, display.getY(), tempoWidth, displayHeight, juce::Justification::centredRight, false);
        g.setColour (t.displayInk);
        g.drawText (tempo, x, display.getY(), tempoWidth, displayHeight, juce::Justification::centredRight, false);
        x += tempoWidth + displayGap;

        const auto tiny = [&] (const juce::String& s)
        {
            const auto w = widthOf (tinyFont(), s);
            g.setColour (t.displayDim);
            g.setFont (tinyFont());
            g.drawText (s, x, display.getY(), w, displayHeight, juce::Justification::centredLeft, false);
            x += w + displayGap;
        };

        tiny ("BPM");
        g.setColour (t.segOff);
        g.fillRect (x, display.getCentreY() - 9, 1, 18);
        x += 1 + displayGap;
        tiny ("OUT");

        const auto barsTop = display.getCentreY() - (2 * bar + barGap) / 2;

        for (int channel = 0; channel < 2; ++channel)
        {
            const auto track = juce::Rectangle<int> (x, barsTop + channel * (bar + barGap), meterWidth, bar);
            g.setColour (t.segOff);
            g.fillRect (track);
            g.setColour (t.meter);
            g.fillRect (track.withWidth (juce::roundToInt (meter[(size_t) channel] * (float) meterWidth)));
        }
    }
}
