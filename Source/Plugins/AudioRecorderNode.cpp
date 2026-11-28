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

#include "AudioRecorderNode.h"
#include "../UI/CurveFolders.h"

// The node's recording and state. Its window is in AudioRecorderEditor.cpp, so tests can build
// this without JUCE's UI

namespace
{
    // Where the recording is, as the audio thread sees it
    enum RecordState : int { idle = 0, startRequested = 1, recording = 2 };

    constexpr const char* recentRecordingsKey = "recentRecordings";
    constexpr int maxRecentRecordings = 30;

}

//==============================================================================
AudioRecorderNode::AudioRecorderNode()
    : AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)),
      juce::Thread ("CurveAudioRecorderThread")
{
    // Not automatable: they're transport controls, not part of the sound
    auto record = InternalParameter::makeBool ("record", "Record", false, false);
    recordParam = record.get();
    addHostedParameter (std::move (record));
    recordParam->addListener (this);

    auto autoRecord = InternalParameter::makeBool ("autoRecord", "Auto", false, false);
    autoParam = autoRecord.get();
    addHostedParameter (std::move (autoRecord));

    startTimerHz (10);
}

AudioRecorderNode::~AudioRecorderNode()
{
    stopTimer();
    recordParam->removeListener (this);
    cancelPendingUpdate();
    stopRecording();
}

juce::StringArray AudioRecorderNode::getFormatNames()
{
    return { "WAV 16-bit", "WAV 24-bit", "WAV 32-bit Float", "FLAC 16-bit", "FLAC 24-bit", "AIFF 24-bit" };
}

void AudioRecorderNode::handleAsyncUpdate()
{
    if (recordParam->isOn() && ! isRecording())
        startRecording();
    else if (! recordParam->isOn() && isRecording())
        stopRecording();

    // e.g. the file couldn't be created
    if (recordParam->isOn() != isRecording())
        recordParam->set (isRecording() ? 1.0f : 0.0f);
}

// Room for ten seconds of what comes in while the writer catches up, e.g. writing what was kept from
// before Record, or a slow disk: no less than before, and no more than 64 MB, however many channels
void AudioRecorderNode::allocateFifo()
{
    const auto numChannels = juce::jlimit (1, maxRecorderChannels, getMainBusNumInputChannels());
    const auto most = (64 * 1024 * 1024 / (int) sizeof (float)) / numChannels;
    const auto samples = juce::jlimit (fifoCapacity, juce::jmax (fifoCapacity, most), (int) (currentSampleRate * 10.0));

    // Made off the audio thread, then swapped in under its lock, as the history is
    juce::AudioBuffer<float> newBuffer (numChannels, samples);
    newBuffer.clear();

    const juce::ScopedLock sl (getCallbackLock());
    std::swap (fifoBuffer, newBuffer);
    fifo.setTotalSize (samples);
    fifo.reset();
}

void AudioRecorderNode::setHistorySeconds (int seconds)
{
    seconds = juce::jlimit (0, 60, seconds);

    if (seconds == historySeconds || isRecording())
        return;

    historySeconds = seconds;
    allocateHistory();
}

// Made off the audio thread, then swapped in under its lock, so it only waits for the swap
void AudioRecorderNode::allocateHistory()
{
    juce::AudioBuffer<float> newBuffer;

    // At most 256 MB, as the FIFO is kept to 64 MB: many channels at a high rate keep less time
    if (historySeconds > 0)
    {
        const auto numChannels = juce::jmax (1, getMainBusNumInputChannels());
        const auto most = (256 * 1024 * 1024 / (int) sizeof (float)) / numChannels;
        newBuffer.setSize (numChannels, juce::jmin (most, (int) (currentSampleRate * (historySeconds + historyMarginSeconds))));
    }

    newBuffer.clear();

    {
        const juce::ScopedLock sl (getCallbackLock());
        std::swap (historyBuffer, newBuffer);
        historyWritten.store (0);
    }
}

void AudioRecorderNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused (samplesPerBlock);
    // Stopped first, as the writer thread reads the rate
    if (isRecording())
        stopRecording();

    const auto rateChanged = sampleRate > 0.0 && ! juce::approximatelyEqual (sampleRate, currentSampleRate);
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 96000.0;

    allocateFifo();

    if (rateChanged || historyBuffer.getNumChannels() != juce::jmax (1, getMainBusNumInputChannels()) || (historySeconds > 0) != (historyBuffer.getNumSamples() > 0))
        allocateHistory();
}

