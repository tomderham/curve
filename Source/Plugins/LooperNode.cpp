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

#include "LooperNode.h"
#include "FileResampler.h"
#include "AudioWake.h"
#include "ClickSound.h"

// The node's processing and state. Its window is in LooperEditor.cpp, so tests can build this
// without JUCE's UI

//==============================================================================
LooperNode::LooperNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                            .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    // Each acts when set on, then goes back off, so a footswitch's toggles and presses both work
    const auto add = [this] (const char* id, const char* name, InternalParameter*& p)
    {
        auto param = InternalParameter::makeBool (id, name, false, false);
        p = param.get();
        addHostedParameter (std::move (param));
        p->addListener (this);
    };

    add ("loop",  "Loop",       loopParam);
    add ("stop",  "Stop/Play",  stopParam);
    add ("undo",  "Undo/Redo",  undoParam);
    add ("clear", "Clear",      clearParam);

    InternalParameter::Options levelOptions;
    levelOptions.valueToText = [] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; };
    levelOptions.textToValue = [] (const juce::String& t) { return t.getFloatValue() / 100.0f; };
    auto levelP = std::make_unique<InternalParameter> ("level", "Loop Volume", juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f, levelOptions);
    levelParam = levelP.get();
    addHostedParameter (std::move (levelP));

    InternalParameter::Options feedbackOptions;
    feedbackOptions.valueToText = [] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; };
    feedbackOptions.textToValue = [] (const juce::String& t) { return t.equalsIgnoreCase ("kept") ? 1.0f : t.getFloatValue() / 100.0f; };
    auto feedbackP = std::make_unique<InternalParameter> ("feedback", "Older Layers", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f, feedbackOptions);
    feedbackParam = feedbackP.get();
    addHostedParameter (std::move (feedbackP));

    auto reverseP = InternalParameter::makeBool ("reverse", "Reverse", false, false);
    reverseParam = reverseP.get();
    addHostedParameter (std::move (reverseP));

    auto halfSpeedP = InternalParameter::makeBool ("halfSpeed", "Half Speed", false, false);
    halfSpeedParam = halfSpeedP.get();
    addHostedParameter (std::move (halfSpeedP));

    add ("playOnce", "Play Once", playOnceParam);

    // After the others, so their indices, and the MIDI mapped to them, stay as they were
    auto bypassP = InternalParameter::makeBool ("bypass", "Bypass", false);
    bypassParam = bypassP.get();
    addHostedParameter (std::move (bypassP));
}

LooperNode::~LooperNode()
{
    stopTimer();
    cancelPendingUpdate();

    for (auto* p : { loopParam, stopParam, undoParam, clearParam, playOnceParam })
        p->removeListener (this);
}

void LooperNode::prepareToPlay (double sampleRate, int)
{
    const auto rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    const auto samples = (int) (rate * maxSeconds);

    // Kept through a re-prepare at the same rate, e.g. a change elsewhere in the graph
    if (! juce::approximatelyEqual (rate, currentSampleRate) || loops[0].getNumSamples() != samples)
    {
        // At another rate, the loop is taken along, at its own pitch, stopped, with nothing to undo:
        // the one waiting to be loaded, if there is one. A recording not finished isn't a loop yet
        const auto current = getState();
        juce::AudioBuffer<float> kept;
        int keptLength = 0;

        if (loadedLoop != nullptr)
        {
            kept = std::move (*loadedLoop);
            keptLength = kept.getNumSamples();
        }
        else if (current == State::playing || current == State::overdubbing || current == State::stopped)
        {
            kept.makeCopyOf (loops[active.load()]);
            keptLength = loopLength.load();
        }

        const auto ratio = currentSampleRate / rate;
        const auto keptLayers = juce::jmax (1, loadedLoop != nullptr ? 1 : layers.load()), keptBars = loadedLoop != nullptr ? 0 : bars.load();
        currentSampleRate = rate;

        for (auto& loop : loops)
        {
            loop.setSize (2, samples);
            loop.clear();
        }

        state = (int) State::empty;
        loopLength = recordedLength = position = targetLength = layers = bars = countInBeat = 0;
        hasUndo = undone = false;
        readPosition = 0.0;
        fadeGain = 1.0f;
        fadeStep = fadeInStep = 0.0f;
        fadingOut = playingOnce = recordHalf = false;
        restartAfterFade = halfPending = wasBypassed = false;
        dubIndex = -1;
        pendingRequest.store (none);

        loadedLoop.reset();

        if (keptLength > 0)
        {
            const auto length = juce::jlimit (1, samples, juce::roundToInt (keptLength / ratio));

            for (int ch = 0; ch < 2; ++ch)
                FileResampler::resample (kept.getReadPointer (juce::jmin (ch, kept.getNumChannels() - 1)), keptLength, ratio,
                                         loops[active.load()].getWritePointer (ch), length);

            loopLength = length;
            layers = keptLayers;
            bars = keptBars;
            state = (int) State::stopped;
        }
    }

    level.reset (rate, 0.05);
    level.setCurrentAndTargetValue (levelParam->get());
}

