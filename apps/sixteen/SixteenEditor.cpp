#include "SixteenEditor.h"
#include "SixteenProcessor.h"

namespace
{
    // Palette from CLAUDE.md section 4.4 and docs/mockups.
    const juce::Colour ground { 0xff121314 };
    const juce::Colour type   { 0xfff3efe8 };
}

SixteenEditor::SixteenEditor (SixteenProcessor& p) : AudioProcessorEditor (p)
{
    setSize (1200, 800);
}

void SixteenEditor::paint (juce::Graphics& g)
{
    g.fillAll (ground);
    g.setColour (type);
    g.setFont (juce::FontOptions (28.0f));
    g.drawText ("SIXTEEN", getLocalBounds().removeFromTop (96).withTrimmedLeft (48),
                juce::Justification::centredLeft);
}