void AudioRecorderNode::releaseResources()
{
    stopRecording();
}

void AudioRecorderNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const auto numSamples = buffer.getNumSamples();
    const auto numChannels = juce::jmin (buffer.getNumChannels(), fifoBuffer.getNumChannels());

    // What it hears, for Auto and the waveform
    float peak = 0.0f;

    for (int ch = 0; ch < numChannels; ++ch)
        peak = juce::jmax (peak, buffer.getMagnitude (ch, 0, numSamples));

    if (std::isfinite (peak))
    {
        auto held = peakSinceRead.load (std::memory_order_relaxed);
        while (peak > held && ! peakSinceRead.compare_exchange_weak (held, peak, std::memory_order_relaxed)) {}

        if (peak > juce::Decibels::decibelsToGain (soundThresholdDb))
        {
            samplesSinceSound.store (0, std::memory_order_relaxed);
            heardSound.store (true, std::memory_order_relaxed);
        }
        else
        {
            samplesSinceSound.fetch_add (numSamples, std::memory_order_relaxed);
        }
    }

    // A recording starts here: what's kept so far is what came before it
    if (markRequested.exchange (false, std::memory_order_acq_rel))
        historyMark.store (historyWritten.load (std::memory_order_relaxed), std::memory_order_release);

    // What it hears, round and round. Not while what's kept is copied into a recording that's
    // starting, as a slow disk could otherwise be overtaken, and it isn't needed until that stops
    if (const auto size = historyBuffer.getNumSamples(); size > 0 && ! writingHistory.load (std::memory_order_acquire))
    {
        const auto written = historyWritten.load (std::memory_order_relaxed);
        auto pos = (int) (written % size);
        int done = 0;

        while (done < numSamples)
        {
            const auto chunk = juce::jmin (numSamples - done, size - pos);

            for (int ch = 0; ch < juce::jmin (numChannels, historyBuffer.getNumChannels()); ++ch)
                historyBuffer.copyFrom (ch, pos, buffer, ch, done, chunk);

            done += chunk;
            pos = 0;
        }

        historyWritten.store (written + numSamples, std::memory_order_release);
    }

    // Acquired, so the reset of the FIFO and the mark, made before it was set, are seen with it
    if (isRecordingFlag.load (std::memory_order_acquire) && historyMark.load (std::memory_order_acquire) >= 0)
    {
        int start1, size1, start2, size2;
        fifo.prepareToWrite (numSamples, start1, size1, start2, size2);

        if (size1 > 0)
            for (int ch = 0; ch < numChannels; ++ch)
                fifoBuffer.copyFrom (ch, start1, buffer.getReadPointer (ch), size1);

        if (size2 > 0)
            for (int ch = 0; ch < numChannels; ++ch)
                fifoBuffer.copyFrom (ch, start2, buffer.getReadPointer (ch, size1), size2);

        fifo.finishedWrite (size1 + size2);
        samplesRecorded.fetch_add (size1 + size2, std::memory_order_relaxed);
    }
}

