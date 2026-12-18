#include "../Standard.h"
#include "Scales.cpp"
#include "Shapes.cpp"
#include "ChartCore.cpp"
#include "ChartFrame.cpp"
#include "ChartLegend.cpp"
#include "ChartTooltip.cpp"
#include "BarCharts.cpp"
#include "HorizontalBarChart.cpp"
#include "LineCharts.cpp"
#include "RoundCharts.cpp"
#include "StackedBar.cpp"
#include "RadarChart.cpp"
#include "Scatter.cpp"

// Charts umbrella (Milestone 5). The unity file (openui_juce.cpp) includes only this file for the family; each component file
// the family adds goes under components/charts/ and is #included here, above registerCharts, so the track registers through one function and
// shares no line with the other tracks. Standard.cpp calls registerCharts once.

namespace openui::render
{
    void registerCharts (ComponentRegistry& registry)
    {
        charts::registerBarCharts (registry);
        charts::registerLineCharts (registry);
        charts::registerRoundCharts (registry);
        charts::registerScatterCharts (registry);
    }
}
