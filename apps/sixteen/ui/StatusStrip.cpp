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
        constexpr int keyHeight = 28, keyGap = 2, keyPad = 12;
        // NOTES.md (Sixteen logo): sixteen-mark.svg sits beside the word. The SVG's own light ground fills ~18% each side
        // and blends into the strip, so only the pad grid (~64% of the square) shows. Tarik (Dec 18): 18 px, then 28 px, read
        // too small. A 36 px square shows an ~23 px grid; a 2 px gap plus the ~6.5 px ground border reads as ~8 px from the word.
        constexpr int markSize = 36, markGap = 2;
        constexpr double meterFloorDb = -60.0;   // ponytail: linear in dB from -60 to 0; a ballistic meter if the bars look jumpy

        const juce::String wordmark { "Sixteen" };
        juce::Font markFont()   { return font (16.0f, 700, -0.2f); }
        juce::Font digitFont()  { return font (16.0f, 400, 0.0f, true); }

        // JUCE 9 parses SVG text with createFromSVGString (createFromSVG(XmlElement) is gone); it never loads external files.
        std::unique_ptr<juce::Drawable> loadMark()
        {
            return juce::Drawable::createFromSVGString (juce::String::fromUTF8 (SixteenBrandData::sixteenmark_svg, SixteenBrandData::sixteenmark_svgSize));
        }

        int widthOf (const juce::Font& f, const juce::String& s)  { return (int) std::ceil (juce::GlyphArrangement::getStringWidth (f, s)); }
        int keyWidth (const juce::String& s)  { return widthOf (font (12.0f, 600), s) + 2 * keyPad; }
    }

    StatusStrip::StatusStrip()
        : mark (loadMark())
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
        const auto right = getWidth() - padX - keyWidth ("Live") - keyGap - keyWidth ("Replay") - gap;
        return { right - width, (getHeight() - displayHeight) / 2, width, displayHeight };
    }

    int StatusStrip::wordX() const  { return padX + markSize + markGap; }

    void StatusStrip::resized()
    {
        auto keys = getLocalBounds().withTrimmedRight (padX).withSizeKeepingCentre (getWidth() - 2 * padX, keyHeight);
        replay.setBounds (keys.removeFromRight (keyWidth ("Replay")));
        keys.removeFromRight (keyGap);
        live.setBounds (keys.removeFromRight (keyWidth ("Live")));

        const auto statusX = wordX() + widthOf (markFont(), wordmark) + gap + square + statusGap;
        status.setBounds (statusX, 0, juce::jmax (0, displayArea().getX() - gap - statusX), getHeight());
    }

    void StatusStrip::paint (juce::Graphics& g)
    {
        const auto& t = openui::theme::themeOf (*this);
        g.fillAll (t.ground);
        g.setColour (t.hairline);
        g.fillRect (0, getHeight() - 1, getWidth(), 1);   // border-bottom: 1px solid var(--hair)

        if (mark != nullptr)
            mark->drawWithin (g, juce::Rectangle<float> ((float) padX, (float) (getHeight() - markSize) / 2.0f, (float) markSize, (float) markSize),
                              juce::RectanglePlacement::centred, 1.0f);

        g.setColour (t.ink);
        g.setFont (markFont());
        const auto markWidth = widthOf (markFont(), wordmark);
        g.drawText (wordmark, wordX(), 0, markWidth, getHeight(), juce::Justification::centredLeft, false);

        // The status square: filled accent while streaming, else a 1.5 px muted outline (.led).
        const auto led = juce::Rectangle<float> ((float) (wordX() + markWidth + gap), (float) (getHeight() - square) / 2.0f, (float) square, (float) square);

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
