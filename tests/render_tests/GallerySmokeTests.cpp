#include "GalleryWindow.h"
#include "FormTestHarness.h"

using namespace openui;
using namespace openui::formtest;

namespace
{
    void galleryWait (gallery::GalleryWindow& window)
    {
        const auto deadline = juce::Time::getMillisecondCounter() + 10000;

        while (! window.isStreamFinished() && juce::Time::getMillisecondCounter() < deadline)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    }
}

// Task 12, design 6.13 (now the gallery, M4 task 1): the gallery app streams its sample form into a Panel. At 1,000 characters
// per second the stream ends in about a second; the Panel then has a root and no parse-failed.
struct GallerySmokeTests : juce::UnitTest
{
    GallerySmokeTests() : juce::UnitTest ("Gallery smoke", "render") {}

    void runTest() override
    {
        beginTest ("sampleFormStreamsToARoot");
        {
            gallery::GalleryWindow window (1000);
            window.setSize (900, 700);

            const auto deadline = juce::Time::getMillisecondCounter() + 10000;

            while (! window.isStreamFinished() && juce::Time::getMillisecondCounter() < deadline)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);

            expect (window.isStreamFinished(), "the stream ended within 10 seconds");

            auto& panel = window.getPanel();
            panel.flushForTesting();

            expect (panel.reconciler().find ("root") != nullptr, "the Panel has a root control");
            expect (panel.reconciler().find ("contact") != nullptr, "the form arrived");

            for (const auto& d : panel.diagnostics())
                expect (d.code != "parse-failed", "no parse-failed diagnostic");
        }

        beginTest ("restartStreamsAgain");
        {
            gallery::GalleryWindow window (1000);
            window.setSize (900, 700);

            const auto wait = [&]
            {
                const auto deadline = juce::Time::getMillisecondCounter() + 10000;

                while (! window.isStreamFinished() && juce::Time::getMillisecondCounter() < deadline)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            };

            wait();
            window.restart();
            expect (! window.isStreamFinished(), "restart starts a new stream");
            wait();
            expect (window.isStreamFinished(), "the second stream ended");
            window.getPanel().flushForTesting();
            expect (window.getPanel().reconciler().find ("root") != nullptr, "root after restart");
        }

        beginTest ("restartIsACleanSlate: typed text and variables do not survive Restart (m3-rulings.md Ruling 26)");
        {
            gallery::GalleryWindow window (1000);
            galleryWait (window);

            auto* editor = fmEditor (window.getPanel().reconciler().find ("nameInput"));
            expect (editor != nullptr, "the Name input exists");

            if (editor != nullptr)
            {
                editor->insertTextAtCaret ("Tarik");
                fmPump();
                window.getPanel().flushForTesting();
                expectEquals (window.getPanel().runtime().store().get ("$name").toString(), juce::String ("Tarik"));
            }

            window.restart();
            galleryWait (window);
            window.getPanel().flushForTesting();

            expectEquals (window.getPanel().runtime().store().get ("$name").toString(), juce::String(), "$name is the declared default again");
            expect (! juce::JSON::toString (window.getPanel().runtime().store().formState ("contact")).contains ("Tarik"), "formState carries no typed value");

            if (auto* fresh = fmEditor (window.getPanel().reconciler().find ("nameInput")))
                expectEquals (fresh->getText(), juce::String(), "the Name field is empty");
            else
                expect (false, "the Name input exists after Restart");
        }

        beginTest ("openLeavesNoVariablesFromTheFirstProgram");
        {
            gallery::GalleryWindow window (1000);
            galleryWait (window);
            expect (! window.getPanel().runtime().store().get ("$volume").isVoid(), "the sample set $volume");

            auto file = juce::File::createTempFile (".oui");
            file.replaceWithText ("root = TextContent($other)\n$other = \"second\"\n");
            window.openFile (file);
            galleryWait (window);
            window.getPanel().flushForTesting();
            file.deleteFile();

            expect (window.getPanel().runtime().store().get ("$volume").isVoid(), "$volume from the first program is gone");
            expect (window.getPanel().runtime().store().get ("$name").isVoid(), "$name from the first program is gone");
            expectEquals (window.getPanel().runtime().store().get ("$other").toString(), juce::String ("second"));
        }

        beginTest ("openOfAMissingFileLogsAndKeepsTheOldProgram");
        {
            gallery::GalleryWindow window (1000);
            galleryWait (window);
            window.openFile (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("openui-no-such-file.oui"));
            expect (window.getLogText().contains ("could not read"), "the log says so");
            expect (window.isStreamFinished(), "no new stream started");
        }

        beginTest ("listHoldsTheSamplesThenTheFixtures");
        {
            gallery::GalleryWindow window (1000);
            const auto samples = gallery::componentSamples().size();
            expectEquals (window.getNumEntries(), (int) (samples + gallery::fixtureEntries().size()));
            expect (! window.getEntry (0).isFixture, "the first entry is a sample");
            expect (window.getEntry (window.getNumEntries() - 1).isFixture, "the last entry is a fixture");
            galleryWait (window);
        }

