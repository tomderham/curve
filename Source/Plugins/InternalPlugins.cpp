/*
  ==============================================================================

   This file is part of the JUCE framework.
   Copyright (c) Raw Material Software Limited

   JUCE is an open source framework subject to commercial or open source
   licensing.

   By downloading, installing, or using the JUCE framework, or combining the
   JUCE framework with any other source code, object code, content or any other
   copyrightable work, you agree to the terms of the JUCE End User Licence
   Agreement, and all incorporated terms including the JUCE Privacy Policy and
   the JUCE Website Terms of Service, as applicable, which will bind you. If you
   do not agree to the terms of these agreements, we will not license the JUCE
   framework to you, and you must discontinue the installation or download
   process and cease use of the JUCE framework.

   JUCE End User Licence Agreement: https://juce.com/legal/juce-8-licence/
   JUCE Privacy Policy: https://juce.com/juce-privacy-policy
   JUCE Website Terms of Service: https://juce.com/juce-website-terms-of-service/

   Or:

   You may also use this code under the terms of the AGPLv3:
   https://www.gnu.org/licenses/agpl-3.0.en.html

   THE JUCE FRAMEWORK IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.

  ==============================================================================

    Curve
   Copyright (c) Thomas Derham

   The modifications for Curve are licensed to you solely under the terms of the 
   AGPLv3 license terms as described above.

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.

  ==============================================================================
*/

#include <JuceHeader.h>

#include <juce_audio_plugin_client/juce_audio_plugin_client.h>

#include "AudioRecorderNode.h"
#include "ClipperNode.h"
#include "CrossfeedNode.h"
#include "DelayNode.h"
#include "GainNode.h"
#include "ScoreViewerNode.h"
#include "TransportNode.h"
#include "LooperNode.h"
#include "PlayerNode.h"
#include "MetronomeNode.h"
#include "MusicNode.h"
#include "InternalPlugins.h"
#include "InvertPhaseNode.h"
#include "ABSwitchNode.h"
#include "MeterNode.h"
#include "MidSideNode.h"
#include "ModulationNode.h"
#include "OutputInterfaceLoopbackNode.h"
#include "PanNode.h"
#include "PhaserNode.h"
#include "CompressorNode.h"
#include "NoiseGateNode.h"
#include "PluginGraph.h"
#include "ReverbNode.h"
#include "ResonatorNode.h"
#include "WidenerNode.h"
#include "VolumeNode.h"
#include "LoopPlayerNode.h"
#include "DigitalDelayNode.h"
#include "GranularNode.h"
#include "IRLoaderNode.h"
#include "MatrixConvolverNode.h"
#include "IRCaptureNode.h"
#include "NamCaptureNode.h"
#include "NamLoaderNode.h"
#include "GraphicEqNode.h"
#include "ExciterNode.h"
#include "GuitarAmpNode.h"
#include "BassAmpNode.h"
#include "DeEsserNode.h"
#include "RotaryNode.h"
#include "SaturationNode.h"
#include "TapeEchoNode.h"
#include "TremoloNode.h"
#include "EnvelopeFilterNode.h"
#include "PitchNode.h"
#include "MasterNodes.h"
#include "TunerNode.h"
#include "ChordsNode.h"
#include "HarmonyIdeasNode.h"
#include "SpeakerEmulationNode.h"
#include "StereoUtilityNode.h"
#include "../AudioConstants.h"

//==============================================================================