void LooperNode::parameterValueChanged (int index, float newValue)
{
    if (newValue < 0.5f)
        return;

    if (index == loopParam->getParameterIndex())        ++pressedLoop;
    else if (index == stopParam->getParameterIndex())   ++pressedStop;
    else if (index == undoParam->getParameterIndex())   ++pressedUndo;
    else if (index == clearParam->getParameterIndex())  ++pressedClear;
    else if (index == playOnceParam->getParameterIndex()) ++pressedOnce;
    else return;

    triggerAsyncUpdate();
}

// On the message thread: what each press asks the audio thread to do
void LooperNode::handleAsyncUpdate()
{
    // The audio thread takes the press, so it needs the interface back if it was released. Asked
    // for here: the press may have come on MIDI's or the audio thread
    Curve::AudioWake::request();

    // Back off, without telling anyone, so the next press sets them on again
    for (auto* p : { loopParam, stopParam, undoParam, clearParam, playOnceParam })
        p->setValue (0.0f);

    takePresses();
}

// On the message thread
void LooperNode::takePresses()
{
    // Off, as a pedal switched off: presses do nothing, rather than act once it's on again
    if (bypassParam->isOn())
    {
        loadedLoop.reset();

        for (auto* presses : { &pressedLoop, &pressedStop, &pressedUndo, &pressedClear, &pressedOnce })
            presses->store (0);

        stopTimer();
        waitingSince = 0;
        return;
    }

    // One press per request, so none overwrites another before the audio thread has it, and each is
    // taken in the state the last left it in. If the audio thread hasn't taken the last yet, e.g.
    // between blocks, it's tried again in a moment
    while (pendingRequest.load (std::memory_order_acquire) == none)
    {
        const auto take = [] (std::atomic<int>& presses)
        {
            if (presses.load() <= 0)
                return false;

            --presses;
            return true;
        };

        const auto s = getState();

        if (loadedLoop != nullptr)
        {
            // Into the copy that isn't played: the audio thread only swaps copies when asked, and
            // nothing's waiting for it to
            auto& into = loops[1 - active.load()];
            const auto length = juce::jmin (loadedLoop->getNumSamples(), into.getNumSamples());

            for (int ch = 0; ch < into.getNumChannels(); ++ch)
                into.copyFrom (ch, 0, *loadedLoop, juce::jmin (ch, loadedLoop->getNumChannels() - 1), 0, length);

            loadedLoop.reset();
            loadedLength = length;
            request (load);
        }
        else if (take (pressedClear))
        {
            request (clear);
        }
        else if (take (pressedLoop))
        {
            switch (s)
            {
                case State::empty:       request (record); break;
                case State::waiting:
                case State::countIn:     request (cancel); break;
                case State::recording:   request (closeLoop); break;
                case State::overdubbing: request (endOverdub); break;
                case State::stopped:     request (play); break;

                case State::playing:
                {
                    // What it was before this overdub, to go back to. Nothing's waiting for the audio
                    // thread, so it can't swap the copies meanwhile; it says there's an undo once it
                    // starts the overdub
                    const auto from = active.load(), to = 1 - from;
                    const auto length = getLoopLength();

                    for (int ch = 0; ch < loops[to].getNumChannels(); ++ch)
                        loops[to].copyFrom (ch, 0, loops[from], ch, 0, length);

                    request (overdub);
                    break;
                }
            }
        }
        else if (take (pressedStop))
        {
            request (s == State::stopped ? play : s == State::waiting || s == State::countIn ? cancel : stop);
        }
        else if (take (pressedUndo))
        {
            request (undo);
        }
        else if (take (pressedOnce))
        {
            request (playOnce);
        }
        else
        {
            stopTimer();
            waitingSince = 0;
            return;
        }
    }

    // Waiting for the audio thread to take the last: tried again in a moment, unless there's
    // nothing more to take. Less often after a while, e.g. with the audio stopped, when it could
    // be a long wait
    if (loadedLoop == nullptr && pressedLoop.load() <= 0 && pressedStop.load() <= 0 && pressedUndo.load() <= 0 && pressedClear.load() <= 0
        && pressedOnce.load() <= 0)
    {
        stopTimer();
        waitingSince = 0;
        return;
    }

    const auto now = juce::Time::getMillisecondCounter();

    if (waitingSince == 0)
        waitingSince = now;

    startTimer (now - waitingSince > 1000 ? 250 : 5);
}

