#include "../Standard.h"
#include "DateModel.cpp"

// Date, metrics and card-family umbrella (Milestone 5). The unity file (openui_juce.cpp) includes only this file for the family; each component file
// the family adds goes under components/cards/ and is #included here, above registerDateMetricsCards, so the track registers through one function and
// shares no line with the other tracks. Standard.cpp calls registerDateMetricsCards once.

namespace openui::render
{
    void registerDateMetricsCards (ComponentRegistry&)
    {
    }
}