static const std::vector<PluginDescription>& getStaticInternalDescriptions()
{
    static const std::vector<PluginDescription> descriptions = []
    {
        std::vector<PluginDescription> result;

        // Audio I/O: Audio Input, Output Interface Loopback, Audio Output
        result.push_back (AudioProcessorGraph::AudioGraphIOProcessor (AudioProcessorGraph::AudioGraphIOProcessor::audioInputNode).getPluginDescription());

        PluginDescription loopback;
        loopback.name = Curve::AudioConstants::loopbackName;
        loopback.descriptiveName = Curve::AudioConstants::loopbackName;
        loopback.pluginFormatName = Curve::AudioConstants::internalPluginFormat;
        loopback.category = "Audio I/O";
        loopback.fileOrIdentifier = Curve::AudioConstants::loopbackIdentifier;
        loopback.uniqueId = Curve::AudioConstants::loopbackUniqueId;
        loopback.isInstrument = false;
        loopback.numInputChannels = 0;
        loopback.numOutputChannels = Curve::AudioConstants::defaultNumChannels;
        result.push_back (loopback);

        result.push_back (AudioProcessorGraph::AudioGraphIOProcessor (AudioProcessorGraph::AudioGraphIOProcessor::audioOutputNode).getPluginDescription());

        // Midi I/O
        result.push_back (AudioProcessorGraph::AudioGraphIOProcessor (AudioProcessorGraph::AudioGraphIOProcessor::midiInputNode).getPluginDescription());
        result.push_back (AudioProcessorGraph::AudioGraphIOProcessor (AudioProcessorGraph::AudioGraphIOProcessor::midiOutputNode).getPluginDescription());

        // Plugins
        PluginDescription xfed;
        xfed.name = "Headphone Crossfeed";
        xfed.descriptiveName = "Headphone Crossfeed";
        xfed.pluginFormatName = "Internal";
        xfed.category = "Plugins";
        xfed.fileOrIdentifier = "Crossfeed";
        xfed.uniqueId = 0x58464544; // "XFED"
        xfed.isInstrument = false;
        xfed.numInputChannels = 2;
        xfed.numOutputChannels = 2;
        result.push_back (xfed);

        PluginDescription spkr;
        spkr.name = "Headphone Speaker Emulation";
        spkr.descriptiveName = "Headphone Speaker Emulation";
        spkr.pluginFormatName = "Internal";
        spkr.category = "Plugins";
        spkr.fileOrIdentifier = "SpeakerEmulation";
        spkr.uniqueId = 0x53504B52; // "SPKR"
        spkr.isInstrument = false;
        spkr.numInputChannels = 2;
        spkr.numOutputChannels = 2;
        result.push_back (spkr);

        PluginDescription gain;
        gain.name = "Gain";
        gain.descriptiveName = "Gain";
        gain.pluginFormatName = "Internal";
        gain.category = "Plugins";
        gain.fileOrIdentifier = "Gain";
        gain.uniqueId = 0x4741494E; // "GAIN"
        gain.isInstrument = false;
        gain.numInputChannels = 2;
        gain.numOutputChannels = 2;
        result.push_back (gain);

        PluginDescription invp;
        invp.name = "Invert Phase";
        invp.descriptiveName = "Invert Phase";
        invp.pluginFormatName = "Internal";
        invp.category = "Plugins";
        invp.fileOrIdentifier = "InvertPhase";
        invp.uniqueId = 0x494E5650; // "INVP"
        invp.isInstrument = false;
        invp.numInputChannels = 2;
        invp.numOutputChannels = 2;
        result.push_back (invp);

        PluginDescription absw;
        absw.name = "A/B Switch (Inputs)";
        absw.descriptiveName = "A/B Switch (Inputs)";
        absw.pluginFormatName = "Internal";
        absw.category = "Plugins";
        absw.fileOrIdentifier = "ABSwitch";
        absw.uniqueId = 0x41425357; // "ABSW"
        absw.isInstrument = false;
        absw.numInputChannels = 4;
        absw.numOutputChannels = 2;
        result.push_back (absw);

        PluginDescription recd;
        recd.name = "Audio Recorder";
        recd.descriptiveName = "Audio Recorder";
        recd.pluginFormatName = "Internal";
        recd.category = "Plugins";
        recd.fileOrIdentifier = "AudioRecorder";
        recd.uniqueId = 0x52454344; // "RECD"
        recd.isInstrument = false;
        recd.numInputChannels = 2;
        recd.numOutputChannels = 0;
        result.push_back (recd);

        PluginDescription clip;
        clip.name = "Clipper";
        clip.descriptiveName = "Clipper";
        clip.pluginFormatName = "Internal";
        clip.category = "Plugins";
        clip.fileOrIdentifier = "Clipper";
        clip.uniqueId = 0x434C4950; // "CLIP"
        clip.isInstrument = false;
        clip.numInputChannels = 2;
        clip.numOutputChannels = 2;
        result.push_back (clip);

        PluginDescription pann;
        pann.name = "Pan";
        pann.descriptiveName = "Pan";
        pann.pluginFormatName = "Internal";
        pann.category = "Plugins";
        pann.fileOrIdentifier = "Pan";
        pann.uniqueId = 0x50414E4E; // "PANN"
        pann.isInstrument = false;
        pann.numInputChannels = 1;
        pann.numOutputChannels = 2;
        result.push_back (pann);

        PluginDescription stut;
        stut.name = "Stereo Utility";
        stut.descriptiveName = "Stereo Utility";
        stut.pluginFormatName = "Internal";
        stut.category = "Plugins";
        stut.fileOrIdentifier = "StereoUtility";
        stut.uniqueId = 0x53545554; // "STUT"
        stut.isInstrument = false;
        stut.numInputChannels = 2;
        stut.numOutputChannels = 2;
        result.push_back (stut);

        PluginDescription msen;
        msen.name = "Mid/Side Encoder";
        msen.descriptiveName = "Mid/Side Encoder";
        msen.pluginFormatName = "Internal";
        msen.category = "Plugins";
        msen.fileOrIdentifier = "MidSideEncoder";
        msen.uniqueId = 0x4D53454E; // "MSEN"
        msen.isInstrument = false;
        msen.numInputChannels = 2;
        msen.numOutputChannels = 2;
        result.push_back (msen);

        PluginDescription msdc;
        msdc.name = "Mid/Side Decoder";
        msdc.descriptiveName = "Mid/Side Decoder";
        msdc.pluginFormatName = "Internal";
        msdc.category = "Plugins";
        msdc.fileOrIdentifier = "MidSideDecoder";
        msdc.uniqueId = 0x4D534443; // "MSDC"
        msdc.isInstrument = false;
        msdc.numInputChannels = 2;
        msdc.numOutputChannels = 2;
        result.push_back (msdc);

        PluginDescription dlay;
        dlay.name = "Sample Delay";
        dlay.descriptiveName = "Sample Delay";
        dlay.pluginFormatName = "Internal";
        dlay.category = "Plugins";
        dlay.fileOrIdentifier = "Delay";   // as before it was renamed, so earlier presets find it
        dlay.uniqueId = 0x444C4159; // "DLAY"
        dlay.isInstrument = false;
        dlay.numInputChannels = 2;
        dlay.numOutputChannels = 2;
        result.push_back (dlay);

        PluginDescription comp;
        CompressorNode().fillInPluginDescription (comp);
        result.push_back (comp);

        PluginDescription ngat;
        NoiseGateNode().fillInPluginDescription (ngat);
        result.push_back (ngat);

        PluginDescription modu;
        ModulationNode().fillInPluginDescription (modu);
        result.push_back (modu);

        PluginDescription phsr;
        PhaserNode().fillInPluginDescription (phsr);
        result.push_back (phsr);

        PluginDescription revb;
        ReverbNode().fillInPluginDescription (revb);
        result.push_back (revb);

        PluginDescription rsnt;
        ResonatorNode().fillInPluginDescription (rsnt);
        result.push_back (rsnt);

        PluginDescription wden;
        WidenerNode().fillInPluginDescription (wden);
        result.push_back (wden);

        PluginDescription dgdl;
        DigitalDelayNode().fillInPluginDescription (dgdl);
        result.push_back (dgdl);

        PluginDescription grnl;
        GranularNode().fillInPluginDescription (grnl);
        result.push_back (grnl);

        PluginDescription irld;
        IRLoaderNode().fillInPluginDescription (irld);
        result.push_back (irld);

        PluginDescription mxcv;
        MatrixConvolverNode().fillInPluginDescription (mxcv);
        result.push_back (mxcv);

        PluginDescription ircp;
        IRCaptureNode().fillInPluginDescription (ircp);
        result.push_back (ircp);

        PluginDescription namc;
        NamCaptureNode().fillInPluginDescription (namc);
        result.push_back (namc);

        PluginDescription naml;
        NamLoaderNode().fillInPluginDescription (naml);
        result.push_back (naml);

        PluginDescription geq;
        GraphicEqNode().fillInPluginDescription (geq);
        result.push_back (geq);

        PluginDescription exct;
        ExciterNode().fillInPluginDescription (exct);
        result.push_back (exct);

        PluginDescription gtap;
        GuitarAmpNode().fillInPluginDescription (gtap);
        result.push_back (gtap);

        PluginDescription bsap;
        BassAmpNode().fillInPluginDescription (bsap);
        result.push_back (bsap);

        PluginDescription satr;
        SaturationNode::describe (SaturationNode::Kind::saturation, satr);
        result.push_back (satr);

        PluginDescription drve;
        SaturationNode::describe (SaturationNode::Kind::drive, drve);
        result.push_back (drve);

        PluginDescription trml;
        TremoloNode().fillInPluginDescription (trml);
        result.push_back (trml);

        PluginDescription roty;
        RotaryNode().fillInPluginDescription (roty);
        result.push_back (roty);

        PluginDescription dess;
        DeEsserNode().fillInPluginDescription (dess);
        result.push_back (dess);

        PluginDescription tpec;
        TapeEchoNode().fillInPluginDescription (tpec);
        result.push_back (tpec);

        PluginDescription envf;
        EnvelopeFilterNode().fillInPluginDescription (envf);
        result.push_back (envf);

        PluginDescription ptch;
        PitchNode().fillInPluginDescription (ptch);
        result.push_back (ptch);

        PluginDescription tunr;
        TunerNode().fillInPluginDescription (tunr);
        result.push_back (tunr);

        PluginDescription metr;
        metr.name = "Meter";
        metr.descriptiveName = "Meter";
        metr.pluginFormatName = "Internal";
        metr.category = "Plugins";
        metr.fileOrIdentifier = "Meter";
        metr.uniqueId = 0x4D455452; // "METR"
        metr.isInstrument = false;
        metr.numInputChannels = 2;
        metr.numOutputChannels = 0;
        result.push_back (metr);

        PluginDescription scor;
        ScoreViewerNode().fillInPluginDescription (scor);
        result.push_back (scor);

        PluginDescription loop;
        LooperNode().fillInPluginDescription (loop);
        result.push_back (loop);

        PluginDescription play;
        PlayerNode::describe (play);
        result.push_back (play);

        PluginDescription mtro;
        MetronomeNode::describe (mtro);
        result.push_back (mtro);

        PluginDescription musi;
        MusicNode().fillInPluginDescription (musi);
        result.push_back (musi);

        PluginDescription trns;
        TransportNode().fillInPluginDescription (trns);
        result.push_back (trns);

        // The ends of the bus between a preset and the master (see MasterChain.h)
        result.push_back (MasterBusNode::makeDescription (MasterBusNode::End::master));
        result.push_back (MasterBusNode::makeDescription (MasterBusNode::End::fromPreset));

        // Added later, so the others keep their places
        PluginDescription volm;
        VolumeNode().fillInPluginDescription (volm);
        result.push_back (volm);
        PluginDescription lply;
        LoopPlayerNode::describe (lply);
        result.push_back (lply);
        PluginDescription chrd;
        ChordsNode().fillInPluginDescription (chrd);
        result.push_back (chrd);
        PluginDescription hrmi;
        HarmonyIdeasNode().fillInPluginDescription (hrmi);
        result.push_back (hrmi);

        // The same node, added with outputs to switch between rather than inputs. A preset has it as
        // an "A/B Switch" whichever it is, and its buses say which
        PluginDescription abso;
        abso.name = "A/B Switch (Outputs)";
        abso.descriptiveName = "A/B Switch (Outputs)";
        abso.pluginFormatName = "Internal";
        abso.category = "Plugins";
        abso.fileOrIdentifier = "ABSwitchOutputs";
        abso.uniqueId = 0x4142534F; // "ABSO"
        abso.isInstrument = false;
        abso.numInputChannels = 2;
        abso.numOutputChannels = 4;
        result.push_back (abso);

        return result;
    }();

    return descriptions;
}