//==============================================================================
// Audio thread

void LooperNode::beginRecording()
{
    recordedLength = 0;
    targetLength = 0;
    position = 0;
    layers = 0;
    bars = 0;
    countInBeat = 0;
    hasUndo = false;
    playingOnce = false;
    recordHalf = halfSpeedParam->isOn();
    halfPending = false;
    halfSum[0] = halfSum[1] = 0.0f;
    state = (int) State::recording;
}

// Ends the first recording, as a whole number of bars if syncing: recording on to the end of the bar
// if it's short of it, or cut back to it if it's past it, with the loop then playing on from where
// that leaves it. Recorded at half speed, a bar is half as many of the loop's samples
void LooperNode::finishRecording (bool thenStop, double samplesPerRealBar)
{
    const auto samplesPerBar = samplesPerRealBar * (recordHalf.load() ? 0.5 : 1.0);
    const auto maxLength = loops[0].getNumSamples();
    const auto recorded = recordedLength.load();

    if (recorded < (int) (currentSampleRate * 0.1))
    {
        state = (int) State::empty;
        recordedLength = 0;
        return;
    }

    int length = recorded, numBars = 0;

    if (syncToTempo.load() && samplesPerBar > 0.0)
    {
        numBars = juce::jmax (1, juce::roundToInt (recorded / samplesPerBar));
        length = juce::jmin (maxLength, (int) (numBars * samplesPerBar));

        if (length > recorded && ! thenStop)
        {
            bars = numBars;
            targetLength = length;
            return;
        }
    }

    loopLength = juce::jmin (length, recorded);

    // Whole bars only if that's what it is: not stopped short of them, or cut at the longest loop
    bars = numBars > 0 && loopLength.load() == (int) (numBars * samplesPerBar) ? numBars : 0;
    smoothSeam (loopLength.load());
    position = thenStop ? 0 : (recorded - loopLength.load()) % juce::jmax (1, loopLength.load());
    readPosition = position.load();
    layers = 1;
    targetLength = 0;
    fadeGain = 1.0f;
    fadeStep = 0.0f;
    fadingOut = false;
    state = (int) (thenStop ? State::stopped : State::playing);
}

void LooperNode::startFade (double seconds)
{
    fadeStep = (float) (1.0 / juce::jmax (1.0, seconds * currentSampleRate));
    fadeInStep = 0.0f;
    fadingOut = true;
}

// Where it starts playing: its end, reversed
void LooperNode::jumpToStart()
{
    const auto length = loopLength.load();
    readPosition = reverseParam->isOn() && length > 0 ? (double) (length - 1) : 0.0;
    position = (int) readPosition;
}

// Play Once: from the start, then it stops. Stopped, it starts there, faded in so it doesn't click;
// playing, it fades down over a few milliseconds and then starts there
void LooperNode::startOnce()
{
    const auto s = getState();

    if (loopLength.load() <= 0 || ! (s == State::playing || s == State::overdubbing || s == State::stopped))
        return;

    if (s == State::overdubbing)
    {
        ++layers;
        state = (int) State::playing;
    }

    playingOnce = true;
    fadingOut = false;

    if (s == State::stopped)
    {
        jumpToStart();
        fadeGain = 0.0f;
        fadeInStep = (float) (1.0 / juce::jmax (1.0, 0.005 * currentSampleRate));
        fadeStep = 0.0f;
        restartAfterFade = false;
        state = (int) State::playing;
        return;
    }

    restartAfterFade = true;
    fadeInStep = 0.0f;
    fadeStep = (float) (1.0 / juce::jmax (1.0, 0.003 * currentSampleRate));
}

// Where the loop's end meets its start, a few milliseconds faded out and in, so a loop that ends
// mid-note doesn't click each time round
void LooperNode::smoothSeam (int length)
{
    auto& loop = loops[active.load (std::memory_order_relaxed)];
    const auto fadeLength = juce::jmin (length / 4, (int) (0.004 * currentSampleRate));

    if (fadeLength < 2)
        return;

    for (int ch = 0; ch < loop.getNumChannels(); ++ch)
    {
        loop.applyGainRamp (ch, 0, fadeLength, 0.0f, 1.0f);
        loop.applyGainRamp (ch, length - fadeLength, fadeLength, 1.0f, 0.0f);
    }
}

