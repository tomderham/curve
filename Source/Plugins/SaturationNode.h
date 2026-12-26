/*
==============================================================================
   Curve
   Copyright (c) Thomas Derham

   The modifications for Curve are licensed to you solely under the terms of the
   AGPLv3 license terms.

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "InternalParameter.h"
#include "ModelSwitch.h"
#include "EffectPresets.h"
#include "SaturationPedals.h"
#include "WindowViews.h"

//==============================================================================
/**
    Two internal AudioProcessors in one class, by Kind: Saturation, with three studio models,
    and Drive (DriveNode), with four kinds of drive pedal,
    each with a choice of circuits modeled on classic pedals:

    - Tape: the curve of properly biased tape and a studio machine's playback head, from published
      measurements. Bias, Speed.
    - Transformer: a core with hysteresis that saturates on the lows first, and the amplifier
      driving it. Core Size.
    - Tube: a preamp of two triode stages, a netlist. Character is the second's bias.
    - Overdrive: op-amp overdrives, their diodes in the feedback: TS and SD (hand-derived),
      Transparent (with a three-way Clip switch), OD (Normal and Turbo paths) and Clean Blend.
    - Distortion: diodes to ground: Rodent (an LM308, hand-derived), DS, Guv and Shred.
    - Fuzz: two transistors: Face (germanium) and FY (silicon), behind a passive pickup's impedance.
    - Boost: Treble (a germanium treble booster with a Range switch, behind a pickup), Op-Amp,
      JFET (with Bright and +Boost switches) and Tube (one triode stage). Their Boost knob is real gain, as on the pedal, and
      the level match holds the level only as Drive moves.

    The circuits other than the hand-derived ones run as whole netlists (SaturationPedals.h). Each
    shows its own knobs; they share Gain, Tone, Bass, Mid, Treble, Contour and Level where the
    meaning matches. Level is a flat gain after the level match (Volume on the Distortion, Fuzz and Boost).

    All have Drive, which sets how hard the model is driven; the level is matched, so a signal at
    -12 dBFS stays at the same level (on Drive, a guitar peaking there stays about as loud, see
    Pedal::GuitarReference). Each channel has its own state. The models run
    oversampled: 8x, or 4x with Oversampling at Low, at about half the CPU and with more aliasing.
    Either way the round trip rounds to SaturationDsp::latencySamples, which the node reports.

    It has its own bypass, so its window can have a Bypass button; Curve's bypass drives the same
    parameter. Switching it fades over 15 ms, and the dry signal is delayed by the latency, so
    bypassing doesn't shift the timing. Switching back on starts the model afresh.
*/
class SaturationNode : public juce::AudioPluginInstance,
                       public Curve::HasLiveView,
                       public Curve::HasEffectPresets
{
public:
    enum class Model { tape = 0, transformer = 1, tube = 2, overdrive = 3, distortion = 4, fuzz = 5, boost = 6 };
    enum class OverdriveCircuit { classic = 0, asymmetric = 1, transparent = 2, turbo = 3, cleanBlend = 4 };
    enum class DistortionCircuit { filter = 0, scooped = 1, led = 2, contour = 3 };
    enum class FuzzCircuit { germanium = 0, twoStage = 1 };
    enum class BoostCircuit { treble = 0, opAmp = 1, jfet = 2, tube = 3 };

    /** Saturation: Tape, Transformer and Tube. Drive: Overdrive, Distortion, Fuzz and Boost. Each
        hosts only its own models' parameters (the others are kept, unhosted, at their defaults). */
    enum class Kind { saturation, drive };

    explicit SaturationNode (Kind kind = Kind::saturation);
    ~SaturationNode() override;

    Kind getKind() const noexcept { return kind; }

    /** Each kind's description, without making one. */
    static void describe (Kind, juce::PluginDescription&);

    /** Whether a saved state (getStateInformation's) is of a Drive model: an older Saturation
        node's, from before the split, that should now load as a Drive node. */
    static bool isDriveState (const juce::MemoryBlock& state);

    /** Moves the user presets saved before the split that hold a Drive model from Saturation's
        folder to Drive's. Once per run; called when either kind is made. */
    static void moveDriveUserPresets();
    static void moveDriveUserPresetsNow();

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return kind == Kind::drive ? "Drive" : "Saturation"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    // The factory presets
    int getNumPrograms() override { return presets.getNumFactory(); }
    int getCurrentProgram() override { return presets.getCurrentFactory(); }
    void setCurrentProgram (int index) override { presets.loadFactory (index); }
    const juce::String getProgramName (int index) override { return presets.getFactoryName (index); }
    Curve::EffectPresets& getEffectPresets() override { return presets; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    void fillInPluginDescription (juce::PluginDescription& description) const override;

    //==============================================================================
    InternalParameter& getModelParameter() noexcept      { return *modelParam; }
    InternalParameter& getBiasParameter() noexcept       { return *biasParam; }
    InternalParameter& getSpeedParameter() noexcept      { return *speedParam; }
    InternalParameter& getCoreSizeParameter() noexcept   { return *coreSizeParam; }
    InternalParameter& getCharacterParameter() noexcept  { return *characterParam; }
    InternalParameter& getGainParameter() noexcept       { return *gainParam; }
    InternalParameter& getToneParameter() noexcept       { return *toneParam; }
    InternalParameter& getFilterParameter() noexcept     { return *filterParam; }
    InternalParameter& getBassParameter() noexcept       { return *bassParam; }
    InternalParameter& getMidParameter() noexcept        { return *midParam; }
    InternalParameter& getTrebleParameter() noexcept     { return *trebleParam; }
    InternalParameter& getContourParameter() noexcept    { return *contourParam; }
    InternalParameter& getOverdriveCircuitParameter() noexcept  { return *overdriveCircuitParam; }
    InternalParameter& getDistortionCircuitParameter() noexcept { return *distortionCircuitParam; }
    InternalParameter& getFuzzCircuitParameter() noexcept       { return *fuzzCircuitParam; }
    InternalParameter& getBoostCircuitParameter() noexcept      { return *boostCircuitParam; }
    InternalParameter& getRangeParameter() noexcept      { return *rangeParam; }
    InternalParameter& getBrightParameter() noexcept     { return *brightParam; }
    InternalParameter& getExtraBoostParameter() noexcept { return *extraBoostParam; }
    InternalParameter& getClipParameter() noexcept       { return *clipParam; }
    InternalParameter& getTurboParameter() noexcept      { return *turboParam; }
    InternalParameter& getDriveParameter() noexcept      { return *driveParam; }
    InternalParameter& getLevelParameter() noexcept      { return *levelParam; }
    InternalParameter& getBlendParameter() noexcept      { return *blendParam; }
    InternalParameter& getOversamplingParameter() noexcept { return *oversamplingParam; }
    InternalParameter& getBypassParam() noexcept         { return *bypassParam; }

    Model getModel() const noexcept
    {
        return kind == Kind::drive ? (Model) (3 + juce::jlimit (0, 3, modelParam->getIndex()))
                                   : (Model) juce::jlimit (0, 2, modelParam->getIndex());
    }
    OverdriveCircuit getOverdriveCircuit() const noexcept   { return (OverdriveCircuit) juce::jlimit (0, 4, overdriveCircuitParam->getIndex()); }
    DistortionCircuit getDistortionCircuit() const noexcept { return (DistortionCircuit) juce::jlimit (0, 3, distortionCircuitParam->getIndex()); }
    FuzzCircuit getFuzzCircuit() const noexcept             { return (FuzzCircuit) juce::jlimit (0, 1, fuzzCircuitParam->getIndex()); }
    BoostCircuit getBoostCircuit() const noexcept           { return (BoostCircuit) juce::jlimit (0, 3, boostCircuitParam->getIndex()); }

    /** The model's circuit (0 for the models without a choice). */
    int getCircuit (Model) const noexcept;

    /** For the editor's picture: a few cycles of a sine (at previewHz(), peaking at previewDb()) in and
        out of the model and circuit as set, without Blend (see SaturationDsp::previewCycle).
        Off the audio thread. */
    static constexpr double previewRate = 48000.0;
    static constexpr int previewCycles = 3;
    /** Drive's is quieter and higher: most pedals clip fully at -12 dBFS with their Gain at 0, so a
        louder tone wouldn't show the knob, and some cut the bass before they clip. */
    double previewHz() const noexcept { return kind == Kind::drive ? 220.0 : 110.0; }
    double previewDb() const noexcept { return kind == Kind::drive ? -24.0 : -12.0; }
    std::array<std::vector<float>, 2> previewCycle (int points) const;

private:
    InternalParameter* addPercent (const juce::String& id, const juce::String& name, float defaultPercent, bool hosted);
    InternalParameter* adopt (std::unique_ptr<InternalParameter>, bool hosted);

    const Kind kind;
    std::vector<std::unique_ptr<InternalParameter>> unhosted;   // the other kind's, at their defaults
    void updateControls();
    void delayDry (int channels, int numSamples);

    InternalParameter* modelParam = nullptr;
    InternalParameter* biasParam = nullptr;
    InternalParameter* speedParam = nullptr;
    InternalParameter* coreSizeParam = nullptr;
    InternalParameter* characterParam = nullptr;
    InternalParameter* gainParam = nullptr;
    InternalParameter* toneParam = nullptr;
    InternalParameter* filterParam = nullptr;   // Rodent's
    InternalParameter* bassParam = nullptr;
    InternalParameter* midParam = nullptr;
    InternalParameter* trebleParam = nullptr;
    InternalParameter* contourParam = nullptr;
    InternalParameter* overdriveCircuitParam = nullptr;
    InternalParameter* distortionCircuitParam = nullptr;
    InternalParameter* fuzzCircuitParam = nullptr;
    InternalParameter* boostCircuitParam = nullptr;
    InternalParameter* rangeParam = nullptr;
    InternalParameter* brightParam = nullptr;
    InternalParameter* extraBoostParam = nullptr;
    InternalParameter* clipParam = nullptr;
    InternalParameter* turboParam = nullptr;
    InternalParameter* driveParam = nullptr;
    InternalParameter* levelParam = nullptr;
    InternalParameter* blendParam = nullptr;
    InternalParameter* oversamplingParam = nullptr;
    InternalParameter* bypassParam = nullptr;

    /** Every model, at one oversampling factor: High runs them at 8x, Low at 4x. */
    template <int factor>
    struct Models
    {
        using Pedal = SaturationDsp::Pedals::CircuitPedal<factor>;

        /** The circuit that runs the model (Tube, or a pedal; the Turbo's switch picks one of two),
            or nullptr for the models that aren't one. */
        Pedal* pedal (Model, int circuit, bool turbo) noexcept;
        void setControls (const SaturationDsp::TapeControls&, const SaturationDsp::TransformerControls&,
                          const SaturationDsp::Pedals::Knobs& tubeKnobs, const SaturationDsp::OverdriveControls&,
                          const SaturationDsp::DistortionControls&, const SaturationDsp::Pedals::Knobs&,
                          const std::array<SaturationDsp::Pedals::Knobs, 4>& boostKnobs) noexcept;
        void prepare (double sampleRate, int channels);
        void prepare (Model, int circuit, bool turbo, double sampleRate, int channels);   // only the one
        void reset() noexcept;
        void reset (Model, int circuit, bool turbo) noexcept;
        void process (Model, int circuit, bool turbo, float* const* data, int numChannels, int numSamples) noexcept;

        SaturationDsp::TapeModel<factor> tape;
        SaturationDsp::TransformerModel<factor> transformer;
        SaturationDsp::OverdriveModel<factor> overdrive;
        SaturationDsp::DistortionModel<factor> distortion;
        Pedal tube { SaturationDsp::Pedals::TubePreamp::design };
        Pedal transparent { SaturationDsp::Pedals::Transparent::design },
              turboNormal { SaturationDsp::Pedals::TurboDrive::normal },
              turboBoosted { SaturationDsp::Pedals::TurboDrive::boosted },
              cleanBlend { SaturationDsp::Pedals::CleanBlend::design },
              scooped { SaturationDsp::Pedals::Scooped::design },
              led { SaturationDsp::Pedals::ThreeBand::design },
              contour { SaturationDsp::Pedals::Contour::design },
              germanium { SaturationDsp::Pedals::GermaniumFuzz::design },
              twoStage { SaturationDsp::Pedals::TwoStageFuzz::design },
              trebleBoost { SaturationDsp::Pedals::TrebleBooster::design },
              opAmpBoost { SaturationDsp::Pedals::OpAmpBooster::design },
              jfetBoost { SaturationDsp::Pedals::JfetBooster::design },
              tubeBoost { SaturationDsp::Pedals::TubeBooster::design };

        /** The drive pedals', which share their knobs (the boosts' then replaced). */
        std::array<Pedal*, 13> pedals() noexcept
        {
            return { &transparent, &turboNormal, &turboBoosted, &cleanBlend, &scooped, &led, &contour, &germanium, &twoStage,
                     &trebleBoost, &opAmpBoost, &jfetBoost, &tubeBoost };
        }
        std::array<Pedal*, 4> boosts() noexcept { return { &trebleBoost, &opAmpBoost, &jfetBoost, &tubeBoost }; }
    };

    /** Every model's controls, from the parameters. */
    struct ControlSet
    {
        SaturationDsp::TapeControls t;
        SaturationDsp::TransformerControls x;
        SaturationDsp::Pedals::Knobs u;   // Tube's: Character as its gain
        SaturationDsp::OverdriveControls o;
        SaturationDsp::DistortionControls d;
        SaturationDsp::Pedals::Knobs k;
        std::array<SaturationDsp::Pedals::Knobs, 4> b;
    };
    ControlSet makeControls() const;

    bool lowOversampling() const noexcept { return oversamplingParam->getIndex() == 1; }
    bool turboOn() const noexcept { return turboParam->getIndex() == 1; }

    /** The Turbo's switch, where it picks the circuit (the Overdrive's Turbo), so that it doesn't reset
        any other. */
    bool turboFor (Model model, int circuit) const noexcept
    {
        return turboOn() && model == Model::overdrive && circuit == (int) OverdriveCircuit::turbo;
    }
    void processRunning (juce::AudioBuffer<float>&, int numChannels) noexcept;     // on the model running
    void resetModel (Model, int circuit, bool turbo, bool low) noexcept;
    void processModel (Model, int circuit, bool turbo, bool low, float* const* data, int numChannels, int numSamples) noexcept;

    Models<SaturationDsp::oversampling> high;
    Models<4> low;
    Model runningModel = Model::tape;
    int runningCircuit = 0;
    bool runningTurbo = false, runningLow = false;
    ModelSwitch modelSwitch;
    double currentSampleRate = 48000.0;
    float bypassMix = 0.0f;                  // 0 processing, 1 passing the (delayed) input through
    float blendMix = 1.0f;                   // Blend as it moves: 1 the model alone, 0 the (delayed) input
    juce::AudioBuffer<float> dryBuffer;
    std::vector<std::array<float, SaturationDsp::latencySamples>> dryDelay;   // per channel, a ring
    int dryDelayPosition = 0;

    // The factory presets, then the user's (see Curve::EffectPresets). Loading one leaves bypass, oversampling as they are
    static std::vector<Curve::EffectPresets::Preset> makeFactoryPresets (Kind);
    Curve::EffectPresets presets;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SaturationNode)
};

//==============================================================================
/** The Drive plug-in: SaturationNode's drive pedals. */
class DriveNode final : public SaturationNode
{
public:
    DriveNode() : SaturationNode (Kind::drive) {}
};
