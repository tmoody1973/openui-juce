/*******************************************************************************
 The block below describes this module to JUCE's CMake API and the Projucer.

 BEGIN_JUCE_MODULE_DECLARATION

  ID:                 openui_juce
  vendor:             openuijuce
  version:            0.1.0
  name:               OpenUI Lang renderer for JUCE
  description:        Renders streamed OpenUI Lang (model-written UI) as native JUCE components, with no web view.
  website:            https://github.com/thesysdev/openui
  license:            AGPLv3
  minimumCppStandard: 20

  dependencies:       juce_gui_basics juce_gui_extra

 END_JUCE_MODULE_DECLARATION

*******************************************************************************/

/*  Where to start (examples/hello-openui is the whole thing in one file):

    - render::ComponentRegistry holds the components a program may use. render::registerStandardComponents adds the 82
      standard ones; ComponentRegistry::add adds your own (docs/custom-components.md). librarySpec() is what you export
      as openui-spec.json for the backend's system prompt.
    - render::Panel is the juce::Component you put on screen. Feed it a reply with push() and end(); it parses, keeps the
      state of every `$variable` and keeps one live control per statement name, so controls hold their focus, caret and
      value while the reply streams and when a later reply edits it (beginPatch, pushPatch, endPatch).
    - render::ReplayPlayer streams a recorded reply into a Panel at a set rate (transport::parseStoredMessage reads the
      recording file); transport::StreamClient streams a live one from Claude or an OpenAI-style service.
    - theme::Theme and Panel::setTheme pick light, dark or high contrast at run time; theme::themeOf gives a component the
      tokens to paint with.
    - render::ValueBindings (Panel::setValueBindings) connects `$variables` to values the host owns, such as audio
      parameters (modules/openui_audio does this for an AudioProcessor).

    Threads: call everything here on the message thread. The only work done off it is StreamClient's network reads and the
    Panel's web image fetches, which hand their results back to it. The lang/ layer (parser, evaluator, store) uses
    juce_core only and is tested from the command line.
*/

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