void LooperNode::handleRequest (Request r, double samplesPerBar)
{
    const auto s = getState();

    switch (r)
    {
        case record:
            if (s == State::empty)
            {
                switch (getStart())
                {
                    case Start::now:
                        beginRecording();
                        break;

                    case Start::countIn:
                        countInLength = juce::jmax (1, (int) samplesPerBar);
                        countInBeats = juce::jlimit (1, 32, beatsPerBar.load (std::memory_order_relaxed));
                        countInDone = 0;
                        countInBeat = 1;
                        hasUndo = false;
                        state = (int) State::countIn;
                        break;

                    case Start::onSound:
                        hasUndo = false;
                        state = (int) State::waiting;
                        break;
                }
            }
            break;

        case cancel:
            if (s == State::waiting || s == State::countIn)
            {
                countInBeat = 0;
                state = (int) State::empty;
            }
            break;

        case closeLoop:
            if (s == State::recording && targetLength.load() == 0)
                finishRecording (false, samplesPerBar);
            break;

        case overdub:
            if (s == State::playing)
            {
                // Overdubbing as it fades out brings it back, up from where it had got to
                if (fadeStep > 0.0f)
                    fadeInStep = 1.0f / (float) juce::jmax (1.0, currentSampleRate * 0.005);

                fadeStep = 0.0f;
                fadingOut = false;
                playingOnce = false;    // Overdubbing loops
                restartAfterFade = false;
                hasUndo = true;     // The copy from before it, made as it was asked for
                undone = false;
                state = (int) State::overdubbing;
            }
            else
            {
                // Not started, e.g. it had stopped meanwhile: the copy made for it isn't an undo
                hasUndo = false;
                undone = false;
            }
            break;

        case endOverdub:
            if (s == State::overdubbing)
            {
                state = (int) State::playing;
                ++layers;
            }
            break;

        case stop:
            if (s == State::recording)
            {
                // Closes the loop and plays it, as the main control does
                if (targetLength.load() == 0)
                    finishRecording (false, samplesPerBar);
            }
            else if (s == State::waiting || s == State::countIn)
            {
                state = (int) State::empty;
            }
            else if (s == State::playing || s == State::overdubbing)
            {
                if (s == State::overdubbing)
                {
                    ++layers;
                    state = (int) State::playing;
                }

                // A short fade, so it doesn't click; pressed again as it fades out, it stops at once
                playingOnce = false;
                restartAfterFade = false;
                startFade (fadeOnStop.load() && ! fadingOut.load() ? 3.0 : 0.01);
            }
            break;

        case play:
            if (s == State::stopped && loopLength.load() > 0)
            {
                jumpToStart();
                playingOnce = false;
                restartAfterFade = false;

                // Faded in over 5 ms, so starting it doesn't click
                fadeGain = 0.0f;
                fadeInStep = (float) (1.0 / juce::jmax (1.0, 0.005 * currentSampleRate));
                fadeStep = 0.0f;
                fadingOut = false;
                state = (int) State::playing;
            }
            break;

        case undo:
            dubIndex = -1; // Not added to the loop it goes back from, or to
            if (s == State::overdubbing)
            {
                state = (int) State::playing;
                ++layers;
            }

            if (hasUndo.load())
            {
                active = 1 - active.load();
                undone = ! undone.load();
                layers += undone.load() ? -1 : 1;
                ++undoCount;
            }
            break;

        case playOnce:
            if (s == State::recording)
            {
                // Closed as Stop used to: as recorded, or cut back to whole bars; or, recording on
                // to the end of the bar, it plays once from there
                if (targetLength.load() > 0)
                {
                    playingOnce = true;
                    break;
                }

                finishRecording (true, samplesPerBar);
            }

            startOnce();
            break;

        case load:
            // The file, put in the other copy: played from now, stopped, with nothing to undo
            dubIndex = -1;
            active = 1 - active.load();
            loopLength = loadedLength.load();
            recordedLength = targetLength = position = bars = countInBeat = 0;
            layers = 1;
            hasUndo = undone = false;
            playingOnce = recordHalf = false;
            restartAfterFade = false;
            readPosition = 0.0;
            fadeGain = 1.0f;
            fadeStep = fadeInStep = 0.0f;
            fadingOut = false;
            state = (int) State::stopped;
            break;

        case clear:
            dubIndex = -1;
            playingOnce = false;
            restartAfterFade = false;
            state = (int) State::empty;
            loopLength = recordedLength = position = targetLength = layers = bars = countInBeat = 0;
            hasUndo = undone = false;
            readPosition = 0.0;
            fadeGain = 1.0f;
            fadeStep = 0.0f;
            fadingOut = false;
            break;

        case none:
            break;
    }
}

