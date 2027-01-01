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
#include "UI/CurveLookAndFeel.h"
#include "EffectHelp.h"
#include "InternalParameter.h"
#include "ScalingEditor.h"
#include "SteadyLatency.h"
#include "CurveFxHelp.h"

// Set by fx/CMakeLists.txt for the plug-ins that have any
#ifndef CURVE_FX_NOT_AUTOMATED
 #define CURVE_FX_NOT_AUTOMATED ""
#endif
#ifndef CURVE_FX_AUTOMATED
 #define CURVE_FX_AUTOMATED ""
#endif
#ifndef CURVE_FX_BUTTONS
 #define CURVE_FX_BUTTONS ""
#endif

#include <atomic>
#include <type_traits>
#include <utility>

//==============================================================================
/** Curve's look, as the default for this plug-in's windows, menus and tooltips, while any of
    its windows is open. Each plug-in has its own copy of JUCE, so this changes nothing
    for other plug-ins in the host.
*/
struct CurveFxLook
{
    CurveFxLook()
    {
        juce::Font::setDefaultMinimumHorizontalScaleFactor (1.0f);   // as Curve sets it
        juce::LookAndFeel::setDefaultLookAndFeel (&look);

        // The windows' ? opens the effect's section of the online guide
        Curve::EffectHelp::handler() = [] (const juce::String&) { juce::URL (CURVE_FX_HELP_URL).launchInDefaultBrowser(); };
    }

    ~CurveFxLook() { juce::LookAndFeel::setDefaultLookAndFeel (nullptr); }

    struct Look final : public CurveLookAndFeel
    {
        /** The windows' handle, quiet until the mouse is over it. */
        void drawCornerResizer (juce::Graphics& g, int w, int h, bool isMouseOver, bool isMouseDragging) override
        {
            g.setColour (isMouseOver || isMouseDragging ? Curve::Colours::text : Curve::Colours::dimText.withAlpha (0.7f));
            for (const float length : { 4.0f, 8.0f, 12.0f })
                g.drawLine ((float) w - 3.0f - length, (float) h - 3.0f, (float) w - 3.0f, (float) h - 3.0f - length, 1.2f);
        }
    };

    Look look;
};