void AudioRecorderNode::startRecording()
{
    if (isRecordingFlag.load (std::memory_order_acquire))
        return;

    writeError.clear();
    writeFailed = false;

    const auto numChans = juce::jlimit (1, maxRecorderChannels, getMainBusNumInputChannels());
    fifo.reset();
    fifoBuffer.clear();
    samplesRecorded.store (0, std::memory_order_release);

    // In the folder chosen in Preferences > Files, by default the Desktop
    std::unique_ptr<juce::AudioFormat> audioFormat;
    int bits = 24;
    auto sampleFormat = juce::AudioFormatWriterOptions::SampleFormat::integral;

    switch (format)
    {
        case Format::wav16:      audioFormat = std::make_unique<juce::WavAudioFormat>();  bits = 16; break;
        case Format::wav24:      audioFormat = std::make_unique<juce::WavAudioFormat>();  bits = 24; break;
        case Format::wav32Float: audioFormat = std::make_unique<juce::WavAudioFormat>();  bits = 32;
                                 sampleFormat = juce::AudioFormatWriterOptions::SampleFormat::floatingPoint; break;
        case Format::flac16:     audioFormat = std::make_unique<juce::FlacAudioFormat>(); bits = 16; break;
        case Format::flac24:     audioFormat = std::make_unique<juce::FlacAudioFormat>(); bits = 24; break;
        case Format::aiff24:     audioFormat = std::make_unique<juce::AiffAudioFormat>(); bits = 24; break;
    }

    lastRecordedFile = getNextFile();

    auto outStream = lastRecordedFile.createOutputStream();

    // Said, as a write that fails is, rather than nothing happening; Auto doesn't try again until
    // it's turned off and on, or a recording starts
    if (outStream == nullptr)
    {
        writeError = "Couldn't create " + lastRecordedFile.getFileName() + " in " + lastRecordedFile.getParentDirectory().getFullPathName()
                   + ". Check that the folder exists and Curve can write to it.";
        autoStartFailed = true;
        return;
    }

    const auto options = juce::AudioFormatWriterOptions().withSampleRate (currentSampleRate)
                                                         .withNumChannels (numChans)
                                                         .withBitsPerSample (bits)
                                                         .withSampleFormat (sampleFormat);

    std::unique_ptr<juce::OutputStream> stream (outStream.release());
    auto newWriter = audioFormat->createWriterFor (stream, options);

    if (newWriter == nullptr)
    {
        lastRecordedFile.deleteFile();
        writeError = "Couldn't start a recording in this format at " + juce::String (currentSampleRate / 1000.0, 1) + " kHz.";
        autoStartFailed = true;
        return;
    }

    autoStartFailed = false;

    {
        const juce::ScopedLock sl (writerLock);
        writer = std::move (newWriter);
    }

    // The audio thread marks where it starts, then records from there. Recording is on before the mark
    // is asked for, so the block that marks it is recorded: until then, unmarked, blocks aren't
    historyMark.store (-1, std::memory_order_release);
    startRequestTime = juce::Time::getMillisecondCounter();
    isRecordingFlag.store (true, std::memory_order_release);
    markRequested.store (true, std::memory_order_release);
    startThread();

    if (! recordParam->isOn())
        recordParam->set (1.0f);
}

namespace
{
    juce::String getExtension (AudioRecorderNode::Format f)
    {
        using F = AudioRecorderNode::Format;
        return f == F::flac16 || f == F::flac24 ? ".flac" : f == F::aiff24 ? ".aif" : ".wav";
    }
}

