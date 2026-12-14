#include "../Standard.h"
#include "DateModel.cpp"
#include "Calendar.cpp"
#include "DatePicker.cpp"
#include "Metrics.cpp"
#include "CardBlockLayout.cpp"
#include "SnippetOverview.cpp"
#include "ContextCompositeVisual.cpp"

// Date, metrics and card-family umbrella (Milestone 5). The unity file (openui_juce.cpp) includes only this file for the family; each component file
// the family adds goes under components/cards/ and is #included here, above registerDateMetricsCards, so the track registers through one function and
// shares no line with the other tracks. Standard.cpp calls registerDateMetricsCards once.

namespace openui::render
{
    void registerDateMetricsCards (ComponentRegistry& registry)
    {
        registry.add (standardComponent ("DatePicker", {}, [] { return std::make_unique<cards::DatePickerComponent>(); }));
        registry.add (standardComponent ("MetricIndicatorInline", {}, [] { return std::make_unique<cards::MetricIndicatorComponent> (false); }));
        registry.add (standardComponent ("MetricIndicatorWithStrikethrough", {}, [] { return std::make_unique<cards::MetricIndicatorComponent> (true); }));
        cards::registerCardBlocks (registry);
        cards::registerContextCompositeVisual (registry);
    }
}
