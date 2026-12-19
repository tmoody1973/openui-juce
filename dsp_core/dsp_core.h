/*******************************************************************************
 The block below describes this module to JUCE's CMake API and the Projucer.

 BEGIN_JUCE_MODULE_DECLARATION

  ID:                 dsp_core
  vendor:             openuijuce
  version:            0.1.0
  name:               Sixteen audio engine
  description:        Pad voices, synths, effects, sequencer, master and analysis for Sixteen. No GUI code.
  website:            https://github.com/thesysdev/openui
  license:            AGPLv3
  minimumCppStandard: 20

  dependencies:       juce_dsp juce_audio_formats juce_audio_processors_headless juce_data_structures

 END_JUCE_MODULE_DECLARATION

*******************************************************************************/

#pragma once
#define DSP_CORE_H_INCLUDED

#include <juce_dsp/juce_dsp.h>
#include <span>
#include <cstdint>
#include <cstring>
#include <optional>
#include <atomic>
#include <numeric>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors_headless/juce_audio_processors_headless.h>
#include <juce_data_structures/juce_data_structures.h>

#include "Nonblocking.h"
#include "Device.h"
#include "common/LinearEnvelope.h"
#include "common/FadeShape.h"
#include "params/ParamIds.h"
#include "params/Parameters.h"
#include "fx/FxEngine.h"
#include "fx/FxMapping.h"
#include "fx/EqEngine.h"
#include "fx/CompressorEngine.h"
#include "fx/DelayEngine.h"
#include "fx/ReverbEngine.h"
#include "fx/ChorusEngine.h"
#include "fx/PhaserEngine.h"
#include "fx/DriveEngine.h"
#include "fx/LimiterEngine.h"
#include "fx/FxKind.h"
#include "fx/FxText.h"
#include "fx/PassThrough.h"
#include "fx/FxSlot.h"
#include "fx/FxTypeDefaults.h"
#include "pads/LoFi.h"
#include "pads/SampleStore.h"
#include "pads/PadVoice.h"
#include "pads/PreviewPlayer.h"
#include "seq/Swing.h"
#include "seq/Clock.h"
#include "seq/Sequencer.h"
#include "pads/PadsDevice.h"
#include "synth/BlepOsc.h"
#include "synth/SynthVoice.h"
#include "synth/VoicePicker.h"
#include "synth/SynthDevice.h"
#include "synth/SynthFilter.h"
#include "master/LookaheadLimiter.h"
#include "master/MasterDevice.h"
#include "analysis/Meters.h"
#include "analysis/KWeighting.h"
#include "analysis/TruePeak.h"
#include "analysis/SpscQueue.h"
#include "analysis/Loudness.h"
#include "analysis/LoudnessHistory.h"
#include "analysis/Spectrum.h"
#include "analysis/AnalysisTap.h"
#include "engine/DeviceId.h"
#include "midi/MidiRouter.h"
#include "midi/NoteStage.h"
#include "engine/DeviceNode.h"
#include "engine/SavedState.h"
#include "engine/RackRouting.h"
#include "engine/Engine.h"
