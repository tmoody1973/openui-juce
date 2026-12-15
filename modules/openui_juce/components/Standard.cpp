#include "Standard.h"

namespace openui::render
{
    void registerStandardComponents (ComponentRegistry& registry)
    {
        registerLayoutComponents (registry);
        registerTextComponents (registry);
        registerButtonComponents (registry);
        registerFormComponents (registry);
        registerTextFieldComponents (registry);
        registerChoiceComponents (registry);
        registerChoiceCardComponents (registry);
        registerSliderComponents (registry);
        registerTextBlockComponents (registry);
        registerCardComponents (registry);
        registerListComponents (registry);
        registerTableComponents (registry);
        registerEditableTable (registry);
        registerDisclosureComponents (registry);
        registerCarouselComponent (registry);
        registerModalComponent (registry);
        registerImageComponents (registry);
        registerCharts (registry);
        registerMarkdown (registry);
        registerDateMetricsCards (registry);
    }
}