juce::File AudioRecorderNode::getNextFile() const
{
    const auto folder = CurveFolders::get (CurveFolders::Kind::recordings);
    const auto extension = getExtension (format);

    if (fileName.isEmpty())
        return folder.getChildFile ("Curve Recording " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H.%M.%S") + extension)
                     .getNonexistentSibling();

    // The number after the highest there is, whatever its format, so takes count up in order
    int highest = 0;

    for (const auto& f : folder.findChildFiles (juce::File::findFiles, false, fileName + " *"))
    {
        const auto rest = f.getFileNameWithoutExtension().substring (fileName.length() + 1);

        if (rest.isNotEmpty() && rest.containsOnly ("0123456789"))
            highest = juce::jmax (highest, rest.getIntValue());
    }

    return folder.getChildFile (fileName + " " + juce::String (highest + 1) + extension).getNonexistentSibling();
}

void AudioRecorderNode::stopRecording()
{
    // Recording can also stop for device or layout changes. Clear the parameter
    // first, so a pending update can't start it again.
    if (recordParam->isOn())
        recordParam->set (0.0f);

    if (! isRecordingFlag.load (std::memory_order_acquire))
        return;

    // Under the audio thread's lock, so a block that's adding to the FIFO finishes first, and none
    // does while it's drained, or reset by the next recording
    {
        const juce::ScopedLock sl (getCallbackLock());
        isRecordingFlag.store (false, std::memory_order_release);
        markRequested.store (false, std::memory_order_release);
    }

    stopThread (6000);

    {
        const juce::ScopedLock sl (writerLock);
        writer.reset();
    }

    rememberRecording (lastRecordedFile);
}

void AudioRecorderNode::timerCallback()
{
    // A write that failed, e.g. the disk's full: stopped, and said, rather than recording nothing
    if (writeFailed.exchange (false) && isRecording())
    {
        stopRecording();
        writeError = "Couldn't write to " + lastRecordedFile.getFileName() + ". The disk may be full or disconnected.";
        startedByAuto = false;

        // Auto doesn't start another at once, onto the same disk, which would hide the error
        autoStartFailed = true;
        heardSound.store (false);
    }

    // Without audio running, nothing marks where the recording starts: soon, it starts anyway, without
    // what's kept
    if (isRecording() && historyMark.load() < 0 && juce::Time::getMillisecondCounter() - startRequestTime > 300)
    {
        markRequested.store (false);
        historyMark.store (historyWritten.load());
    }

    if (! autoParam->isOn())
    {
        heardSound.store (false);
        startedByAuto = false;
        autoStartFailed = false;
        return;
    }

    if (! isRecording() && heardSound.exchange (false) && ! autoStartFailed)
    {
        startRecording();
        startedByAuto = isRecording();
    }
    else if (isRecording() && startedByAuto
             && samplesSinceSound.load() > (juce::int64) (silenceSeconds * currentSampleRate))
    {
        stopRecording();
        startedByAuto = false;
        heardSound.store (false);
    }
}

// What was kept from before the recording started, from the mark back
void AudioRecorderNode::writeHistory()
{
    historyCutShort = false;

    const auto mark = historyMark.load (std::memory_order_acquire);
    const auto size = (juce::int64) historyBuffer.getNumSamples();

    if (historySeconds <= 0 || size == 0 || mark <= 0)
        return;

    const auto wanted = (juce::int64) (historySeconds * currentSampleRate);
    auto length = juce::jmin (wanted, mark, size - (juce::int64) (historyMarginSeconds * currentSampleRate));

    if (length <= 0)
        return;

    auto from = mark - length;

    const juce::ScopedLock sl (writerLock);

    if (writer == nullptr)
        return;

    writingHistory.store (true, std::memory_order_release);
    historyCutShort = true; // Until it's all written
    struct Resume { std::atomic<bool>& flag; ~Resume() { flag.store (false, std::memory_order_release); } } resume { writingHistory };

    // In chunks. Finished if the recording stops meanwhile, for a couple of seconds more, so what
    // follows doesn't start partway through it
    juce::uint32 stopAsked = 0;

    while (length > 0)
    {
        if (threadShouldExit())
        {
            const auto now = juce::Time::getMillisecondCounter();

            if (stopAsked == 0)
                stopAsked = now;
            else if (now - stopAsked > 2000)
                return;
        }

        const auto pos = (int) (from % size);
        const auto chunk = (int) juce::jmin (length, size - pos, (juce::int64) 8192);

        if (! writer->writeFromAudioSampleBuffer (historyBuffer, pos, chunk))
        {
            writeFailed = true;
            return;
        }

        from += chunk;
        length -= chunk;
        samplesRecorded.fetch_add (chunk, std::memory_order_relaxed);
    }

    historyCutShort = false;
}

void AudioRecorderNode::writeFromFifo (int numSamples)
{
    int start1, size1, start2, size2;
    fifo.prepareToRead (numSamples, start1, size1, start2, size2);

    {
        const juce::ScopedLock sl (writerLock);

        // A disk that's full, or gone: said, and the recording's stopped (see timerCallback())
        if (writer != nullptr)
        {
            if (size1 > 0 && ! writer->writeFromAudioSampleBuffer (fifoBuffer, start1, size1))
                writeFailed = true;
            if (size2 > 0 && ! writer->writeFromAudioSampleBuffer (fifoBuffer, start2, size2))
                writeFailed = true;
        }
    }

    fifo.finishedRead (size1 + size2);
}

void AudioRecorderNode::run()
{
    // What was kept comes first, once the audio thread has marked where the recording starts
    while (! threadShouldExit() && historyMark.load (std::memory_order_acquire) < 0)
        wait (2);

    writeHistory();

    while (! threadShouldExit())
    {
        if (const auto ready = fifo.getNumReady(); ready >= 512)
            writeFromFifo (ready);
        else
            wait (5);
    }

    // What's left as it stops, unless what was kept was cut short, which it would follow on from
    if (const auto remaining = fifo.getNumReady(); remaining > 0 && ! historyCutShort)
        writeFromFifo (remaining);
}

//==============================================================================
juce::Array<juce::File> AudioRecorderNode::getRecentRecordings()
{
    juce::Array<juce::File> files;

    if (auto* settings = getUserSettings())
        for (const auto& path : juce::StringArray::fromLines (settings->getValue (recentRecordingsKey)))
            if (juce::File::isAbsolutePath (path) && juce::File (path).existsAsFile())
                files.add (juce::File (path));

    return files;
}

void AudioRecorderNode::rememberRecording (const juce::File& file)
{
    if (auto* settings = getUserSettings(); settings != nullptr && file.existsAsFile())
    {
        auto paths = juce::StringArray::fromLines (settings->getValue (recentRecordingsKey));
        paths.removeString (file.getFullPathName());
        paths.insert (0, file.getFullPathName());
        paths.removeEmptyStrings();

        while (paths.size() > maxRecentRecordings)
            paths.remove (paths.size() - 1);

        settings->setValue (recentRecordingsKey, paths.joinIntoString ("\n"));
        settings->saveIfNeeded();
    }
}

void AudioRecorderNode::forgetRecording (const juce::File& file)
{
    if (auto* settings = getUserSettings())
    {
        auto paths = juce::StringArray::fromLines (settings->getValue (recentRecordingsKey));
        paths.removeString (file.getFullPathName());
        settings->setValue (recentRecordingsKey, paths.joinIntoString ("\n"));
        settings->saveIfNeeded();
    }
}

bool AudioRecorderNode::renameRecording (const juce::File& file, const juce::String& newName)
{
    const auto name = juce::File::createLegalFileName (newName.trim());

    if (name.isEmpty() || ! file.existsAsFile())
        return false;

    const auto target = file.getSiblingFile (name + file.getFileExtension());

    if (target == file)
        return true;

    if (target.exists() || ! file.moveFileTo (target))
        return false;

    if (auto* settings = getUserSettings())
    {
        auto paths = juce::StringArray::fromLines (settings->getValue (recentRecordingsKey));

        if (const auto index = paths.indexOf (file.getFullPathName()); index >= 0)
            paths.set (index, target.getFullPathName());

        settings->setValue (recentRecordingsKey, paths.joinIntoString ("\n"));
        settings->saveIfNeeded();
    }

    return true;
}

//==============================================================================
void AudioRecorderNode::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("RECORDER");
    xml.setAttribute ("format", (int) format);
    xml.setAttribute ("name", fileName);
    xml.setAttribute ("keepSeconds", historySeconds);
    xml.setAttribute ("silenceSeconds", silenceSeconds);
    xml.setAttribute ("auto", autoParam->isOn());
    copyXmlToBinary (xml, destData);
}

