#include "PreviewWindow.h"
#include "FormTestHarness.h"

using namespace openui;
using namespace openui::formtest;

namespace
{
    void previewWait (preview::PreviewWindow& window)
    {
        const auto deadline = juce::Time::getMillisecondCounter() + 10000;

        while (! window.isStreamFinished() && juce::Time::getMillisecondCounter() < deadline)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    }
}

// Task 12, design 6.13: the preview app streams its sample form into a Panel. At 1,000 characters
// per second the stream ends in about a second; the Panel then has a root and no parse-failed.
struct PreviewSmokeTests : juce::UnitTest
{
    PreviewSmokeTests() : juce::UnitTest ("PreviewSmoke", "render") {}

    void runTest() override
    {
        beginTest ("sampleFormStreamsToARoot");
        {
            preview::PreviewWindow window (1000);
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
            preview::PreviewWindow window (1000);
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

        beginTest ("restartIsACleanSlate: typed text and variables do not survive Restart (Ruling 26)");
        {
            preview::PreviewWindow window (1000);
            previewWait (window);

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
            previewWait (window);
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
            preview::PreviewWindow window (1000);
            previewWait (window);
            expect (! window.getPanel().runtime().store().get ("$volume").isVoid(), "the sample set $volume");

            auto file = juce::File::createTempFile (".oui");
            file.replaceWithText ("root = TextContent($other)\n$other = \"second\"\n");
            window.openFile (file);
            previewWait (window);
            window.getPanel().flushForTesting();
            file.deleteFile();

            expect (window.getPanel().runtime().store().get ("$volume").isVoid(), "$volume from the first program is gone");
            expect (window.getPanel().runtime().store().get ("$name").isVoid(), "$name from the first program is gone");
            expectEquals (window.getPanel().runtime().store().get ("$other").toString(), juce::String ("second"));
        }

        beginTest ("openOfAMissingFileLogsAndKeepsTheOldProgram");
        {
            preview::PreviewWindow window (1000);
            previewWait (window);
            window.openFile (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("openui-no-such-file.oui"));
            expect (window.getLogText().contains ("could not read"), "the log says so");
            expect (window.isStreamFinished(), "no new stream started");
        }

        beginTest ("toolsAnswerToolNotFound: a Query and a Mutation");
        {
            preview::PreviewWindow window (1000, "root = Stack([b])\n"
                                                 "q = Query(\"nope\", {}, {})\n"
                                                 "m = Mutation(\"nope\", {})\n"
                                                 "b = Button(\"Go\", @Run(m), \"primary\")\n");
            previewWait (window);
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
    }
};

static PreviewSmokeTests previewSmokeTests;
