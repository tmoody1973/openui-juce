#include "SixteenEditor.h"
#include "SixteenProcessor.h"

namespace
{
    // Palette from CLAUDE.md section 4.4 and docs/mockups.
    const juce::Colour ground { 0xff121314 };
    const juce::Colour type   { 0xfff3efe8 };
}

SixteenEditor::SixteenEditor (SixteenProcessor& p) : SixteenEditor (p, productionSeams (p)) {}

SixteenEditor::SixteenEditor (SixteenProcessor& p, Seams s) : AudioProcessorEditor (p), seams (std::move (s))
{
    if (seams.padKeysActive)
    {
        padKeys = std::make_unique<sixteen::PadKeys> (seams.post);
        setWantsKeyboardFocus (true);
    }

    setSize (1200, 800);
}

// A key still held when the editor goes away must not leave its pad stuck on.
SixteenEditor::~SixteenEditor()
{
    if (padKeys != nullptr)
        padKeys->releaseAll();
}

SixteenEditor::Seams SixteenEditor::productionSeams (SixteenProcessor& p)
{
    return { p.wrapperType == juce::AudioProcessor::wrapperType_Standalone,
             [] { return dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr; },
             [&p] (int note, int velocity) { p.getEngine().postNote (note, velocity); } };
}

bool SixteenEditor::padKeysCanHandleKeys() const
{
    return padKeys != nullptr && ! (seams.textFieldHasFocus && seams.textFieldHasFocus());
}

bool SixteenEditor::keyPressed (const juce::KeyPress& key)
{
    return padKeysCanHandleKeys() && padKeys->keyPressed (key);
}

bool SixteenEditor::keyStateChanged (bool)
{
    if (padKeys != nullptr)
        padKeys->keyStateChanged();

    return false;   // never consume: other components still see the key state
}

void SixteenEditor::focusLost (FocusChangeType)
{
    if (padKeys != nullptr)
        padKeys->releaseAll();
}

// Only with a real window: grabbing focus on an editor with no peer does nothing useful.
void SixteenEditor::grabFocusIfShown()
{
    if (padKeys != nullptr && isShowing() && getPeer() != nullptr)
        grabKeyboardFocus();
}

void SixteenEditor::parentHierarchyChanged() { grabFocusIfShown(); }
void SixteenEditor::visibilityChanged() { grabFocusIfShown(); }

void SixteenEditor::paint (juce::Graphics& g)
{
    g.fillAll (ground);
    g.setColour (type);
    g.setFont (juce::FontOptions (28.0f));
    g.drawText ("SIXTEEN", getLocalBounds().removeFromTop (96).withTrimmedLeft (48),
                juce::Justification::centredLeft);
}