void AudioRecorderNode::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        format = (Format) juce::jlimit (0, (int) Format::aiff24, xml->getIntAttribute ("format", (int) Format::wav32Float));
        setFileName (xml->getStringAttribute ("name"));
        setSilenceSeconds (xml->getIntAttribute ("silenceSeconds", 5));
        autoParam->setValueNotifyingHost (xml->getBoolAttribute ("auto") ? 1.0f : 0.0f);
        setHistorySeconds (xml->getIntAttribute ("keepSeconds", 0));
    }
}

bool AudioRecorderNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inSet  = layouts.getMainInputChannelSet();
    const auto outSet = layouts.getMainOutputChannelSet();

    if (inSet.isDisabled() || inSet.size() == 0 || inSet.size() > maxRecorderChannels)
        return false;

    return outSet.isDisabled() || outSet.size() == 0;
}

void AudioRecorderNode::processorLayoutsChanged()
{
    if (isRecording())
        stopRecording();

    allocateFifo();

    // As many channels kept as it records
    if (historyBuffer.getNumChannels() != juce::jmax (1, getMainBusNumInputChannels()) && historySeconds > 0)
        allocateHistory();
}

void AudioRecorderNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = "AudioRecorder";
    description.uniqueId = 0x52454344; // "RECD"
    description.isInstrument = false;
    description.numInputChannels = getMainBusNumInputChannels();
    description.numOutputChannels = 0;
}
