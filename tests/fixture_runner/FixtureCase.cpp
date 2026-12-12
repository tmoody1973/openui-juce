#include "FixtureCase.h"

namespace openui::fixtures
{
    namespace
    {
        juce::Array<juce::File> sortedSubfolders (const juce::File& dir)
        {
            auto folders = dir.findChildFiles (juce::File::findDirectories, false);
            folders.sort();
            return folders;
        }
    }

    std::vector<FixtureCase> discoverCases (const juce::File& fixturesRoot)
    {
        std::vector<FixtureCase> cases;

        for (const auto& areaDir : sortedSubfolders (fixturesRoot))
        {
            for (const auto& caseDir : sortedSubfolders (areaDir))
            {
                FixtureCase c;
                c.area = areaDir.getFileName();
                c.name = caseDir.getFileName();
                c.dir = caseDir;
                c.streaming = caseDir.getChildFile ("chunks.json").existsAsFile();
                c.editing = caseDir.getChildFile ("patch.oui").existsAsFile();
                c.interactions = caseDir.getChildFile ("interactions.json").existsAsFile();
                c.validation = caseDir.getChildFile ("validation.json").existsAsFile();

                if (c.interactions)
                    c.replay = juce::JSON::parse (caseDir.getChildFile ("interactions.json"));

                cases.push_back (std::move (c));
            }
        }

        return cases;
    }
}
