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

#include "CurveFxPlugin.h"

//==============================================================================
/**
    Opens a plug-in's window as another host does, and checks the handle it's resized by: that it's
    over no control, in any model; that dragging it with the mouse zooms the window, with every
    control showing and in its shape; and that the size is kept, and saved.
*/
template <typename Node>
class ResizeHandleCheck
{
public:
    explicit ResizeHandleCheck (const char* effect) : name (effect) {}

    /** The number of checks that failed. With a folder, draws the window there too. */
    int run (const juce::File& folder)
    {
        juce::MemoryBlock saved;
        juce::Point<int> size;

        {
            CurveFxProcessor<Node> processor;
            auto editor = open (processor);
            auto* handle = findHandle (*editor);
            check ("has a handle", handle != nullptr);
            if (handle == nullptr)
                return failed;

            if (folder != juce::File())
            {
                const auto file = folder.getChildFile (juce::String (name) + "-handle.png");
                file.deleteFile();
                juce::FileOutputStream out (file);
                juce::PNGImageFormat().writeImageToStream (editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f), out);
            }

            checkIsClear (*editor, "as it opens");
            for (auto* p : processor.getParameters())
                if (auto* hosted = dynamic_cast<juce::HostedAudioProcessorParameter*> (p);
                    hosted != nullptr && p->getNumSteps() < 50 && juce::StringArray { "model", "mode", "character" }.contains (hosted->getParameterID()))
                {
                    const auto was = p->getValue();
                    for (int i = 0; i < p->getNumSteps(); ++i)
                    {
                        p->setValueNotifyingHost ((float) i / (float) juce::jmax (1, p->getNumSteps() - 1));
                        juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
                        checkIsClear (*editor, hosted->getParameterID() + " " + juce::String (i + 1));
                    }
                    p->setValueNotifyingHost (was);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
                }

            const int width = editor->getWidth(), height = editor->getHeight();
            drag (*editor, 120, 120 * height / width);
            check ("larger", editor->getWidth() > width + 80 && editor->getHeight() > height);
            check ("in its shape", isShaped (*editor, width, height));
            check ("all of it, larger", isZoomed (*editor, width));
            checkIsClear (*editor, "larger");
            check ("the handle's still in the corner", findHandle (*editor)->getBounds().getBottomRight() == editor->getLocalBounds().getBottomRight());

            drag (*editor, -60, -60 * height / width);
            check ("smaller again", editor->getWidth() < width + 100);
            drag (*editor, -5000, -5000);
            check ("no smaller than it can be read", editor->getWidth() >= width * 6 / 10 && isShaped (*editor, width, height));
            check ("all of it, smaller", isZoomed (*editor, width));
            drag (*editor, 5000, 5000);
            check ("no larger than it can be", editor->getWidth() <= editor->getConstrainer()->getMaximumWidth()
                                                 && editor->getHeight() <= editor->getConstrainer()->getMaximumHeight());

            drag (*editor, -5000, -5000);
            drag (*editor, 150, 150 * height / width);
            size = { editor->getWidth(), editor->getHeight() };

            editor.reset();
            editor = open (processor);
            check ("the same when it's opened again", editor->getWidth() == size.x && editor->getHeight() == size.y);
            processor.getStateInformation (saved);
        }

        CurveFxProcessor<Node> another;
        another.setStateInformation (saved.getData(), (int) saved.getSize());
        const auto editor = open (another);
        check ("the same in a saved project", editor->getWidth() == size.x && editor->getHeight() == size.y);

        std::printf ("%s: %d checks, %s\n", name, checks, failed == 0 ? "ok" : "FAILED");
        return failed;
    }

