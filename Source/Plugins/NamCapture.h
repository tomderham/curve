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
#include "CaptureChain.h"

//==============================================================================
/**
    Makes a Neural Amp Modeler model of a chain of plug-ins: plays a test sound (see NamCaptureSignal)
    through copies of them, then has the trainer, a program in the app's Helpers folder, train on the answer.

    It takes minutes, so it isn't part of the node that starts it: it goes on with the window closed, or
    another preset loaded, and every NAM Capture shows it. One at a time. Message thread only.
*/
class NamCapture final : public juce::ChangeBroadcaster,
                         public juce::DeletedAtShutdown,
                         private juce::AsyncUpdater
{
public:
    /** Where to find what it uses; the app's own unless a test says otherwise. */
    struct Files
    {
        juce::File trainer, sounds;     // sounds: a folder with playing.flac and loudness.wav
        static Files ofApp();
    };

    NamCapture();
    ~NamCapture() override;

    static NamCapture& get();
    static NamCapture* getIfExists() noexcept;

    void setFiles (const Files& f)      { files = f; }

    /** Why this Mac can't, or empty. */
    juce::String whyNot() const;

    enum class Stage { idle, playing, asking, training, done, failed };
    Stage getStage() const noexcept     { return stage; }
    bool isBusy() const noexcept        { return stage == Stage::playing || stage == Stage::asking || stage == Stage::training; }

    /** Starts one, to be saved as this file. Does nothing while there's one. */
    void start (CaptureSource, const juce::File& saveAs);
    void fail (const juce::String& why);

    /** While it's asking: trains even so. */
    void trainAnyway();
    void cancel();

    /** Of the stage it's at, 0 to 1. */
    double getProgress() const;

    /** While training, or -1 until it can tell. */
    double getSecondsLeft() const;

    const juce::String& getError() const noexcept       { return error; }

    // What a model can't hold of the plug-ins, once it's asking
    bool changesOverTime() const noexcept               { return changes; }
    bool ringsOn() const noexcept                       { return rings; }

    // Once it's done
    const juce::File& getFile() const noexcept          { return file; }
    bool wasSavedElsewhere() const noexcept             { return elsewhere; }   // the folder chosen couldn't be written to any more
    double getErrorDb() const noexcept                  { return errorDb; }     // of the full model, on playing it wasn't trained on

    /** Training takes some of the time the audio has, so one that's dropping out already gets worse. */
    static void noteDropout() noexcept;
    static bool hasDroppedOutLately() noexcept;

    /** For tests: runs the message thread until it's at another stage than this. */
    bool waitWhile (Stage, int milliseconds);

private:
    class Job;
    void handleAsyncUpdate() override;

    Files files;
    std::unique_ptr<Job> job;
    Stage stage = Stage::idle;
    juce::String error;
    juce::File file;
    bool changes = false, rings = false, elsewhere = false;
    double errorDb = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NamCapture)
};