InternalPluginFormat::InternalPluginFactory::InternalPluginFactory (const std::initializer_list<Constructor>& constructorsIn)
    : constructors (constructorsIn),
      descriptions (getStaticInternalDescriptions())
{}

std::unique_ptr<AudioPluginInstance> InternalPluginFormat::InternalPluginFactory::createInstance (const String& name) const
{
    const auto begin = descriptions.begin();
    const auto it = std::find_if (begin,
                                  descriptions.end(),
                                  [&] (const PluginDescription& desc)
                                  {
                                      return name.equalsIgnoreCase (desc.name)
                                             || name.equalsIgnoreCase (desc.fileOrIdentifier);
                                  });

    if (it != descriptions.end())
    {
        const auto index = (size_t) std::distance (begin, it);
        return constructors[index]();
    }

    // The name in presets, whichever way it switches
    if (name.equalsIgnoreCase ("A/B Switch"))
        return std::make_unique<ABSwitchNode>();

    // Legacy node name compatibility
    if (name.equalsIgnoreCase ("System Audio Input") || name.equalsIgnoreCase ("SystemAudio")
        || name.equalsIgnoreCase ("Output Interface Loopback") || name.equalsIgnoreCase (Curve::AudioConstants::loopbackIdentifier))
    {
        const auto loopbackIt = std::find_if (begin, descriptions.end(), [] (const PluginDescription& desc) {
            return desc.fileOrIdentifier.equalsIgnoreCase (Curve::AudioConstants::loopbackIdentifier)
                || desc.uniqueId == Curve::AudioConstants::loopbackUniqueId;
        });

        if (loopbackIt != descriptions.end())
        {
            const auto index = (size_t) std::distance (begin, loopbackIt);
            return constructors[index]();
        }
    }

    return nullptr;
}