private:
    struct Close
    {
        void operator() (juce::AudioProcessorEditor* editor) const
        {
            editor->processor.editorBeingDeleted (editor);
            delete editor;
        }
    };

    static std::unique_ptr<juce::AudioProcessorEditor, Close> open (juce::AudioProcessor& processor)
    {
        std::unique_ptr<juce::AudioProcessorEditor, Close> editor (processor.createEditorAndMakeActive());
        juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
        return editor;
    }

    static bool isShaped (juce::AudioProcessorEditor& editor, int width, int height)
    {
        return std::abs (editor.getWidth() * height - editor.getHeight() * width) <= 2 * (width + height);
    }

    /** Whether it shows the full layout, scaled as much as the window is. */
    static bool isZoomed (juce::AudioProcessorEditor& editor, int width)
    {
        auto* scaling = dynamic_cast<Curve::ScalingEditor*> (&editor);
        if (scaling != nullptr && (scaling->getShownView() != Curve::WindowView::all || scaling->hasViews()))
            return false;

        float scale = 0.0f;
        for (auto* child : editor.getChildren())
            if (dynamic_cast<juce::ResizableCornerComponent*> (child) == nullptr && dynamic_cast<Curve::BypassSwitch*> (child) == nullptr && child->isVisible())
                scale = juce::jmax (scale, child->getTransform().mat00);
        return std::abs (scale * (float) width / (float) editor.getWidth() - 1.0f) < 0.02f;
    }

    static juce::ResizableCornerComponent* findHandle (juce::Component& editor)
    {
        for (auto* child : editor.getChildren())
            if (auto* handle = dynamic_cast<juce::ResizableCornerComponent*> (child))
                return handle;
        return nullptr;
    }

    /** As the mouse drags it, a few pixels at a time. */
    static void drag (juce::AudioProcessorEditor& editor, int across, int down)
    {
        auto& handle = *findHandle (editor);
        const auto source = juce::Desktop::getInstance().getMainMouseSource();
        const auto now = juce::Time::getCurrentTime();
        const juce::Point<float> start (12.0f, 12.0f);
        const auto startOnWindow = editor.getLocalPoint (&handle, start);

        // Where the mouse is, and where it was pressed, both from the handle, which moves
        const auto event = [&] (juce::Point<float> moved)
        {
            return juce::MouseEvent (source, handle.getLocalPoint (&editor, startOnWindow + moved), juce::ModifierKeys::leftButtonModifier,
                                     1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &handle, &handle, now, handle.getLocalPoint (&editor, startOnWindow), now, 1, true);
        };

        auto& mouse = static_cast<juce::Component&> (handle);
        mouse.mouseDown (event ({}));
        const int steps = juce::jmax (std::abs (across), std::abs (down)) / 5 + 1;
        for (int i = 1; i <= steps; ++i)
            mouse.mouseDrag (event (juce::Point<int> (across * i / steps, down * i / steps).toFloat()));
        mouse.mouseUp (event (juce::Point<int> (across, down).toFloat()));
    }

    void checkIsClear (juce::AudioProcessorEditor& editor, const juce::String& when)
    {
        auto* handle = findHandle (editor);
        handle->setVisible (false);
        juce::StringArray under;
        for (int y = handle->getY(); y < handle->getBottom(); ++y)
            for (int x = handle->getX(); x < handle->getRight(); ++x)
                if (static_cast<juce::Component*> (handle)->hitTest (x - handle->getX(), y - handle->getY()))
                    if (auto* c = editor.getComponentAt (x, y); c != nullptr && c != &editor && isControl (*c))
                        under.addIfNotAlreadyThere (juce::String (typeid (*c).name()) + " " + c->getName());
        handle->setVisible (true);

        if (! under.isEmpty())
            std::printf ("    %s, %s: over %s\n", name, when.toRawUTF8(), under.joinIntoString (", ").toRawUTF8());
        check ("over no control", under.isEmpty());
    }

    static bool isControl (const juce::Component& c)
    {
        for (auto* at = &c; at != nullptr; at = at->getParentComponent())
            if (dynamic_cast<const juce::Slider*> (at) != nullptr || dynamic_cast<const juce::Button*> (at) != nullptr
                || dynamic_cast<const juce::ComboBox*> (at) != nullptr || dynamic_cast<const juce::ListBox*> (at) != nullptr
                || dynamic_cast<const Curve::BypassSwitch*> (at) != nullptr)
                return true;
        return false;
    }

    void check (const char* what, bool passed)
    {
        ++checks;
        if (! passed)
        {
            ++failed;
            std::printf ("    %s FAILED  %s\n", name, what);
        }
    }

    const char* name;
    int checks = 0, failed = 0;
};