// Bypassed: a take or overdub is closed and kept, and the loop stops, quickly faded so it doesn't
// click. Then only what comes in passes through
void LooperNode::switchOff (double samplesPerBar)
{
    switch (getState())
    {
        case State::waiting:
        case State::countIn:
            countInBeat = 0;
            state = (int) State::empty;
            break;

        case State::recording:
            finishRecording (true, samplesPerBar);
            break;

        case State::overdubbing:
            ++layers;
            state = (int) State::playing;
            [[fallthrough]];

        case State::playing:
            playingOnce = false;
            restartAfterFade = false;
            startFade (0.01);
            break;

        case State::empty:
        case State::stopped:
            break;
    }
}

// The first take: what comes in passes through, and is kept. How much it took: less than asked if
// the loop closed, so the rest plays
int LooperNode::recordInto (juce::AudioBuffer<float>& buffer, int start, int num)
{
    auto& loop = loops[active.load (std::memory_order_relaxed)];
    const auto maxLength = loop.getNumSamples();
    const auto numChannels = juce::jmin (2, buffer.getNumChannels(), loop.getNumChannels());

    if (numChannels <= 0)
        return num;

    auto recorded = recordedLength.load();
    const auto target = targetLength.load();

    auto limit = maxLength - recorded;

    if (target > 0)
        limit = juce::jmin (limit, target - recorded);

    int n = 0;      // What it took of what came in

    if (recordHalf.load (std::memory_order_relaxed))
    {
        // At half speed: a sample of the loop for each two that come in, their average, as an
        // overdub at half speed adds them
        int written = 0;

        for (; n < num && written < limit; ++n)
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                const auto x = buffer.getSample (juce::jmin (ch, numChannels - 1), start + n);

                if (! halfPending)
                    halfSum[ch] = x;
                else if (ch < loop.getNumChannels())
                    loop.setSample (ch, recorded + written, 0.5f * (halfSum[ch] + x));
            }

            if (halfPending)
                ++written;

            halfPending = ! halfPending;
        }

        recorded += written;
    }
    else
    {
        n = juce::jlimit (0, num, limit);

        for (int ch = 0; ch < numChannels; ++ch)
            loop.copyFrom (ch, recorded, buffer, ch, start, n);

        // Mono in, both sides of the loop
        if (numChannels == 1 && loop.getNumChannels() > 1)
            loop.copyFrom (1, recorded, buffer, 0, start, n);

        recorded += n;
    }

    recordedLength = recorded;

    if (target > 0 && recorded >= target)
    {
        // To the end of the bar: closed exactly there
        loopLength = target;
        smoothSeam (target);
        position = 0;
        readPosition = reverseParam->isOn() ? target - 1 : 0;
        layers = 1;
        targetLength = 0;
        state = (int) State::playing;
    }
    else if (recorded >= maxLength)
    {
        // As long as it can be: closed there
        loopLength = maxLength;
        smoothSeam (maxLength);
        readPosition = reverseParam->isOn() ? (double) (maxLength - 1) : 0.0;
        position = (int) readPosition;
        layers = 1;
        bars = 0;
        state = (int) State::playing;
    }

    return n > 0 ? n : num;
}

