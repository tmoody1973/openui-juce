/*******************************************************************************
 The block below describes this module to JUCE's CMake API and the Projucer.

 BEGIN_JUCE_MODULE_DECLARATION

  ID:                 openui_juce
  vendor:             openuijuce
  version:            0.1.0
  name:               OpenUI Lang renderer for JUCE
  description:        Parses streamed OpenUI Lang and renders it as native JUCE components.
  website:            https://github.com/thesysdev/openui
  license:            AGPLv3
  minimumCppStandard: 20

  dependencies:       juce_gui_basics juce_gui_extra

 END_JUCE_MODULE_DECLARATION

*******************************************************************************/

#pragma once
#define OPENUI_JUCE_H_INCLUDED

#include <juce_gui_basics/juce_gui_basics.h>

namespace openui
{
    /** Version of the OpenUI Lang specification this module implements. */
    inline constexpr const char* langVersion = "1.0";
}

#include "lang/Text.h"
#include "lang/Prepare.h"
#include "lang/Lexer.h"
#include "lang/Splitter.h"
#include "lang/Ast.h"
#include "lang/Parser.h"
#include "lang/StreamParser.h"
#include "lang/Values.h"
#include "lang/Operators.h"
#include "lang/Collate.h"
#include "lang/Diagnostics.h"
#include "lang/Library.h"
#include "lang/Reach.h"
#include "lang/Evaluator.h"
#include "lang/Canonical.h"
#include "lang/Serializer.h"
#include "lang/Schema.h"
#include "lang/SlotCheck.h"
#include "lang/Validation.h"
#include "lang/Merge.h"
#include "lang/Store.h"
#include "lang/Tools.h"
#include "lang/Runtime.h"
#include "lang/SystemPrompt.h"
#include "theme/Theme.h"
#include "render/ValueBindings.h"
#include "render/FormValidation.h"
#include "render/RenderedComponent.h"
#include "render/ComponentRegistry.h"
#include "render/Reconciler.h"
#include "render/Panel.h"
#include "render/ReplayPlayer.h"
#include "components/IconSet.h"
#include "components/Standard.h"
#include "components/embedded/Embedded.h"
#include "transport/SseParser.h"
#include "transport/HttpStream.h"
#include "transport/StreamFormats.h"
#include "transport/TransportConfig.h"
#include "transport/StreamClient.h"
#include "transport/StoredMessage.h"
