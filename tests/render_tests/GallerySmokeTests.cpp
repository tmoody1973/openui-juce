#include "GalleryWindow.h"
#include "SwatchSheet.h"
#include "FormTestHarness.h"
#include "DefaultRun.h"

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

        // Task 0.8: the toolbar's theme button cycles Light, Dark, High contrast and back, and the Panel follows each press.
        beginTest ("themeButtonCyclesThreeThemes");
        {
            gallery::GalleryWindow window (1000);
            galleryWait (window);
            auto& button = window.getThemeButton();
            const std::array<theme::Theme, 3> order { theme::Theme::light, theme::Theme::dark, theme::Theme::highContrast };
            juce::StringArray texts;

            for (int press = 0; press < 4; ++press)
            {
                const auto expected = order[(size_t) (press % 3)];
                expect (window.getPanel().theme() == expected, "press " + juce::String (press) + ": the Panel is on the expected theme");
                expect (window.galleryTheme() == expected, "press " + juce::String (press) + ": the window reports the theme");
                expect (&theme::themeOf (window.getPanel()) == &theme::tokensFor (expected), "press " + juce::String (press) + ": the controls read that theme's tokens");
                texts.add (button.getButtonText());
                button.triggerClick();
                fmPump();
            }

            expect (texts[0] == texts[3], "the label comes round again");
            expect (texts[0] != texts[1] && texts[1] != texts[2] && texts[0] != texts[2], "each theme has its own label: " + texts.joinIntoString (" | "));
            expect (texts[2].containsIgnoreCase ("contrast"), "the third is High contrast");
        }

        // Final review M-2: the window behind the gallery shows while it resizes, so it takes the theme's ground, not a fixed grey.
        beginTest ("windowGroundFollowsTheTheme");
        {
            gallery::GalleryWindow window (1000);
            galleryWait (window);
            juce::DocumentWindow host ("host", theme::tokensFor (theme::Theme::highContrast).ink, 0);   // any colour that is no theme's ground
            host.setContentNonOwned (&window, true);
            expect (host.getBackgroundColour() == theme::tokensFor (theme::Theme::light).ground, "the host opens on the light ground");

            for (const auto expected : { theme::Theme::dark, theme::Theme::highContrast, theme::Theme::light })
            {
                window.getThemeButton().triggerClick();
                fmPump();
                expect (host.getBackgroundColour() == theme::tokensFor (expected).ground,
                        "after a press the host is on the " + theme::folderName (expected) + " ground");
            }

            host.clearContentComponent();
        }

        // The theme belongs to the window, not to the Panel: a new entry builds a new Panel (Ruling 26) and it opens on the same theme.
        beginTest ("themeSurvivesEntryRestart");
        {
            gallery::GalleryWindow window (1000);
            galleryWait (window);
            for (int press = 0; press < 2; ++press)
            {
                window.getThemeButton().triggerClick();   // posts a command message: pump to deliver it
                fmPump();
            }

            expect (window.getPanel().theme() == theme::Theme::highContrast, "two presses reach high contrast");

            window.showEntry (0);
            galleryWait (window);
            expect (window.getPanel().theme() == theme::Theme::highContrast, "a chosen entry opens on high contrast");
            expect (&theme::themeOf (window.getPanel()) == &theme::tokensFor (theme::Theme::highContrast), "its controls read the high-contrast tokens");

            window.restart();
            galleryWait (window);
            expect (window.getPanel().theme() == theme::Theme::highContrast, "Restart keeps it");

            window.getThemeButton().triggerClick();
            fmPump();
            window.showEntry (window.getNumEntries() - 1);
            galleryWait (window);
            expect (window.getPanel().theme() == theme::Theme::light, "after the third press the next entry opens on light");
        }

        // A plain run of render_tests skips the "snapshots" category (the contact sheet writes pictures for a person), and Main.cpp
        // runs exactly this list. `--test "<name>"` still runs any test by name.
        beginTest ("defaultRunSkipsSnapshotCategory");
        {
            int registered = 0, snapshots = 0, inRun = 0, snapshotsInRun = 0;

            for (auto* t : juce::UnitTest::getAllTests())
            {
                ++registered;
                snapshots += t->getCategory() == tests::snapshotsCategory ? 1 : 0;
            }

            for (auto* t : tests::defaultRunTests())
            {
                ++inRun;
                snapshotsInRun += t->getCategory() == tests::snapshotsCategory ? 1 : 0;
            }

            expect (snapshots > 0, "a snapshots-category test is registered (else this proves nothing)");
            expectEquals (snapshotsInRun, 0, "no snapshots test is in the default run");
            expectEquals (inRun, registered - snapshots, "every other test is");
        }

        // Per set: 11 chart + 4 device-kind + 8 role tones + the surfaces and inks (20: ground, panel, field, hairline, border,
        // dashedOutline, ink, secondaryInk, muted, hint, key, keyInk, keyMuted, functionKey, display, displayInk, displayDim,
        // segOff, accent, meter), plus 11 series marks in high contrast only.
        beginTest ("swatchSheetShowsEveryToken");
        {
            gallery::SwatchSheet sheet;
            constexpr int chart = 11, devices = 4, roles = 8, surfaces = 20, marks = 11;
            expectEquals (sheet.swatchCount (theme::Theme::light), chart + devices + roles + surfaces);
            expectEquals (sheet.swatchCount (theme::Theme::dark), chart + devices + roles + surfaces);
            expectEquals (sheet.swatchCount (theme::Theme::highContrast), chart + devices + roles + surfaces + marks);

            for (const auto th : { theme::Theme::light, theme::Theme::dark, theme::Theme::highContrast })
            {
                const auto& t = theme::tokensFor (th);
                const auto& list = sheet.swatches (th);
                const auto where = theme::folderName (th) + ": ";
                juce::StringArray names;
                int markCount = 0;

                for (const auto& s : list)
                {
                    expect (s.name.isNotEmpty(), where + "every swatch carries its token name");
                    expect (! names.contains (s.name), where + "no token appears twice: " + s.name);
                    names.add (s.name);
                    markCount += s.markIndex >= 0 ? 1 : 0;
                }

                const auto colourOf = [&] (const juce::String& name) -> juce::Colour
                {
                    for (const auto& s : list)
                        if (s.name == name)
                            return s.colour;

                    expect (false, where + "missing swatch " + name);
                    return {};
                };

                for (size_t i = 0; i < t.chart.size(); ++i)
                    expect (colourOf ("chart[" + juce::String ((int) i) + "]") == t.chart[i], where + "chart " + juce::String ((int) i) + " shows the token's colour");

                expect (colourOf ("devicePads") == t.devicePads && colourOf ("deviceSynth") == t.deviceSynth
                        && colourOf ("deviceEffect") == t.deviceEffect && colourOf ("deviceMaster") == t.deviceMaster, where + "the four device-kind colours");
                expect (colourOf ("success") == t.success.accent && colourOf ("danger") == t.danger.accent
                        && colourOf ("warning") == t.warning.accent && colourOf ("info") == t.info.accent, where + "the four tone accents");
                expect (colourOf ("link") == t.link && colourOf ("selection") == t.selection && colourOf ("focus") == t.focus
                        && colourOf ("primary") == t.primary, where + "link, selection, focus, primary");
                expect (colourOf ("ground") == t.ground && colourOf ("panel") == t.panel && colourOf ("ink") == t.ink
                        && colourOf ("secondaryInk") == t.secondaryInk && colourOf ("hint") == t.hint
                        && colourOf ("accent") == t.accent && colourOf ("meter") == t.meter, where + "surfaces and inks");
                expectEquals (markCount, th == theme::Theme::highContrast ? 11 : 0);

                // The ratio on the sheet is the one the tests measure: fmContrast of the swatch over the panel.
                for (const auto& s : list)
                    if (s.hasRatio && s.pair == "vs panel")
                        expectWithinAbsoluteError (s.ratio, fmContrast (s.colour, t.panel), 0.01);
            }

            expectEquals (sheet.swatchCount(), 3 * (chart + devices + roles + surfaces) + marks);
        }

        // One sheet shows the light, dark and high-contrast sets side by side, each painted from its own tokens, whatever the gallery's theme.
        beginTest ("swatchSheetShowsAllThreeSets");
        {
            gallery::GalleryWindow window (1000);
            window.setSize (1140, 700);
            galleryWait (window);
            window.getThemeButton().triggerClick();   // the gallery itself is on dark; the sheet must not care
            fmPump();
            expect (window.getPanel().theme() == theme::Theme::dark, "the gallery is on dark");
            window.showSwatches();
            expect (window.isShowingSwatches(), "the Theme swatches entry is showing");
            expect (! window.getPanel().isVisible(), "the Panel is out of the way");
            expect (window.isStreamFinished(), "no stream is running under the sheet");

            auto& sheet = window.getSwatchSheet();
            const auto image = sheet.createComponentSnapshot (sheet.getLocalBounds(), false, 1.0f);
            expect (image.getWidth() == sheet.getWidth() && image.getHeight() == sheet.getHeight(), "the snapshot covers the sheet");
            const std::array<theme::Theme, 3> sets { theme::Theme::light, theme::Theme::dark, theme::Theme::highContrast };
            std::array<juce::Rectangle<int>, 3> columns;

            for (int i = 0; i < 3; ++i)
            {
                columns[(size_t) i] = sheet.columnBounds (i);
                const auto at = columns[(size_t) i].getTopLeft() + juce::Point<int> (2, 2);
                expect (image.getPixelAt (at.x, at.y) == theme::tokensFor (sets[(size_t) i]).panel,
                        theme::folderName (sets[(size_t) i]) + " column is painted on its own panel colour");
                expect (sheet.getLocalBounds().contains (columns[(size_t) i]), "column " + juce::String (i) + " lies inside the sheet");
            }

            expect (columns[0].getRight() <= columns[1].getX() && columns[1].getRight() <= columns[2].getX(), "the three columns sit side by side, left to right");
            expect (columns[0].getY() == columns[1].getY() && columns[1].getY() == columns[2].getY(), "on one row");
            expectEquals (sheet.swatchCount(), sheet.swatchCount (theme::Theme::light) + sheet.swatchCount (theme::Theme::dark) + sheet.swatchCount (theme::Theme::highContrast));

            window.restart();
            expect (! window.isShowingSwatches() && window.getPanel().isVisible(), "Restart brings the Panel back");
            galleryWait (window);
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