// The loop over what comes in, overdubbing onto it if it is. How much it took: less than asked if
// it faded out and stopped
int LooperNode::playLoop (juce::AudioBuffer<float>& buffer, int start, int num)
{
    const auto activeLoop = active.load (std::memory_order_relaxed);
    auto& loop = loops[activeLoop];
    const auto length = loopLength.load();

    if (length <= 0)
        return num;

    const bool dubbing = getState() == State::overdubbing;
    const auto rate = (halfSpeedParam->isOn() ? 0.5 : 1.0) * (reverseParam->isOn() ? -1.0 : 1.0);
    const auto speed = (float) std::abs (rate);

    // What's there is kept this much each time round, as what came in over a sample is added
    const auto keep = feedbackParam->get();

    const auto addDub = [this, keep]
    {
        if (dubIndex >= 0)
        {
            auto& dubbed = loops[dubLoop];

            if (dubIndex < dubbed.getNumSamples())
                for (int ch = 0; ch < juce::jmin (2, dubbed.getNumChannels()); ++ch)
                {
                    auto& sample = dubbed.getWritePointer (ch)[dubIndex];
                    sample = sample * keep + dubSum[ch];
                }
        }

        dubIndex = -1;
        dubSum[0] = dubSum[1] = 0.0f;
    };

    // Overdubbing's ended: what came in last is added
    if (! dubbing)
        addDub();

    const auto numOut = juce::jmin (2, buffer.getNumChannels());

    if (numOut == 0)
        return num;
    const auto numLoop = loop.getNumChannels();
    const auto onceFade = juce::jmax (1.0, 0.003 * currentSampleRate);

    for (int i = 0; i < num; ++i)
    {
        const bool onceEnding = playingOnce.load (std::memory_order_relaxed) && ! restartAfterFade;
        auto gain = level.getNextValue() * fadeGain;

        // Playing once, faded out over its last few milliseconds: overdubs can leave sound at the seam
        if (onceEnding)
        {
            const auto left = (rate > 0.0 ? (double) length - readPosition : readPosition + 1.0) / speed;
            gain *= (float) juce::jlimit (0.0, 1.0, left / onceFade);
        }
        const auto index = juce::jlimit (0, length - 1, (int) readPosition);
        const auto next = index + 1 < length ? index + 1 : 0;
        const auto frac = (float) (readPosition - (double) index);

        // On to another sample, overdubbing: what came in over the last is added to it
        if (dubbing && (index != dubIndex || activeLoop != dubLoop))
        {
            addDub();
            dubIndex = index;
            dubLoop = activeLoop;
        }

        // What came in, before the loop's added to it
        float in[2] = {};

        for (int ch = 0; ch < numOut; ++ch)
            in[ch] = buffer.getSample (ch, start + i);

        for (int ch = 0; ch < juce::jmax (numOut, numLoop); ++ch)
        {
            auto* stored = loop.getWritePointer (juce::jmin (ch, numLoop - 1));
            const auto played = stored[index] + (stored[next] - stored[index]) * frac;
            const auto input = in[juce::jmin (ch, numOut - 1)];

            if (ch < numOut)
                buffer.getWritePointer (ch)[start + i] = input + played * gain;

            // Mono in, onto both sides of the loop. At half speed each sample is passed twice, so
            // each pass adds half
            if (dubbing && ch < numLoop && ch < 2)
                dubSum[ch] += input * speed;
        }

        if (fadeInStep > 0.0f)
        {
            fadeGain = juce::jmin (1.0f, fadeGain + fadeInStep);

            if (fadeGain >= 1.0f)
                fadeInStep = 0.0f;
        }

        if (fadeStep > 0.0f)
        {
            fadeGain -= fadeStep;

            if (fadeGain <= 0.0f && restartAfterFade)
            {
                // Play Once as it played: from the start, faded in
                restartAfterFade = false;
                fadeGain = 0.0f;
                fadeStep = 0.0f;
                fadeInStep = (float) (1.0 / juce::jmax (1.0, 0.005 * currentSampleRate));
                jumpToStart();
                continue;
            }

            if (fadeGain <= 0.0f)
            {
                fadeGain = 1.0f;
                playingOnce = false;
                fadeStep = 0.0f;
                fadingOut = false;
                position = 0;
                readPosition = 0.0;
                state = (int) State::stopped;
                return i + 1;
            }
        }

        readPosition += rate;
        bool wrapped = true;

        if (readPosition >= (double) length)
            readPosition -= (double) length;
        else if (readPosition < 0.0)
            readPosition += (double) length;
        else
            wrapped = false;

        // Played once round: it stops at the seam, where the loop is faded to nothing
        if (wrapped && playingOnce.load (std::memory_order_relaxed) && ! restartAfterFade)
        {
            playingOnce = false;
            fadeGain = 1.0f;
            fadeStep = fadeInStep = 0.0f;
            position = 0;
            readPosition = 0.0;
            state = (int) State::stopped;
            return i + 1;
        }
    }

    position = (int) readPosition;
    return num;
}

// A bar of clicks, the first of it higher, as a metronome's: a click a beat of the time signature
void LooperNode::addClicks (juce::AudioBuffer<float>& buffer, int start, int num)
{
    const auto beatLength = (double) countInLength / countInBeats;
    int beat = 0;

    for (int i = 0; i < num; ++i)
    {
        const auto t = (double) (countInDone + i);
        beat = juce::jlimit (0, countInBeats - 1, (int) (t / beatLength));

        if (const auto sample = Curve::Click::sample (t - beat * beatLength, currentSampleRate, beat == 0); sample != 0.0f)
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                buffer.getWritePointer (ch)[start + i] += sample;
    }

    if (num > 0)
        countInBeat = beat + 1;
}

void LooperNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    // A bar at the preset's tempo, in its time signature
    double bpm = 120.0;
    juce::AudioPlayHead::TimeSignature sig;

    if (auto* head = getPlayHead())
    {
        if (const auto pos = head->getPosition())
        {
            if (const auto b = pos->getBpm(); b.hasValue() && *b > 0.0)
                bpm = *b;

            if (const auto t = pos->getTimeSignature(); t.hasValue() && t->numerator > 0 && t->denominator > 0)
                sig = *t;
        }
    }

    tempo.store (bpm, std::memory_order_relaxed);
    beatsPerBar.store (sig.numerator, std::memory_order_relaxed);
    beatUnit.store (sig.denominator, std::memory_order_relaxed);
    const auto samplesPerBar = currentSampleRate * 60.0 / bpm * (sig.numerator * 4.0 / sig.denominator);

    // Taken once it's been acted on, not before: until then the message thread leaves the copies
    // alone, e.g. one an undo is about to swap to
    const auto request = (Request) pendingRequest.load (std::memory_order_acquire);
    const bool bypassed = bypassParam->isOn();

    if (bypassed)
    {
        if (! wasBypassed)
            switchOff (samplesPerBar);
    }
    else
    {
        handleRequest (request, samplesPerBar);
    }

    if (request != none)
        pendingRequest.store (none, std::memory_order_release);

    wasBypassed = bypassed;
    level.setTargetValue (levelParam->get());

    const auto numSamples = buffer.getNumSamples();
    const auto threshold = juce::Decibels::decibelsToGain (soundThresholdDb);

    // In parts, as what it's doing can change within a block: a count-in ends, sound begins, or the
    // loop closes at the end of a bar
    for (int i = 0; i < numSamples;)
    {
        switch (getState())
        {
            case State::waiting:
            {
                int j = i;

                for (; j < numSamples; ++j)
                {
                    bool loud = false;

                    for (int ch = 0; ch < buffer.getNumChannels() && ! loud; ++ch)
                        loud = std::abs (buffer.getSample (ch, j)) > threshold;

                    if (loud)
                        break;
                }

                if (j < numSamples)
                    beginRecording();

                i = j;
                break;
            }

            case State::countIn:
            {
                const auto n = juce::jmin (numSamples - i, countInLength - countInDone);
                addClicks (buffer, i, n);
                countInDone += n;
                i += n;

                if (countInDone >= countInLength)
                    beginRecording();
                break;
            }

            case State::recording:
                i += recordInto (buffer, i, numSamples - i);
                break;

            case State::playing:
            case State::overdubbing:
                i += playLoop (buffer, i, numSamples - i);
                break;

            case State::empty:
            case State::stopped:
                i = numSamples;
                break;
        }
    }
}

//==============================================================================
void LooperNode::getOverview (std::vector<float>& peaks, int numColumns) const
{
    const auto s = getState();
    const auto length = s == State::recording ? getRecordedLength() : getLoopLength();
    peaks.assign ((size_t) numColumns, 0.0f);

    if (s == State::empty || s == State::waiting || s == State::countIn)
        return;

    // While recording, along the time it'll take, or four seconds, so it grows across
    const auto target = targetLength.load();
    const auto span = s == State::recording ? juce::jmax (length, target, (int) (currentSampleRate * 4.0)) : length;

    if (length <= 0 || span <= 0)
        return;

    const auto& loop = loops[active.load()];
    const auto perColumn = juce::jmax (1, span / numColumns);

    for (int c = 0; c < numColumns; ++c)
    {
        const auto first = c * perColumn;

        if (first >= length)
            break;

        const auto count = juce::jmin (perColumn, length - first);
        float peak = 0.0f;

        // A sample of each column is enough to draw it
        for (int i = 0; i < count; i += juce::jmax (1, count / 64))
            for (int ch = 0; ch < loop.getNumChannels(); ++ch)
                peak = juce::jmax (peak, std::abs (loop.getSample (ch, first + i)));

        peaks[(size_t) c] = juce::jmin (1.0f, peak);
    }
}

bool LooperNode::saveLoop (const juce::File& file)
{
    const auto length = getLoopLength();

    if (length <= 0)
        return false;

    // Written beside it, then put in its place, so a file that's there isn't lost if this fails
    const juce::TemporaryFile temp (file);
    std::unique_ptr<juce::OutputStream> stream (temp.getFile().createOutputStream().release());

    if (stream == nullptr)
        return false;

    const auto options = juce::AudioFormatWriterOptions().withSampleRate (currentSampleRate)
                                                         .withNumChannels (2)
                                                         .withBitsPerSample (24);

    // A copy, taken at once, so the file is the loop as it was when saved, however long the
    // writing takes: an overdub, undo or clear meanwhile, e.g. from a footswitch, changes the loop
    juce::AudioBuffer<float> copy (2, length);

    for (int ch = 0; ch < 2; ++ch)
        copy.copyFrom (ch, 0, loops[active.load()], juce::jmin (ch, loops[0].getNumChannels() - 1), 0, length);

    {
        auto writer = juce::WavAudioFormat().createWriterFor (stream, options);

        if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (copy, 0, length))
            return false;
    }

    return temp.overwriteTargetFileWithTemporary();
}

