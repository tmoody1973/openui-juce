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
        registerSliderComponents (registry);
    }
}
