#include "../Standard.h"
#include "MdParse.h"
#include "MdLayout.h"
#include "MdFlow.h"
#include "MdView.h"
#include "MdInlines.cpp"
#include "MdFlatten.cpp"
#include "MdParse.cpp"
#include "MdLayout.cpp"
#include "MdLayoutQueries.cpp"
#include "MarkDownRenderer.cpp"

// Markdown umbrella (Milestone 5). The unity file (openui_juce.cpp) includes only this file for the family; each component file
// the family adds goes under components/markdown/ and is #included here, above registerMarkdown, so the track registers through one function and
// shares no line with the other tracks. Standard.cpp calls registerMarkdown once.

namespace openui::render
{
    void registerMarkdown (ComponentRegistry& registry)
    {
        registerMarkDownRenderer (registry);
    }
}