        beginTest ("choosingAnEntryStreamsItThenAppliesItsFollowUpEdit");
        {
            gallery::GalleryWindow window (1000);
            window.setSize (1140, 700);
            galleryWait (window);
            int index = -1;

            for (int i = 0; i < window.getNumEntries() && index < 0; ++i)
                if (window.getEntry (i).followUpEdit.isNotEmpty())
                    index = i;

            expect (index >= 0, "some fixture has a follow-up edit");
            window.showEntry (index);
            expect (! window.isStreamFinished(), "a new stream started");
            galleryWait (window);
            expect (window.isStreamFinished(), "it ended");
            expect (window.getLogText().contains (window.getEntry (index).title), "the log names the entry");

            for (const auto& d : window.getPanel().diagnostics())
                expect (d.code != "parse-failed", "no parse-failed diagnostic");

            window.showEntry (-1);
            window.showEntry (window.getNumEntries());   // out of range: nothing happens, no crash
        }

        beginTest ("toolsAnswerToolNotFound: a Query and a Mutation");
        {
            gallery::GalleryWindow window (1000, "root = Stack([b])\n"
                                                 "q = Query(\"nope\", {}, {})\n"
                                                 "m = Mutation(\"nope\", {})\n"
                                                 "b = Button(\"Go\", @Run(m), \"primary\")\n");
            galleryWait (window);
            fmFind<juce::Button> (window.getPanel().reconciler().find ("b"))->triggerClick();
            fmPump();
            window.getPanel().flushForTesting();

            bool query = false, mutation = false;

            for (const auto& d : window.getPanel().diagnostics())
            {
                if (d.code == "tool-not-found" && d.source == "query")     query = true;
                if (d.code == "tool-not-found" && d.source == "mutation")  mutation = true;
            }

            expect (query, "the Query reports tool-not-found");
            expect (mutation, "the Mutation reports tool-not-found");
        }

        beginTest ("chromeIsReadable: toolbar, number box, buttons, list and log text are at least 4.5:1 on what is painted behind");
        {
            // Task 6p. GalleryWindow paints nothing of its own: in the app the DocumentWindow's background shows through
            // (Main.cpp passes juce::Colours::lightgrey), so a transparent snapshot pixel is composited over that.
            gallery::GalleryWindow window (1000);
            galleryWait (window);
            const auto image = window.createComponentSnapshot (window.getLocalBounds(), true, 1.0f);
            const auto shown = [&] (juce::Point<int> p)  { return juce::Colours::lightgrey.overlaidWith (image.getPixelAt (p.x, p.y)); };
            const auto check = [this] (const juce::String& what, juce::Colour text, juce::Colour ground)
            {
                const auto ratio = fmContrast (text, ground);
                logMessage (what + ": " + text.toDisplayString (true) + " on " + ground.toDisplayString (false) + " = "
                            + juce::String (ratio, 2) + ":1");
                expect (ratio >= 4.5, what + " is " + juce::String (ratio, 2) + ":1, under 4.5:1");
            };
            int toolbarTexts = 0;

            for (auto* c : window.getChildren())
            {
                const auto r = c->getBounds();

                if (auto* label = dynamic_cast<juce::Label*> (c))
                {
                    check ("label \"" + label->getText() + "\"", label->findColour (juce::Label::textColourId), shown (r.getTopLeft() + juce::Point<int> (1, 1)));
                    ++toolbarTexts;
                }
                else if (auto* slider = dynamic_cast<juce::Slider*> (c))
                {
                    for (auto* box : slider->getChildren())
                        if (auto* value = dynamic_cast<juce::Label*> (box))
                        {
                            const auto at = window.getLocalArea (value, value->getLocalBounds());
                            check ("number box \"" + value->getText() + "\"", value->findColour (juce::Label::textColourId),
                                   shown (at.getTopLeft() + juce::Point<int> (2, 2)));
                            ++toolbarTexts;
                        }
                }
                else if (auto* button = dynamic_cast<juce::TextButton*> (c))
                {
                    check ("button \"" + button->getButtonText() + "\"", button->findColour (juce::TextButton::textColourOffId),
                           shown ({ r.getX() + 4, r.getCentreY() }));
                }
                else if (auto* log = dynamic_cast<juce::TextEditor*> (c))
                {
                    check ("log", log->findColour (juce::TextEditor::textColourId), shown (r.getTopLeft() + juce::Point<int> (2, 2)));
                }
                else if (auto* list = dynamic_cast<juce::ListBox*> (c))
                {
                    const auto ground = list->findColour (juce::ListBox::backgroundColourId);   // paintListBoxItem's colours
                    const auto ink = window.getLookAndFeel().findColour (juce::Label::textColourId);
                    check ("list sample", ink, ground);
                    check ("list fixture", ink.withMultipliedAlpha (0.75f), ground);
                }
            }

            expectEquals (toolbarTexts, 2);   // "Characters per second" and the speed number box
        }
    }
};

static GallerySmokeTests gallerySmokeTests;