//==============================================================================
/**
    Turns one of Curve's built-in effects into an AU or VST3 plug-in for other hosts.

    The effect is used as it is in Curve: its processing, parameters, saved state and window
    are the same code. This only adds what Curve itself supplies around it (Curve's look, a
    tooltip window and the help), and what a recording host needs:

    - The lists that may grow aren't automated, and a looper's buttons are (see fx/CMakeLists.txt)
    - The latency stays when it's bypassed
    - Rendering to a file waits for what's loaded in the background, e.g. an impulse response
    - The window always shows every control, and is zoomed by the handle in its corner, as not every
      host's windows can be dragged by their edges, e.g. Logic's. Its size is saved
*/
template <typename Node>
class CurveFxProcessor final : public Node,
                               private juce::ComponentListener
{
public:
    CurveFxProcessor()
    {
        setAutomatable (CURVE_FX_NOT_AUTOMATED, false);
        setAutomatable (CURVE_FX_AUTOMATED, true);

        if constexpr (std::is_base_of_v<Curve::HasSteadyLatency, Node>)
            this->setKeepsLatencyWhenBypassed (true);
    }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override
    {
        Node::prepareToPlay (sampleRate, samplesPerBlock);
        isSettled = false;
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        if constexpr (SettlesForRender<Node>::value)
        {
            // Once from each time it's prepared, and again after playing live. Rendering has the time
            if (! this->isNonRealtime())
                isSettled = false;
            else if (! std::exchange (isSettled, true))
                this->settleForRender();
        }

        Node::processBlock (buffer, midi);
    }

    void getStateInformation (juce::MemoryBlock& data) override
    {
        Node::getStateInformation (data);

        // Beside the effect's own settings, which don't use these names
        if (windowWidth.load() > 0)
            if (const auto xml = this->getXmlFromBinary (data.getData(), (int) data.getSize()))
            {
                xml->setAttribute ("fxWindowWidth", windowWidth.load());
                xml->setAttribute ("fxWindowHeight", windowHeight.load());
                data.reset();
                this->copyXmlToBinary (*xml, data);
            }
    }

    void setStateInformation (const void* data, int size) override
    {
        Node::setStateInformation (data, size);

        // For the next time the window's opened: one that's open stays as it is
        if (! isWindowOpen.load())
            if (const auto xml = this->getXmlFromBinary (data, size); xml != nullptr && xml->hasAttribute ("fxWindowWidth"))
            {
                windowWidth = xml->getIntAttribute ("fxWindowWidth");
                windowHeight = xml->getIntAttribute ("fxWindowHeight");
            }

        // A button that was pressed just before isn't pressed in what was saved
        for (const auto& id : juce::StringArray::fromTokens (CURVE_FX_BUTTONS, ",", {}))
            forParameter (id, [] (InternalParameter& p) { p.setValue (0.0f); });
    }

    juce::AudioProcessorEditor* createEditor() override
    {
        // Kept by the window, which is made and deleted on the message thread, rather than by the
        // processor, which some hosts make or delete on another. Shared by this plug-in's windows
        // open in the host. Made first, so the window's made with the look
        juce::ReferenceCountedObjectPtr<Shared> shared (new Shared());
        auto* editor = Node::createEditor();

        if (editor != nullptr)
        {
            if (auto* scaling = dynamic_cast<Curve::ScalingEditor*> (editor))
                scaling->setAlwaysFull();
            else
                editor = new ZoomingEditor (*this, editor);

            editor->getProperties().set ("curveFxShared", juce::var (shared.get()));
            editor->setResizable (true, true);
            restoreWindow (*editor);
            editor->addComponentListener (this);
            isWindowOpen = true;
        }

        return editor;
    }

private:
    // The window's size as it last was, 0 if it's never been open. Saved on any thread
    std::atomic<int> windowWidth { 0 }, windowHeight { 0 };
    std::atomic<bool> isWindowOpen { false };

    void restoreWindow (juce::AudioProcessorEditor& editor)
    {
        int width = windowWidth.load(), height = windowHeight.load();
        if (width <= 0 || height <= 0)
            return;

        // All of it on the screen, or its handle couldn't be reached: it may be smaller than the last
        if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            const auto room = display->userArea.toFloat() * 0.95f;
            const float scale = juce::jmin (1.0f, room.getWidth() / (float) width, room.getHeight() / (float) height);
            width = juce::roundToInt (scale * (float) width);
            height = juce::roundToInt (scale * (float) height);
        }

        editor.setBoundsConstrained (editor.getBounds().withSize (width, height));
    }

    void componentMovedOrResized (juce::Component& editor, bool, bool wasResized) override
    {
        if (wasResized)
        {
            windowHeight = editor.getHeight();
            windowWidth = editor.getWidth();
        }
    }

    void componentBeingDeleted (juce::Component&) override { isWindowOpen = false; }

    /** The window of an effect whose own isn't a ScalingEditor, e.g. the Looper: zooms it. */
    struct ZoomingEditor final : public juce::AudioProcessorEditor
    {
        ZoomingEditor (juce::AudioProcessor& p, juce::AudioProcessorEditor* toZoom)
            : AudioProcessorEditor (p), zoomed (toZoom), width (toZoom->getWidth()), height (toZoom->getHeight())
        {
            addAndMakeVisible (*zoomed);
            setResizeLimits (width * 65 / 100, height * 65 / 100, 3 * width, 3 * height);
            getConstrainer()->setFixedAspectRatio ((double) width / (double) height);
            setSize (width, height);
        }

        void paint (juce::Graphics& g) override { g.fillAll (Curve::Colours::canvas); }

        void resized() override
        {
            zoomed->setScaleFactor (juce::jmax ((float) getWidth() / (float) width, (float) getHeight() / (float) height));
        }

        std::unique_ptr<juce::AudioProcessorEditor> zoomed;
        const int width, height;
    };

    template <typename T, typename = void> struct SettlesForRender : std::false_type {};
    template <typename T> struct SettlesForRender<T, std::void_t<decltype (std::declval<T&>().settleForRender())>> : std::true_type {};

    bool isSettled = false;

    void setAutomatable (const juce::String& ids, bool shouldBe)
    {
        for (const auto& id : juce::StringArray::fromTokens (ids, ",", {}))
            forParameter (id, [shouldBe] (InternalParameter& p) { p.setAutomatable (shouldBe); });
    }

    template <typename Function>
    void forParameter (const juce::String& id, Function&& function)
    {
        for (auto* p : this->getParameters())
            if (auto* parameter = dynamic_cast<InternalParameter*> (p); parameter != nullptr && parameter->getParameterID() == id)
                return function (*parameter);

        jassertfalse;   // fx/CMakeLists.txt names one the effect doesn't have
    }

    struct Shared final : public juce::ReferenceCountedObject
    {
        juce::SharedResourcePointer<CurveFxLook> look;          // before the tooltips, which use it
        juce::SharedResourcePointer<juce::TooltipWindow> tooltips;
    };
};
