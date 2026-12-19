#include "MasterCard.h"
#include "SignalPathPanel.h"

namespace sixteen::ui
{
    namespace
    {
        // docs/mockups/light/4-rack.png at 1x: 14 px padding; the tiny title; a 44 px dial with VOLUME under it; a 128 x 30 black
        // display 76 px in, L / R under it; the 32 x 18 limiter switch and its label; then the slots line and the hint, 13 px muted
        // on 19 px lines.
        constexpr int pad = 14, titleLine = 14, dialSize = 44, dialTop = 39, captionTop = 91, captionLine = 12,
                      meterLeft = 76, meterTop = 46, meterWidth = 128, meterHeight = 30, bar = 4, barGap = 3,
                      switchTop = 116, switchWidth = 32, switchHeight = 18, switchLabelGap = 10, textTop = 146;
        constexpr float bodyLine = 19.0f;
        constexpr double meterFloorDb = -60.0;   // as the status strip's OUT meter: linear in dB from -60 to 0
        constexpr float startDeg = 135.0f, sweepDeg = 270.0f;   // the Knob's dial: 270 degrees from 7:30

        juce::Point<float> onCircle (float cx, float cy, float radius, float svgDeg)
        {
            const auto a = juce::degreesToRadians (svgDeg);
            return { cx + radius * std::cos (a), cy + radius * std::sin (a) };
        }
    }

    MasterCard::Dial::Dial()
    {
        setSliderStyle (RotaryHorizontalVerticalDrag);
        setTextBoxStyle (NoTextBox, false, 0, 0);
        setRotaryParameters (juce::degreesToRadians (startDeg + 90.0f), juce::degreesToRadians (startDeg + 90.0f + sweepDeg), true);
    }

    /** The Knob component's dial (Knob.cpp), drawn here because this one is bound by an attachment, not by the Panel. */
    void MasterCard::Dial::paint (juce::Graphics& g)
    {
        const auto& t = openui::theme::themeOf (*this);
        const auto c = (float) juce::jmin (getWidth(), getHeight()) * 0.5f, r = c - 3.0f;
        const auto endDeg = startDeg + sweepDeg * (float) valueToProportionOfLength (getValue());

        const auto arc = [&] (float toDeg, float width, juce::Colour colour)
        {
            juce::Path p;
            p.addCentredArc (c, c, r, r, 0.0f, juce::degreesToRadians (startDeg + 90.0f), juce::degreesToRadians (toDeg + 90.0f), true);
            g.setColour (colour);
            g.strokePath (p, juce::PathStrokeType (width));
        };

        arc (startDeg + sweepDeg, 2.0f, t.hairline);
        arc (endDeg, 2.5f, t.key);
        g.setColour (t.key);
        g.fillEllipse (juce::Rectangle<float> (2.0f * (r - 6.0f), 2.0f * (r - 6.0f)).withCentre ({ c, c }));
        g.setColour (t.keyInk);
        g.drawLine ({ onCircle (c, c, r - 15.0f, endDeg), onCircle (c, c, r - 9.0f, endDeg) }, 2.0f);
    }

    /** The mockup's square switch: a graphite body with a light square thumb, right when on. */
    void MasterCard::Switch::paintButton (juce::Graphics& g, bool, bool)
    {
        const auto& t = openui::theme::themeOf (*this);
        const auto body = getLocalBounds().toFloat();
        g.setColour (t.key);
        g.fillRoundedRectangle (body, t.radiusSmall);
        const auto thumb = body.reduced (2.0f).withWidth (body.getHeight() - 4.0f);
        g.setColour (t.field);
        g.fillRoundedRectangle (getToggleState() ? thumb.withRightX (body.getRight() - 2.0f) : thumb, 1.0f);
    }

    MasterCard::MasterCard (juce::AudioProcessorValueTreeState& state)
        : volumeLink (state, "master_volume", dial), limiterLink (state, "master_limiter", limiterSwitch)
    {
        dial.setTitle ("Volume");
        limiterSwitch.setTitle ("Limiter");
        addAndMakeVisible (dial);
        addAndMakeVisible (limiterSwitch);
    }

    MasterCard::~MasterCard() = default;

    void MasterCard::setSlotsInUse (int n)
    {
        if (n != slots)
        {
            slots = n;
            repaint();
        }
    }

    void MasterCard::setMeter (double leftDb, double rightDb)
    {
        const auto fraction = [] (double db) { return (float) juce::jlimit (0.0, 1.0, (db - meterFloorDb) / -meterFloorDb); };
        const std::array<float, 2> next { fraction (leftDb), fraction (rightDb) };

        if (next != meter)
        {
            meter = next;
            repaint (meterArea());
        }
    }

    juce::String MasterCard::slotsText() const
    {
        return juce::String (slots) + " of " + juce::String (totalSlots) + " device slots in use.";
    }

    juce::Rectangle<int> MasterCard::meterArea() const
    {
        return { meterLeft, meterTop, juce::jmin (meterWidth, getWidth() - meterLeft - pad), meterHeight };
    }

    void MasterCard::resized()
    {
        dial.setBounds (pad, dialTop, dialSize, dialSize);
        limiterSwitch.setBounds (pad, switchTop, switchWidth, switchHeight);
    }

    void MasterCard::paint (juce::Graphics& g)
    {
        const auto& t = openui::theme::themeOf (*this);
        const auto bounds = getLocalBounds().toFloat();
        g.setColour (t.panel);
        g.fillRoundedRectangle (bounds, t.radiusLarge);
        g.setColour (t.hairline);
        g.drawRoundedRectangle (bounds.reduced (0.5f), t.radiusLarge, 1.0f);

        g.setColour (t.muted);
        g.setFont (tinyFont());
        g.drawText ("MASTER", pad, pad, getWidth() - 2 * pad, titleLine, juce::Justification::centredLeft, false);

        g.setColour (t.ink);
        g.drawText ("VOLUME", pad, captionTop, meterLeft - pad, captionLine, juce::Justification::centredLeft, false);
        g.drawText ("LIMITER", pad + switchWidth + switchLabelGap, switchTop, getWidth() - 2 * pad, switchHeight, juce::Justification::centredLeft, false);
        g.setColour (t.muted);
        g.drawText ("L / R", meterLeft, meterTop + meterHeight + 6, meterWidth, captionLine, juce::Justification::centredLeft, false);

        // The output meter in a black display: two bars, track then level.
        const auto display = meterArea();
        g.setColour (t.display);
        g.fillRoundedRectangle (display.toFloat(), t.radiusMedium);
        const auto inner = display.reduced (8, 0);
        const auto barsTop = display.getCentreY() - (2 * bar + barGap) / 2;

        for (int channel = 0; channel < 2; ++channel)
        {
            const auto track = juce::Rectangle<int> (inner.getX(), barsTop + channel * (bar + barGap), inner.getWidth(), bar);
            g.setColour (t.segOff);
            g.fillRect (track);
            g.setColour (t.meter);
            g.fillRect (track.withWidth (juce::roundToInt (meter[(size_t) channel] * (float) inner.getWidth())));
        }

        const auto body = font (13.0f);
        const auto area = juce::Rectangle<int> (pad, textTop, getWidth() - 2 * pad, juce::jmax (0, getHeight() - textTop - pad));
        g.setColour (t.muted);
        g.setFont (body);
        g.drawMultiLineText (slotsText() + " Reorder a device to change where it sits in the chain.", area.getX(),
                             area.getY() + juce::roundToInt ((bodyLine + body.getAscent() - body.getDescent()) / 2.0f), area.getWidth(),
                             juce::Justification::left, bodyLine - body.getHeight());
    }
}
