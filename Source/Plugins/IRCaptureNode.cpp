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

#include "IRCaptureNode.h"

//==============================================================================
/** One capture. Made and deleted on the message thread, and measures on its own. */
class IRCaptureNode::Job final : public juce::Thread,
                                 private IRCaptureDsp::Chain
{
public:
    Job (IRCaptureNode& o, IRCaptureSource source, IRCaptureDsp::Mode m, double sampleRate)
        : juce::Thread ("IR Capture"), owner (o), mode (m),
          chain (std::make_shared<CaptureChain> (std::move (source), sampleRate, false))
    {
    }

    ~Job() override
    {
        // It looks between blocks, and while it waits for anything
        stopThread (20000);
    }

    /** Makes the copies, then starts the thread. */
    void begin()
    {
        chain->begin ([this] (const juce::String& why)
        {
            if (why.isNotEmpty())
            {
                finish (why);
                return;
            }
            if (mode == IRCaptureDsp::Mode::stereo && ! chain->sendsBothSides())
                mode = IRCaptureDsp::Mode::monoToStereo;
            startThread (juce::Thread::Priority::normal);
        });
    }

    double getProgress() const noexcept   { return progress.load(); }
    bool isFinished() const noexcept      { return finished.load(); }

    // Once it's finished
    IRCaptureDsp::Result result;
    juce::String error;
    double getRate() const noexcept       { return chain->getRate(); }

private:
    void run() override
    {
        if (! chain->settle (*this))
            return;

        try
        {
            result = IRCaptureDsp::Measurement (*this, chain->getRate(), chain->getLatency(), CaptureChain::blockSize).run (mode);
        }
        catch (const std::bad_alloc&)
        {
            finish ("There isn't enough memory for the capture");
            return;
        }

        using Status = IRCaptureDsp::Result::Status;
        if (threadShouldExit() || result.status == Status::stopped)
            return;
        finish (result.status == Status::silent ? "Nothing came back. Check that sound passes through every plug-in in the loop"
              : result.status == Status::broken ? "A plug-in in the loop put out invalid audio"
                                                : "");
    }

    void finish (const juce::String& why)
    {
        error = why;
        finished = true;
        owner.triggerAsyncUpdate();
    }

    //==============================================================================
    void restart (double silenceSeconds) override                       { chain->restart (*this, silenceSeconds); }
    void process (float* const* twoChannels, int numSamples) override   { chain->process (twoChannels, numSamples); }
    bool shouldStop() const override           { return threadShouldExit(); }
    void setProgress (double p) override       { progress = juce::jmax (progress.load(), p); }   // it can find it has more to do

    IRCaptureNode& owner;
    IRCaptureDsp::Mode mode;
    std::shared_ptr<CaptureChain> chain;
    std::atomic<double> progress { 0.0 };
    std::atomic<bool> finished { false };
};

//==============================================================================
IRCaptureNode::IRCaptureNode()
    : AudioPluginInstance (BusesProperties().withInput ("Return", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Send", juce::AudioChannelSet::stereo(), true))
{
    auto mode = InternalParameter::makeChoice ("mode", "Channels", { "Mono", "Mono to Stereo", "Stereo" }, 2);
    modeParam = mode.get();
    addHostedParameter (std::move (mode));
    modeParam->addListener (this);
}

IRCaptureNode::~IRCaptureNode()
{
    modeParam->removeListener (this);
    job.reset();
    cancelPendingUpdate();
}

void IRCaptureNode::capture()
{
    if (stage == Stage::capturing || getSource == nullptr)
        return;

    auto source = getSource();
    if (source.error.isNotEmpty())
    {
        fail (source.error);
        return;
    }

    chainName = source.getChainName();
    if (chainName.isEmpty())
        chainName = "IR";

    stage = Stage::capturing;
    error.clear();
    result = {};
    savedFile = juce::File();
    const double rate = preparedRate > 0.0 ? preparedRate.load() : 48000.0;
    job = std::make_shared<Job> (*this, std::move (source), static_cast<IRCaptureDsp::Mode> (modeParam->getIndex()), rate);
    job->begin();
    sendChangeMessage();
}

void IRCaptureNode::cancel()
{
    if (stage != Stage::capturing)
        return;
    job.reset();
    stage = Stage::idle;
    sendChangeMessage();
}

double IRCaptureNode::getProgress() const   { return job != nullptr ? job->getProgress() : 0.0; }

void IRCaptureNode::fail (const juce::String& why)
{
    stage = Stage::failed;
    error = why;
    result = {};
    savedFile = juce::File();
    sendChangeMessage();
}

void IRCaptureNode::handleAsyncUpdate()
{
    if (job != nullptr && job->isFinished())
    {
        // Its thread may still be on its way out
        job->waitForThreadToExit (-1);
        const auto why = job->error;
        if (why.isEmpty())
        {
            result = std::move (job->result);
            resultRate = job->getRate();
            ++resultVersion;
            stage = Stage::done;
        }
        job.reset();
        if (why.isNotEmpty())
            fail (why);
    }
    sendChangeMessage();
}

juce::String IRCaptureNode::save (const juce::File& file)
{
    if (stage != Stage::done || result.ir.empty())
        return "There's nothing to save";

    // Beside it first, then moved, so a write that fails doesn't take a file it was replacing with it
    juce::TemporaryFile temporary (file);
    const auto couldNot = "Couldn't save " + file.getFileName() + ". Check that the folder can be written to, and the disk isn't full";
    {
        std::unique_ptr<juce::OutputStream> stream = temporary.getFile().createOutputStream();
        if (stream == nullptr)
            return couldNot;
        const auto options = juce::AudioFormatWriterOptions().withSampleRate (resultRate)
                                                             .withNumChannels ((int) result.ir.size())
                                                             .withBitsPerSample (32)
                                                             .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
        auto writer = juce::WavAudioFormat().createWriterFor (stream, options);
        std::vector<const float*> channels;
        for (const auto& c : result.ir)
            channels.push_back (c.data());
        if (writer == nullptr || ! writer->writeFromFloatArrays (channels.data(), (int) channels.size(), (int) result.ir[0].size())
            || ! writer->flush())
            return couldNot;
    }
    if (! temporary.overwriteTargetFileWithTemporary())
        return couldNot;

    savedFile = file;
    sendChangeMessage();
    return {};
}

bool IRCaptureNode::waitUntilDone (int milliseconds)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) milliseconds;
    while (stage == Stage::capturing && juce::Time::getMillisecondCounter() < end)
       #if JUCE_MODAL_LOOPS_PERMITTED
        juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
       #else
        juce::Thread::sleep (10);
       #endif
    return stage != Stage::capturing;
}

//==============================================================================
bool IRCaptureNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void IRCaptureNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "IR Capture";
    description.uniqueId = 0x49524350; // "IRCP"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = getMainBusNumOutputChannels();
}

void IRCaptureNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("IR_CAPTURE_SETTINGS");
    xml.setAttribute ("channels", modeParam->getIndex());
    copyXmlToBinary (xml, destData);
}

void IRCaptureNode::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes); xml != nullptr && xml->hasTagName ("IR_CAPTURE_SETTINGS"))
        modeParam->set ((float) xml->getIntAttribute ("channels", 2));
}
