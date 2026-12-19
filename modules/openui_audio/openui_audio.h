/*******************************************************************************
 The block below describes this module to JUCE's CMake API and the Projucer.

 BEGIN_JUCE_MODULE_DECLARATION

  ID:                 openui_audio
  vendor:             openuijuce
  version:            0.1.0
  name:               OpenUI Lang audio parameter bridge
  description:        Binds OpenUI Lang $variables to a juce::AudioProcessor's parameters, both ways.
  website:            https://github.com/thesysdev/openui
  license:            AGPLv3
  minimumCppStandard: 20

  dependencies:       openui_juce juce_audio_processors juce_audio_utils

 END_JUCE_MODULE_DECLARATION

*******************************************************************************/

#pragma once
#define OPENUI_AUDIO_H_INCLUDED

#include <openui_juce/openui_juce.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include "bridge/ParameterBridge.h"
#include "components/Pads.h"
#include "components/Knob.h"
#include "components/CardTitle.h"
#include "components/Progress.h"
#include "components/Waveform.h"
#include "components/Device.h"
#include "components/Keyboard.h"
#include "components/Scope.h"
#include "components/Meter.h"
#include "components/Spectrum.h"
#include "components/LoudnessMeter.h"