bool LooperNode::canLoad (const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    return file.existsAsFile() && formats.findFormatForFileExtension (file.getFileExtension()) != nullptr;
}

// Message thread
LooperNode::LoadResult LooperNode::loadLoop (const juce::File& file)
{
    const auto maxLength = getMaxLength();

    if (maxLength <= 0 || bypassParam->isOn())
        return LoadResult::notReady;

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    // Nor at a rate no real file has: a damaged header
    if (reader == nullptr || reader->lengthInSamples <= 0 || ! (reader->sampleRate >= 1000.0 && reader->sampleRate <= 768000.0) || reader->numChannels <= 0)
        return LoadResult::unreadable;

    // As much of it as makes the longest loop, at the Looper's rate
    const auto ratio = reader->sampleRate / currentSampleRate;
    const auto fileLength = (juce::int64) reader->lengthInSamples;
    const auto wanted = (juce::int64) std::ceil ((double) maxLength * ratio) + 256; // past the end, for the resampling
    const auto toRead = (int) juce::jmin (fileLength, wanted);
    const auto length = juce::jmin (maxLength, (int) std::floor ((double) toRead / ratio));

    if (length < (int) (currentSampleRate * 0.1))
        return LoadResult::unreadable;

    juce::AudioBuffer<float> source (2, toRead);
    source.clear();

    if (! reader->read (&source, 0, toRead, 0, true, reader->numChannels > 1))
        return LoadResult::unreadable;

    // Mono, on both sides
    if (reader->numChannels == 1)
        source.copyFrom (1, 0, source, 0, 0, toRead);

    auto loop = std::make_unique<juce::AudioBuffer<float>> (2, length);

    for (int ch = 0; ch < 2; ++ch)
    {
        if (juce::approximatelyEqual (ratio, 1.0))
        {
            loop->copyFrom (ch, 0, source, ch, 0, length);
        }
        else
        {
            FileResampler::resample (source.getReadPointer (ch), toRead, ratio, loop->getWritePointer (ch), length);
        }
    }

    // Its ends faded over a few milliseconds, as a recorded loop's are, so it doesn't click each time round
    const auto fade = juce::jmin (length / 4, (int) (0.004 * currentSampleRate));

    if (fade >= 2)
        for (int ch = 0; ch < 2; ++ch)
        {
            loop->applyGainRamp (ch, 0, fade, 0.0f, 1.0f);
            loop->applyGainRamp (ch, length - fade, fade, 1.0f, 0.0f);
        }

    const bool shortened = (double) fileLength / ratio > (double) maxLength + 1.0;

    // Taken with the presses, once the audio thread has the last of them
    loadedLoop = std::move (loop);
    takePresses();
    return shortened ? LoadResult::shortened : LoadResult::loaded;
}

void LooperNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("LOOPER");
    xml.setAttribute ("syncToTempo", syncToTempo.load());
    xml.setAttribute ("start", startMode.load());
    xml.setAttribute ("fadeOut", fadeOnStop.load());
    xml.setAttribute ("level", (double) levelParam->get());
    xml.setAttribute ("feedback", (double) feedbackParam->get());
    xml.setAttribute ("reverse", reverseParam->isOn());
    xml.setAttribute ("halfSpeed", halfSpeedParam->isOn());
    xml.setAttribute ("bypass", bypassParam->isOn());
    copyXmlToBinary (xml, destData);
}

void LooperNode::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        syncToTempo = xml->getBoolAttribute ("syncToTempo");
        startMode = juce::jlimit (0, (int) Start::onSound, xml->getIntAttribute ("start"));
        fadeOnStop = xml->getBoolAttribute ("fadeOut");
        levelParam->setValueNotifyingHost ((float) xml->getDoubleAttribute ("level", 1.0));
        feedbackParam->setValueNotifyingHost ((float) xml->getDoubleAttribute ("feedback", 1.0));
        reverseParam->setValueNotifyingHost (xml->getBoolAttribute ("reverse") ? 1.0f : 0.0f);
        halfSpeedParam->setValueNotifyingHost (xml->getBoolAttribute ("halfSpeed") ? 1.0f : 0.0f);
        bypassParam->setValueNotifyingHost (xml->getBoolAttribute ("bypass") ? 1.0f : 0.0f);
    }
}

bool LooperNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    return in == out && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}


void LooperNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = "Records, plays back and overdubs loops";
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = getName();
    description.uniqueId = 0x4C4F4F50; // "LOOP"
    description.isInstrument = false;
    description.numInputChannels = 2;
    description.numOutputChannels = 2;
}
