#pragma once

#include "ValueBindings.h"

namespace openui::render
{
    class OverlayHost;

    /** What a Panel offers the components it renders (design 6.3a): reached through `RenderContext::services`, never by
        walking up the parents. Shared by the Panel and every pass in flight; a component may keep the pointer until it is
        destroyed (R11 rule 5). Any pointer member may be null, and may become null at any time: the Panel nulls both first
        thing when it is deleted (a host may delete it mid-pass). Read them at each use and check. (A tree reconciled
        outside a Panel has no services at all.) */
    struct PanelServices
    {
        OverlayHost* overlay = nullptr;
        class ImageLoader* images = nullptr;
        ValueBindings* bindings = nullptr;   // the host's external values (not owned); null when the host gave none
        juce::ListenerList<BindingClient> bindingClients;   // the controls to tell when `bindings` changes
    };
}
