#pragma once

#include "Look.h"

namespace sixteen
{
    /** The words of a reply, as the person should read them (Task 12c): every line of its content that is not part of a
        statement, joined with spaces. Code-fence lines (```, ```openui) are dropped first. Statements are found by the
        renderer's own splitter (spec 1.4), so what counts as code here is what the parser reads as code; the reply itself
        reaches the Panel unchanged. */
    inline juce::String replyWords (const juce::String& reply)
    {
        juce::StringArray kept;

        for (const auto& line : juce::StringArray::fromLines (openui::transport::parseStoredMessage (reply).content))
            if (! line.trimStart().startsWith ("```"))
                kept.add (line);

        const auto text = openui::lang::toU32 (kept.joinIntoString ("\n"));
        juce::StringArray words;

        for (const auto& span : openui::lang::splitStatements (text, true))
            if (! openui::lang::startsStatement (text, (size_t) span.begin, (size_t) span.end))
                words.add (openui::lang::fromU32 (text.data() + span.begin, (size_t) (span.end - span.begin)).trim());

        words.removeEmptyStrings();
        return words.joinIntoString (" ");
    }
}

namespace sixteen::ui
{
    /** The model's words from the last reply, in the window's own type, under the panel (Task 12c). At most three lines; a
        longer text ends in an ellipsis and the whole of it is the tooltip. Empty: hidden. */
    class ReplyWords final : public juce::Component,
                             public juce::SettableTooltipClient
    {
    public:
        static constexpr int maxLines = 3;

        void setText (const juce::String& t)
        {
            words = t;
            setTooltip (t);
            setVisible (t.isNotEmpty());
            repaint();
        }

        juce::String text() const  { return words; }

        /** Lines the text takes at `width`, capped at maxLines. */
        int lineCount (int width) const
        {
            if (words.isEmpty() || width <= 0)
                return 0;

            juce::AttributedString s (words);
            s.setFont (face());
            juce::TextLayout layout;
            layout.createLayout (s, (float) width);
            return juce::jmin (maxLines, layout.getNumLines());
        }

        int preferredHeight (int width) const  { return (int) std::ceil (face().getHeight() * (float) lineCount (width)); }

        void paint (juce::Graphics& g) override
        {
            g.setColour (openui::theme::themeOf (*this).ink);
            g.setFont (face());
            g.drawFittedText (words, getLocalBounds(), juce::Justification::topLeft, maxLines, 1.0f);   // the last line ends in "..." when cut
        }

    private:
        static juce::Font face()  { return font (13.0f); }

        juce::String words;
    };

    /** The window's own tooltips (the model's words), drawn inside the window. A component in the Panel is left to the
        Panel's own tooltip window (openui::render::PanelTooltips), so no tip is drawn twice. */
    class WindowTips final : public juce::TooltipWindow
    {
    public:
        WindowTips (juce::Component& window, const juce::Component& panelToSkip)  : juce::TooltipWindow (&window), panel (panelToSkip) {}

        juce::String getTipFor (juce::Component& c) override
        {
            return openui::render::PanelTooltips::covers (panel, c) ? juce::String() : juce::TooltipWindow::getTipFor (c);
        }

    private:
        const juce::Component& panel;
    };
}