InternalPluginFormat::InternalPluginFormat()
    : factory {
        [] { return std::make_unique<AudioProcessorGraph::AudioGraphIOProcessor> (AudioProcessorGraph::AudioGraphIOProcessor::audioInputNode); },
        [] { return std::make_unique<OutputInterfaceLoopbackNode>(); },
        [] { return std::make_unique<AudioProcessorGraph::AudioGraphIOProcessor> (AudioProcessorGraph::AudioGraphIOProcessor::audioOutputNode); },
        [] { return std::make_unique<AudioProcessorGraph::AudioGraphIOProcessor> (AudioProcessorGraph::AudioGraphIOProcessor::midiInputNode); },
        [] { return std::make_unique<AudioProcessorGraph::AudioGraphIOProcessor> (AudioProcessorGraph::AudioGraphIOProcessor::midiOutputNode); },
        [] { return std::make_unique<CrossfeedNode>(); },
        [] { return std::make_unique<SpeakerEmulationNode>(); },
        [] { return std::make_unique<GainNode>(); },
        [] { return std::make_unique<InvertPhaseNode>(); },
        [] { return std::make_unique<ABSwitchNode>(); },
        [] { return std::make_unique<AudioRecorderNode>(); },
        [] { return std::make_unique<ClipperNode>(); },
        [] { return std::make_unique<PanNode>(); },
        [] { return std::make_unique<StereoUtilityNode>(); },
        [] { return std::make_unique<MidSideNode> (MidSideNode::Mode::encode); },
        [] { return std::make_unique<MidSideNode> (MidSideNode::Mode::decode); },
        [] { return std::make_unique<DelayNode>(); },
        [] { return std::make_unique<CompressorNode>(); },
        [] { return std::make_unique<NoiseGateNode>(); },
        [] { return std::make_unique<ModulationNode>(); },
        [] { return std::make_unique<PhaserNode>(); },
        [] { return std::make_unique<ReverbNode>(); },
        [] { return std::make_unique<ResonatorNode>(); },
        [] { return std::make_unique<WidenerNode>(); },
        [] { return std::make_unique<DigitalDelayNode>(); },
        [] { return std::make_unique<GranularNode>(); },
        [] { return std::make_unique<IRLoaderNode>(); },
        [] { return std::make_unique<MatrixConvolverNode>(); },
        [] { return std::make_unique<IRCaptureNode>(); },
        [] { return std::make_unique<NamCaptureNode>(); },
        [] { return std::make_unique<NamLoaderNode>(); },
        [] { return std::make_unique<GraphicEqNode>(); },
        [] { return std::make_unique<ExciterNode>(); },
        [] { return std::make_unique<GuitarAmpNode>(); },
        [] { return std::make_unique<BassAmpNode>(); },
        [] { return std::make_unique<SaturationNode>(); },
        [] { return std::make_unique<DriveNode>(); },
        [] { return std::make_unique<TremoloNode>(); },
        [] { return std::make_unique<RotaryNode>(); },
        [] { return std::make_unique<DeEsserNode>(); },
        [] { return std::make_unique<TapeEchoNode>(); },
        [] { return std::make_unique<EnvelopeFilterNode>(); },
        [] { return std::make_unique<PitchNode>(); },
        [] { return std::make_unique<TunerNode>(); },
        [] { return std::make_unique<MeterNode>(); },
        [] { return std::make_unique<ScoreViewerNode>(); },
        [] { return std::make_unique<LooperNode>(); },
        [] { return std::make_unique<PlayerNode>(); },
        [] { return std::make_unique<MetronomeNode>(); },
        [] { return std::make_unique<MusicNode>(); },
        [] { return std::make_unique<TransportNode>(); },
        [] { return std::make_unique<MasterBusNode> (MasterBusNode::End::master); },
        [] { return std::make_unique<MasterBusNode> (MasterBusNode::End::fromPreset); },
        [] { return std::make_unique<VolumeNode>(); },
        [] { return std::make_unique<LoopPlayerNode>(); },
        [] { return std::make_unique<ChordsNode>(); },
        [] { return std::make_unique<HarmonyIdeasNode>(); },
        [] { return std::make_unique<ABSwitchNode> (ABSwitchNode::Mode::outputs); }
    }
{
}

std::unique_ptr<AudioPluginInstance> InternalPluginFormat::createInstance (const String& name)
{
    return factory.createInstance (name);
}

void InternalPluginFormat::createPluginInstance (const PluginDescription& desc,
                                                 double /*initialSampleRate*/, int /*initialBufferSize*/,
                                                 PluginCreationCallback callback)
{
    if (auto p = createInstance (desc.name))
        callback (std::move (p), {});
    else if (auto pById = createInstance (desc.fileOrIdentifier))
        callback (std::move (pById), {});
    else
        callback (nullptr, NEEDS_TRANS ("Invalid internal plugin name"));
}

bool InternalPluginFormat::requiresUnblockedMessageThreadDuringCreation (const PluginDescription&) const
{
    return false;
}

const std::vector<PluginDescription>& InternalPluginFormat::getAllTypes() const
{
    return factory.getDescriptions();
}
