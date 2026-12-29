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
#include "CompactPluginViewCore.h"
#include "../Plugins/ScalingEditor.h"
#include "EffectControls.h"

namespace Curve
{

/**
    A hosted plug-in's compact view: a row of its parameters that are played live, as Curve's own
    knobs, switches and lists, beside a footswitch for the node's bypass. The plug-in's own window
    is a click of the green title-bar button away (see PluginWindow), for anything else.

    It works only through the plug-in's parameters, so its own editor isn't open meanwhile. Which
    parameters it shows is chosen in its picker (Choose Controls..., from its right-click menu),
    and saved with the node by its host; until then, it chooses (see CompactView::chooseDefaults()).

    One of Curve's own effects can have it too, as one of its window's views (see WindowView). It
    then has the effect's colour, and dims a control the effect doesn't use with its model as it is,
    keeping its place (see EffectControls).
*/
class CompactPluginView final : public ScalingEditor,
                                private juce::AsyncUpdater,
                                private juce::AudioProcessorListener
{
public:
    /** What it needs from the window it's in: the node's bypass, and where its choice is kept. */
    struct Host
    {
        std::function<bool()> isBypassed;
        std::function<void (bool)> setBypassed;

        /** Called when one of its programs has been chosen here. */
        std::function<void()> programChosen;

        /** The chosen parameters, as CompactView::encode() writes them, or nothing if none have been
            chosen yet. An empty string is a choice of none. */
        std::function<std::optional<juce::String>()> getChosen;
        std::function<void (const juce::String&)> setChosen;

        /** Whether the program selector shows, if it's been switched on or off; nothing if it
            hasn't, when it shows as CompactView::showsProgramsByDefault() says. */
        std::function<std::optional<bool>()> getProgramsShown;
        std::function<void (bool)> setProgramsShown;

        /** Switches the window to the plug-in's own editor. */
        std::function<void()> showPluginWindow;

        /** For one of Curve's own effects: sets its window to another view. */
        std::function<void (WindowView)> chooseView;
    };

    CompactPluginView (juce::AudioProcessor& p, Host h)
        : ScalingEditor (p, emptyWidth, rowHeight + 2 * margin, Bypass::withSwitch, false),
          host (std::move (h)),
          effect (dynamic_cast<HasWindowViews*> (&p))
    {
        nameAboveControls();
        bypassSwitch.setLedColour (ledColour);
        if (effect != nullptr && ! effect->hasFootswitch())
            bypassSwitch.setPowerButton();
        bypassSwitch.onMenu = [this] { showMenu (nullptr); };
        bypassSwitch.onClick = [this]
        {
            if (host.setBypassed != nullptr)
                host.setBypassed (bypassSwitch.getToggleState());

            // As the node now is: unchanged in MIDI Learn, where pressing it picks bypass to learn
            bypassChanged();
        };

        emptyLabel.setText ("Click + to choose the controls shown here", juce::dontSendNotification);
        emptyLabel.setJustificationType (juce::Justification::centred);
        emptyLabel.setFont (juce::FontOptions (12.0f));
        emptyLabel.setColour (juce::Label::textColourId, Colours::dimText);
        emptyLabel.setInterceptsMouseClicks (false, false);
        content.addChildComponent (emptyLabel);

        // In sight, so it's plain there are more to choose from; the menu has it too
        addButton.onClick = [this] { showPicker(); };
        content.addAndMakeVisible (addButton);

        // The program selector: the current program, a menu of them, and a step either way
        programLabel.setText ("Program", juce::dontSendNotification);
        programLabel.setFont (juce::FontOptions (11.0f));
        programLabel.setJustificationType (juce::Justification::centred);
        programLabel.setColour (juce::Label::textColourId, Colours::dimText);
        programLabel.setInterceptsMouseClicks (false, false);
        content.addChildComponent (programLabel);

        const auto menu = [this] { showMenu (nullptr); };
        programButton.onMenu = previousProgram.onMenu = nextProgram.onMenu = menu;
        programButton.setTooltip ("Choose a program");
        programButton.onClick = [this] { showPrograms(); };
        previousProgram.setTooltip ("The previous program");
        previousProgram.onClick = [this] { stepProgram (-1); };
        nextProgram.setTooltip ("The next program");
        nextProgram.onClick = [this] { stepProgram (1); };

        for (auto* b : { (juce::Component*) &programButton, (juce::Component*) &previousProgram, (juce::Component*) &nextProgram })
            content.addChildComponent (b);

        processor.addListener (this);
        rebuild();
        openAtBaseSize();
        syncFromPlugin();
    }

    ~CompactPluginView() override
    {
        processor.removeListener (this);
        cancelPendingUpdate();

        if (picker != nullptr)
            picker->dismiss();

        releaseTriggers();
    }

    /** The plug-in's parameters as the compact view's choices see them. */
    static std::vector<CompactView::Param> describe (juce::AudioProcessor& plugin)
    {
        std::vector<CompactView::Param> result;
        const auto* bypass = plugin.getBypassParameter();

        for (auto* p : plugin.getParameters())
        {
            CompactView::Param d;
            d.id = getParameterId (*p).toStdString();
            d.name = p->getName (128).toStdString();
            d.kind = kindOf (*p);
            d.automatable = p->isAutomatable();
            d.isBypass = p == bypass;
            result.push_back (d);
        }

        return result;
    }

    /** The control a parameter gets (see CompactView::kindFor()). */
    static CompactView::Kind kindOf (juce::AudioProcessorParameter& p)
    {
        return CompactView::kindFor (p.getName (128).toStdString(), p.isBoolean(), p.isDiscrete(), p.getNumSteps());
    }

    /** Whether the plug-in is an instrument, which gets other default controls. */
    static bool isInstrument (juce::AudioProcessor& plugin)
    {
        if (auto* instance = dynamic_cast<juce::AudioPluginInstance*> (&plugin))
            if (instance->getPluginDescription().isInstrument)
                return true;

        return plugin.acceptsMidi() && plugin.getTotalNumInputChannels() == 0;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            showMenu (findControlAt (e.getEventRelativeTo (&content).position));
    }

private:
    //==============================================================================
    /** A button or slider that leaves a right-click to the view's menu rather than acting on it. */
    template <typename Base>
    struct LeavesRightClick : public Base
    {
        using Base::Base;
        std::function<void()> onMenu;

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
            {
                if (onMenu != nullptr)
                    onMenu();

                return;
            }

            Base::mouseDown (e);
        }

        void mouseDrag (const juce::MouseEvent& e) override    { if (! e.mods.isPopupMenu()) Base::mouseDrag (e); }
        void mouseUp (const juce::MouseEvent& e) override      { if (! e.mods.isPopupMenu()) Base::mouseUp (e); }
    };

    /** A small circled plus, dim until pointed at: opens the picker. */
    struct AddButton final : public juce::Button
    {
        AddButton() : juce::Button ("Choose Controls")
        {
            setTooltip ("Choose the controls shown here");
        }

        void paintButton (juce::Graphics& g, bool isHighlighted, bool isDown) override
        {
            const auto r = getLocalBounds().toFloat().reduced (1.5f);
            const auto centre = r.getCentre();
            const float arm = r.getWidth() * 0.26f;

            g.setColour ((isHighlighted || isDown ? Colours::text : Colours::dimText).withMultipliedAlpha (isDown ? 0.8f : 1.0f));
            g.drawEllipse (r, 1.3f);
            g.drawLine (centre.x - arm, centre.y, centre.x + arm, centre.y, 1.5f);
            g.drawLine (centre.x, centre.y - arm, centre.x, centre.y + arm, 1.5f);
        }
    };

    /** A trigger's button, e.g. for "Next Preset": framed as the lists are, with an arrow. */
    struct TriggerButton : public juce::Button
    {
        TriggerButton (const juce::String& name, bool goesBack) : juce::Button (name), back (goesBack) {}

        void paintButton (juce::Graphics& g, bool isHighlighted, bool isDown) override
        {
            getLookAndFeel().drawButtonBackground (g, *this, findColour (juce::TextButton::buttonColourId), isHighlighted, isDown);

            const auto r = getLocalBounds().toFloat().withSizeKeepingCentre (9.0f, 10.0f);
            juce::Path arrow;

            if (back)
                arrow.addTriangle (r.getRight(), r.getY(), r.getRight(), r.getBottom(), r.getX(), r.getCentreY());
            else
                arrow.addTriangle (r.getX(), r.getY(), r.getX(), r.getBottom(), r.getRight(), r.getCentreY());

            g.setColour (Colours::text.withMultipliedAlpha (isDown ? 0.7f : 1.0f));
            g.fillPath (arrow);
        }

        const bool back;
    };

    struct Control
    {
        juce::AudioProcessorParameter* param = nullptr;
        CompactView::Kind kind = CompactView::Kind::knob;
        size_t savedIndex = 0;                  // In the saved list, which may have others not found
        juce::Rectangle<int> slot;              // In `content`

        std::unique_ptr<LeavesRightClick<juce::Slider>> knob;
        std::unique_ptr<LeavesRightClick<juce::ToggleButton>> toggle;
        std::unique_ptr<LeavesRightClick<juce::TextButton>> steps;
        std::unique_ptr<LeavesRightClick<TriggerButton>> trigger;
        juce::Label name;

        float shown = -1.0f;
        bool dragging = false, updating = false, pressed = false;

        juce::Component* component() const
        {
            if (knob != nullptr)   return knob.get();
            if (toggle != nullptr) return toggle.get();
            if (trigger != nullptr) return trigger.get();
            return steps.get();
        }
    };

    //==============================================================================
    static constexpr int margin = 10, slotWidth = 84, rowHeight = 104, switchWidth = 72, emptyWidth = 300;
    static constexpr int addWidth = 28, addSize = 20;
    static constexpr int programWidth = 176, programRowHeight = 40;
    static constexpr int nameHeight = 16, knobSize = 62, textHeight = 18;
    static inline const juce::Colour ledColour { 0xffd8d2c4 };   // Neutral: the plug-in's colour isn't known

    Host host;
    HasWindowViews* const effect;               // One of Curve's own, rather than a hosted plug-in
    std::vector<int> stepsShown;                // What its controls were last dimmed for

    std::vector<CompactView::Saved> saved;
    std::vector<std::unique_ptr<Control>> controls;
    juce::Label emptyLabel;
    AddButton addButton;

    juce::Label programLabel;
    LeavesRightClick<juce::TextButton> programButton;
    LeavesRightClick<juce::ArrowButton> previousProgram { "Previous Program", 0.5f, Colours::dimText },
                                        nextProgram { "Next Program", 0.0f, Colours::dimText };
    std::vector<size_t> programs;               // Those listed (see CompactView::listedPrograms())
    bool showsPrograms = false;
    int shownProgram = -2;
    juce::String shownProgramName;
    std::atomic<bool> programsChanged { false };
    std::vector<std::string> programNames;      // As last read (see readProgramNames())
    bool programDirty = true;                   // The program to be read again (see syncFromPlugin())
    juce::Component::SafePointer<juce::CallOutBox> picker;
    std::atomic<bool> parametersChanged { false };
    juce::Point<int> lastWide, lastNarrow;   // The base sizes last given

    //==============================================================================
    static juce::String getParameterId (juce::AudioProcessorParameter& p)
    {
        if (auto* hosted = dynamic_cast<juce::HostedAudioProcessorParameter*> (&p))
            return hosted->getParameterID();

        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (&p))
            return withId->getParameterID();

        return {};
    }

    /** The saved choice, or the default one, saved, if there's none yet. */
    void readChoice()
    {
        const auto params = describe (processor);
        const auto chosen = host.getChosen != nullptr ? host.getChosen() : std::optional<juce::String>();

        if (chosen.has_value())
        {
            saved = CompactView::decode (chosen->toStdString());
            return;
        }

        saved.clear();

        if (effect != nullptr)
        {
            for (const auto& id : EffectControls::getLive (effectName(), stepReader()))
                for (const auto& p : params)
                    if (p.id == id)
                        saved.push_back ({ p.id, p.name });
        }
        else
        {
            for (const auto i : CompactView::chooseDefaults (params, isInstrument (processor)))
                saved.push_back ({ params[i].id, params[i].name });
        }

        // Kept, so a later version of the plug-in, or of these defaults, doesn't change it
        saveChoice();
    }

    void saveChoice()
    {
        if (host.setChosen != nullptr)
            host.setChosen (juce::String (CompactView::encode (saved)));
    }

    //==============================================================================
    std::string effectName() const  { return processor.getName().toStdString(); }

    /** Which step a parameter is at, as EffectControls asks it. */
    static int currentStep (juce::AudioProcessorParameter& p)
    {
        return p.isDiscrete() ? stepOf (p.getValue(), p.getNumSteps()) : (p.getValue() > 0.0f ? 1 : 0);
    }

    EffectControls::Step stepReader() const
    {
        return [this] (const char* id)
        {
            for (auto* p : processor.getParameters())
                if (getParameterId (*p) == id)
                    return currentStep (*p);

            return 0;
        };
    }

    bool isInUse (juce::AudioProcessorParameter& p) const
    {
        return effect == nullptr || EffectControls::isInUse (effectName(), getParameterId (p).toStdString(), stepReader());
    }

    /** The effect's colour, and its controls that it doesn't use now dimmed, when its model or
        another of its choices has changed. */
    void updateForModel()
    {
        if (effect == nullptr)
            return;

        std::vector<int> steps;

        for (auto* p : processor.getParameters())
            steps.push_back (currentStep (*p));

        if (steps == stepsShown)
            return;

        stepsShown = steps;
        const auto argb = EffectControls::getColour (effectName(), stepReader());
        const auto colour = argb != 0 ? juce::Colour (argb) : Colours::accent;

        if (argb != 0)
            setAccent (colour);

        for (auto& c : controls)
        {
            const bool used = isInUse (*c->param);

            if (auto* comp = c->component())
            {
                comp->setEnabled (used);
                comp->setAlpha (used ? 1.0f : 0.35f);
            }

            c->name.setAlpha (used ? 1.0f : 0.45f);

            if (c->knob != nullptr)
            {
                c->knob->setColour (juce::Slider::rotarySliderFillColourId, colour);
                c->knob->setColour (juce::Slider::thumbColourId, colour.brighter (0.3f));
            }

            if (c->toggle != nullptr)
                c->toggle->setColour (juce::ToggleButton::tickColourId, colour);
        }
    }

    /** A trigger or knob held while it goes away is let go, so its gesture ends. */
    void releaseTriggers()
    {
        for (auto& c : controls)
        {
            if (! std::exchange (c->dragging, false))
                continue;

            // Unless the plug-in has made its parameters again since
            if (processor.getParameters().contains (c->param))
                c->param->endChangeGesture();

            // Still held, it moves nothing more
            c->knob->onDragEnd = nullptr;
            c->knob->onValueChange = nullptr;
        }

        for (auto& c : controls)
        {
            if (c->pressed)
            {
                c->pressed = false;

                if (processor.getParameters().contains (c->param))
                {
                    c->param->setValueNotifyingHost (0.0f);
                    c->param->endChangeGesture();
                }
            }
        }
    }

    /** Makes the controls again, for the saved choice as the plug-in's parameters now are. */
    void rebuild()
    {
        readChoice();
        releaseTriggers();

        for (auto& c : controls)
            if (auto* comp = c->component())
                content.removeChildComponent (comp);

        controls.clear();
        stepsShown.clear();

        const auto& parameters = processor.getParameters();
        const auto found = CompactView::resolve (saved, describe (processor));

        for (size_t i = 0; i < found.size() && controls.size() < CompactView::maxControls; ++i)
        {
            if (found[i] < 0)
                continue;

            auto c = std::make_unique<Control>();
            c->param = parameters[found[i]];
            c->savedIndex = i;
            c->kind = kindOf (*c->param);
            makeControl (*c);
            controls.push_back (std::move (c));
        }

        readPrograms();
        emptyLabel.setVisible (controls.empty() && ! showsPrograms);
        updateBaseSizes();
    }

    //==============================================================================
    /** The plug-in's program names, read again. Kept, not asked for as they're shown: hosting an AU,
        each name asked for makes the plug-in build its whole list of programs again, which a
        plug-in that loads programs on threads of its own may not survive being asked many times a
        second. So only when the view's made, when the menu opens, and for one that's changed. */
    void readProgramNames()
    {
        programNames.clear();
        const int count = processor.getNumPrograms();

        for (int i = 0; i < count; ++i)
            programNames.push_back (processor.getProgramName (i).toStdString());
    }

    juce::String programNameOf (int index) const
    {
        return juce::isPositiveAndBelow (index, (int) programNames.size()) ? juce::String (programNames[(size_t) index]) : juce::String();
    }

    /** Which programs are listed, and whether the selector shows: from the names as last read,
        unless they're to be read again. */
    void readPrograms (bool readNamesAgain = false)
    {
        if (readNamesAgain || programNames.empty())
            readProgramNames();

        const auto& names = programNames;
        // Curve's own effects have presets of their own, rather than programs
        programs = effect != nullptr ? std::vector<size_t>() : CompactView::listedPrograms (names);

        const auto chosen = host.getProgramsShown != nullptr ? host.getProgramsShown() : std::optional<bool>();
        showsPrograms = effect == nullptr && CompactView::offersPrograms (names)
                     && (chosen.has_value() ? *chosen : CompactView::showsProgramsByDefault (names, isInstrument (processor)));

        for (auto* c : { (juce::Component*) &programLabel, (juce::Component*) &programButton,
                         (juce::Component*) &previousProgram, (juce::Component*) &nextProgram })
            c->setVisible (showsPrograms);

        shownProgram = -2;
        programDirty = true;
    }

    bool offersPrograms() const     { return effect == nullptr && CompactView::offersPrograms (programNames); }

    void setProgramsShown (bool shouldShow)
    {
        if (host.setProgramsShown != nullptr)
            host.setProgramsShown (shouldShow);

        rebuild();
        syncFromPlugin();
    }

    void showPrograms()
    {
        // As they are now: a rig may have been saved into a slot meanwhile
        readProgramNames();
        programs = CompactView::listedPrograms (programNames);

        const int current = processor.getCurrentProgram();
        juce::PopupMenu menu;

        for (const auto i : programs)
            menu.addItem ((int) i + 1, juce::String ((int) i + 1) + "  " + programNameOf ((int) i), true, (int) i == current);

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&programButton),
                            [safeThis = SafePointer<CompactPluginView> (this)] (int result)
        {
            if (safeThis != nullptr && result > 0)
                safeThis->selectProgram (result - 1);
        });
    }

    void stepProgram (int direction)
    {
        if (const auto next = CompactView::steppedProgram (programs, processor.getCurrentProgram(), direction); next >= 0)
            selectProgram (next);
    }

    void selectProgram (int index)
    {
        if (! juce::isPositiveAndBelow (index, processor.getNumPrograms()))
            return;

        processor.setCurrentProgram (index);
        if (host.programChosen != nullptr)
            host.programChosen();
        programDirty = true;
        syncFromPlugin();
    }

    /** The name a control's shown by: the one it's been given, if any, else its parameter's. */
    juce::String shownName (const Control& c, int maximumLength) const
    {
        if (c.savedIndex < saved.size() && ! saved[c.savedIndex].label.empty())
            return juce::String (saved[c.savedIndex].label);

        return c.param->getName (maximumLength);
    }

    /** Gives a chosen control, as it's saved, a name to be shown by, or with none, back to its own. */
    void setLabel (const CompactView::Saved& control, const juce::String& label)
    {
        const auto text = label.trim().toStdString();
        const auto found = std::find_if (saved.begin(), saved.end(), [&control] (const CompactView::Saved& s)
        {
            return s.id == control.id && s.name == control.name;
        });

        if (found == saved.end() || found->label == text)
            return;

        found->label = text;
        saveChoice();
        rebuild();
        syncFromPlugin();
    }

    void makeControl (Control& c)
    {
        auto* param = c.param;
        auto* raw = &c;

        c.name.setText (shownName (c, 32), juce::dontSendNotification);
        c.name.setFont (juce::FontOptions (11.0f));
        c.name.setJustificationType (juce::Justification::centred);
        c.name.setColour (juce::Label::textColourId, Colours::dimText);
        c.name.setMinimumHorizontalScale (0.7f);
        c.name.setInterceptsMouseClicks (false, false);
        content.addAndMakeVisible (c.name);

        const auto menu = [this, raw] { showMenu (raw); };

        switch (c.kind)
        {
            case CompactView::Kind::knob:
            {
                c.knob = std::make_unique<LeavesRightClick<juce::Slider>> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
                auto& s = *c.knob;
                s.onMenu = menu;
                s.setRange (0.0, 1.0, 0.0);
                s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, slotWidth - 4, textHeight);
                s.setDoubleClickReturnValue (true, (double) param->getDefaultValue());
                s.textFromValueFunction = [this, param] (double v) { return withUnit (*param, param->getText ((float) v, 32)); };
                s.valueFromTextFunction = [param] (const juce::String& t) { return (double) param->getValueForText (t); };
                s.setTooltip (param->getName (128));
                MidiLearnable::mark (s);

                s.onDragStart = [raw] { raw->dragging = true;  raw->param->beginChangeGesture(); };
                s.onDragEnd   = [raw] { raw->dragging = false; raw->param->endChangeGesture(); };
                s.onValueChange = [raw]
                {
                    if (raw->updating)
                        return;

                    const auto v = (float) raw->knob->getValue();

                    // Text entry and double-click reset aren't drags: gestures of their own
                    if (! raw->dragging)
                        raw->param->beginChangeGesture();

                    raw->param->setValueNotifyingHost (v);
                    raw->shown = v;

                    if (! raw->dragging)
                        raw->param->endChangeGesture();
                };
                content.addAndMakeVisible (s);
                break;
            }

            case CompactView::Kind::toggle:
            {
                c.toggle = std::make_unique<LeavesRightClick<juce::ToggleButton>>();
                auto& t = *c.toggle;
                t.onMenu = menu;
                t.setTooltip (param->getName (128));
                MidiLearnable::mark (t);
                t.onClick = [raw]
                {
                    if (raw->updating)
                        return;

                    const auto v = raw->toggle->getToggleState() ? 1.0f : 0.0f;
                    raw->param->beginChangeGesture();
                    raw->param->setValueNotifyingHost (v);
                    raw->param->endChangeGesture();
                    raw->shown = v;
                };
                content.addAndMakeVisible (t);
                break;
            }

            case CompactView::Kind::stepped:
            {
                c.steps = std::make_unique<LeavesRightClick<juce::TextButton>>();
                auto& b = *c.steps;
                b.onMenu = menu;
                b.setTooltip (param->getName (128));
                MidiLearnable::mark (b);
                b.onClick = [this, raw] { showSteps (*raw); };
                content.addAndMakeVisible (b);
                break;
            }

            case CompactView::Kind::trigger:
            {
                // At the top while held, as a controller's button sends 127 then 0: one gesture,
                // which MIDI Learn picks up as it does a knob's
                const auto name = param->getName (128);
                c.trigger = std::make_unique<LeavesRightClick<TriggerButton>> (shownName (c, 128), CompactView::triggerGoesBack (name.toStdString()));
                auto& b = *c.trigger;
                b.onMenu = menu;
                b.setTooltip (name);
                MidiLearnable::mark (b);
                b.onStateChange = [raw]
                {
                    const bool down = raw->trigger->isDown();

                    if (down == raw->pressed)
                        return;

                    raw->pressed = down;

                    if (down)
                        raw->param->beginChangeGesture();

                    raw->param->setValueNotifyingHost (down ? 1.0f : 0.0f);

                    if (! down)
                        raw->param->endChangeGesture();
                };
                content.addAndMakeVisible (b);
                break;
            }
        }
    }

    // Not for Curve's own effects, whose text has its unit, or one that suits it, e.g. Hz for a rate in %
    juce::String withUnit (juce::AudioProcessorParameter& p, const juce::String& text) const
    {
        if (effect != nullptr)
            return text;

        const auto unit = p.getLabel().trim();
        return unit.isEmpty() || text.endsWithIgnoreCase (unit) ? text : text + " " + unit;
    }

    static float stepValue (int step, int numSteps)
    {
        return numSteps > 1 ? (float) step / (float) (numSteps - 1) : 0.0f;
    }

    static int stepOf (float value, int numSteps)
    {
        return juce::jlimit (0, juce::jmax (0, numSteps - 1), juce::roundToInt (value * (float) (numSteps - 1)));
    }

    void showSteps (Control& c)
    {
        auto* param = c.param;
        const int n = param->getNumSteps();
        const int current = stepOf (param->getValue(), n);
        juce::PopupMenu menu;

        for (int i = 0; i < n; ++i)
            menu.addItem (i + 1, withUnit (*param, param->getText (stepValue (i, n), 32)), true, i == current);

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (c.steps.get()),
                            [safeThis = SafePointer<CompactPluginView> (this), param, n] (int result)
        {
            if (safeThis == nullptr || result <= 0)
                return;

            // The plug-in may have made its parameters again while the menu was open
            if (! safeThis->processor.getParameters().contains (param) || param->getNumSteps() != n)
                return;

            param->beginChangeGesture();
            param->setValueNotifyingHost (stepValue (result - 1, n));
            param->endChangeGesture();
            safeThis->syncFromPlugin();
        });
    }

    //==============================================================================
    // A row of slots and the footswitch at its end; narrow, two rows with the footswitch under them
    juce::Point<int> wideSize() const
    {
        if (controls.empty() && ! showsPrograms)
            return { emptyWidth, rowHeight + 2 * margin };

        return { 2 * margin + (showsPrograms ? programWidth : 0) + (int) controls.size() * slotWidth + addWidth + switchWidth,
                 rowHeight + 2 * margin };
    }

    // Narrow, the program selector is a row of its own over the controls
    int narrowTop() const   { return margin + (showsPrograms ? programRowHeight : 0); }

    juce::Point<int> narrowSize() const
    {
        if (controls.size() < 3)
            return {};

        const int columns = ((int) controls.size() + 1) / 2;
        return { juce::jmax (2 * margin + columns * slotWidth, 2 * margin + switchWidth, showsPrograms ? 2 * margin + programWidth : 0),
                 narrowTop() + margin + 2 * rowHeight + switchHeight() };
    }

    static int switchHeight() { return 96; }

    void updateBaseSizes()
    {
        const auto wide = wideSize();
        const auto narrow = narrowSize();

        // At the scale it was, in the layout it was, so the knobs stay the size they were
        const bool open = lastWide.x > 0;
        const bool wasNarrow = open && isNarrow() && ! lastNarrow.isOrigin();
        const auto before = wasNarrow ? lastNarrow : lastWide;
        const float scale = open ? juce::jmax (0.65f, juce::jmin ((float) getWidth() / (float) juce::jmax (1, before.x),
                                                                  (float) getHeight() / (float) juce::jmax (1, before.y)))
                                 : 1.0f;

        setBaseSizes (wide, narrow);
        lastWide = wide;
        lastNarrow = narrow;

        if (open)
        {
            const auto base = wasNarrow && ! narrow.isOrigin() ? narrow : wide;
            setSize (juce::roundToInt ((float) base.x * scale), juce::roundToInt ((float) base.y * scale));
        }
    }

    bool hasTitleRow() const override   { return false; }

    juce::Rectangle<int> getBypassArea() const override
    {
        if (isNarrow() && ! controls.empty())
            return { (content.getWidth() - switchWidth) / 2, narrowTop() + 2 * rowHeight, switchWidth, switchHeight() };

        return { content.getWidth() - margin - switchWidth, margin, switchWidth, rowHeight };
    }

    void layoutContent() override
    {
        int left0 = margin, top = margin;

        if (showsPrograms)
        {
            if (isNarrow() && ! controls.empty())
            {
                // A row along the top: the name, the arrows either side of the program
                auto row = juce::Rectangle<int> (margin, margin, content.getWidth() - 2 * margin, programRowHeight).reduced (0, 6);
                programLabel.setBounds (row.removeFromLeft (56));
                previousProgram.setBounds (row.removeFromLeft (22).reduced (3, 4));
                nextProgram.setBounds (row.removeFromRight (22).reduced (3, 4));
                programButton.setBounds (row.reduced (2, 0));
                top = narrowTop();
            }
            else
            {
                // The first slot, wider: the name, the program level with the knobs, the arrows under it
                auto slot = juce::Rectangle<int> (margin, margin, programWidth, rowHeight).reduced (4, 0);
                programLabel.setBounds (slot.removeFromTop (nameHeight));
                const auto button = slot.withSizeKeepingCentre (slot.getWidth(), 26).withY (slot.getY() + 2 + knobSize / 2 - 13);
                programButton.setBounds (button);
                const auto arrows = juce::Rectangle<int> (button.getX(), button.getBottom() + 8, button.getWidth(), 18);
                previousProgram.setBounds (arrows.withSizeKeepingCentre (18, 14).translated (-20, 0));
                nextProgram.setBounds (arrows.withSizeKeepingCentre (18, 14).translated (20, 0));
                left0 += programWidth;
            }
        }

        if (controls.empty() && ! showsPrograms)
        {
            const auto area = juce::Rectangle<int> (margin, margin, content.getWidth() - 3 * margin - switchWidth, rowHeight);
            emptyLabel.setBounds (area.withTrimmedBottom (rowHeight / 2));
            addButton.setBounds (area.withTrimmedTop (rowHeight / 2).withSizeKeepingCentre (addSize, addSize).withY (area.getCentreY() + 4));
            return;
        }

        const int columns = isNarrow() ? ((int) controls.size() + 1) / 2 : (int) controls.size();

        for (size_t i = 0; i < controls.size(); ++i)
        {
            auto& c = *controls[i];
            const int row = (int) i / columns, column = (int) i % columns;

            // The second row centred under the first
            const int inRow = row == 0 ? juce::jmin (columns, (int) controls.size()) : (int) controls.size() - columns;
            const int rowWidth = inRow * slotWidth;
            const int left = isNarrow() ? (content.getWidth() - rowWidth) / 2 : left0;

            c.slot = { left + column * slotWidth, top + row * rowHeight, slotWidth, rowHeight };
            auto area = c.slot.reduced (2, 0);
            c.name.setBounds (area.removeFromTop (nameHeight));
            area.removeFromTop (2);

            switch (c.kind)
            {
                case CompactView::Kind::knob:
                    c.knob->setBounds (area.withSizeKeepingCentre (area.getWidth(), knobSize + textHeight).withY (area.getY()));
                    break;

                case CompactView::Kind::toggle:
                    c.toggle->setBounds (area.withSizeKeepingCentre (44, 26).withY (area.getY() + knobSize / 2 - 13));
                    break;

                case CompactView::Kind::stepped:
                    c.steps->setBounds (area.withSizeKeepingCentre (area.getWidth() - 4, 24).withY (area.getY() + knobSize / 2 - 12));
                    break;

                case CompactView::Kind::trigger:
                    c.trigger->setBounds (area.withSizeKeepingCentre (44, 26).withY (area.getY() + knobSize / 2 - 13));
                    break;
            }
        }

        // After the last control, level with the knobs; narrow, beside the footswitch
        if (isNarrow() && ! controls.empty())
            addButton.setBounds (margin, top + 2 * rowHeight + (switchHeight() - addSize) / 2, addSize, addSize);
        else
            addButton.setBounds (left0 + (int) controls.size() * slotWidth + (addWidth - addSize) / 2,
                                 margin + nameHeight + 2 + (knobSize - addSize) / 2, addSize, addSize);
    }

    //==============================================================================
    Control* findControlAt (juce::Point<float> positionInContent) const
    {
        for (auto& c : controls)
            if (c->slot.toFloat().contains (positionInContent))
                return c.get();

        return nullptr;
    }

    void showMenu (Control* control)
    {
        juce::PopupMenu menu;
        menu.addItem ("Choose Controls...", [this] { showPicker(); });

        if (offersPrograms())
            menu.addItem ("Show Program Selector", true, showsPrograms, [this] { setProgramsShown (! showsPrograms); });

        if (control != nullptr)
        {
            const auto index = (size_t) std::distance (controls.begin(), std::find_if (controls.begin(), controls.end(),
                                                                                       [control] (auto& c) { return c.get() == control; }));
            const auto savedIndex = control->savedIndex;

            menu.addSeparator();
            menu.addItem ("Move Left", index > 0, false, [this, index] { swapControls (index - 1, index); });
            menu.addItem ("Move Right", index + 1 < controls.size(), false, [this, index] { swapControls (index, index + 1); });
            menu.addItem ("Remove " + shownName (*control, 32).quoted(), [this, savedIndex] { removeSaved (savedIndex); });
        }

        menu.addSeparator();

        if (effect != nullptr)
        {
            for (const auto v : effect->getWindowViews())
                menu.addItem (effect->getViewName (v), true, v == WindowView::custom, [this, v]
                {
                    if (v != WindowView::custom && host.chooseView != nullptr)
                        host.chooseView (v);
                });

            menu.showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (*this));
            return;
        }

        menu.addItem ("Show Native UI", [this]
        {
            if (host.showPluginWindow != nullptr)
                host.showPluginWindow();
        });

        // The view goes with its window: closed meanwhile, nothing chosen runs
        menu.showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (*this));
    }

    // Two shown controls' places swapped in the saved list, wherever unfound ones sit between them
    void swapControls (size_t a, size_t b)
    {
        if (a >= controls.size() || b >= controls.size())
            return;

        std::swap (saved[controls[a]->savedIndex], saved[controls[b]->savedIndex]);
        saveChoice();
        rebuild();
        syncFromPlugin();
    }

    void removeSaved (size_t savedIndex)
    {
        if (savedIndex >= saved.size())
            return;

        saved.erase (saved.begin() + (std::ptrdiff_t) savedIndex);
        saveChoice();
        rebuild();
        syncFromPlugin();
    }

    //==============================================================================
    /** The picker: the plug-in's parameters, searchable, in groups by a shared start of their names,
        each with a tick for whether it's shown. A ticked one goes at the end. */
    class Picker final : public juce::Component,
                         private juce::ListBoxModel
    {
    public:
        explicit Picker (CompactPluginView& v) : view (&v)
        {
            search.setTextToShowWhenEmpty ("Search", Colours::dimText);
            search.onTextChange = [this] { refilter(); };
            addAndMakeVisible (search);

            list.setModel (this);
            list.setRowHeight (22);
            addAndMakeVisible (list);

            count.setFont (juce::FontOptions (11.0f));
            count.setColour (juce::Label::textColourId, Colours::dimText);
            addAndMakeVisible (count);

            // Over the column of names the chosen ones are shown by
            nameHeading.setText ("Name Shown", juce::dontSendNotification);
            nameHeading.setFont (juce::FontOptions (11.0f).withStyle ("Bold"));
            nameHeading.setColour (juce::Label::textColourId, Colours::dimText);
            nameHeading.setTooltip ("Name to show instead of the control's own");
            addAndMakeVisible (nameHeading);

            // Only for a plug-in with programs to choose between
            programs.setButtonText ("Program selector");
            programs.setTooltip ("Show the plug-in's program selector");
            programs.setToggleState (v.showsPrograms, juce::dontSendNotification);
            programs.onClick = [this]
            {
                if (view != nullptr)
                    view->setProgramsShown (programs.getToggleState());
            };
            addChildComponent (programs);
            programs.setVisible (v.offersPrograms());

            refilter();
            setSize (420, 460);

            // Every click in it, as one outside a name being typed finishes it (see mouseDown())
            addMouseListener (this, true);
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced (8);

            if (programs.isVisible())
            {
                programs.setBounds (area.removeFromTop (24));
                area.removeFromTop (4);
            }

            search.setBounds (area.removeFromTop (24));
            area.removeFromTop (4);
            nameHeading.setBounds (area.removeFromTop (16).withTrimmedLeft (nameColumn (area.getWidth())));
            count.setBounds (area.removeFromBottom (18));
            list.setBounds (area);
        }

        void visibilityChanged() override
        {
            if (isShowing())
                search.grabKeyboardFocus();
        }

    private:
        struct Row
        {
            juce::String header;   // A group's label; empty for a parameter's row
            int param = -1;        // Index into the plug-in's parameters
        };

        juce::Component::SafePointer<CompactPluginView> view;
        juce::ToggleButton programs;
        juce::TextEditor search;
        juce::ListBox list;
        juce::Label count, nameHeading;
        std::vector<Row> rows;

        /** Where the column of names starts, across a row this wide. */
        static int nameColumn (int width)   { return juce::jmax (150, width * 11 / 20); }

        /** A chosen control's row: the name it's shown by, typed in, over the column. Clicks
            elsewhere in the row go through to the row, to tick or untick it. */
        class NameCell final : public juce::Component
        {
        public:
            explicit NameCell (Picker& p) : picker (p)
            {
                setInterceptsMouseClicks (false, true);
                editor.setSelectAllWhenFocused (true);

                editor.setFont (juce::FontOptions (13.0f));
                editor.setColour (juce::TextEditor::backgroundColourId, Colours::control);
                editor.setColour (juce::TextEditor::textColourId, Colours::text);
                editor.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
                editor.setColour (juce::TextEditor::focusedOutlineColourId, Colours::accent);
                editor.setIndents (6, 2);
                editor.onReturnKey = [this] { commit(); unfocusAllComponents(); };
                editor.onEscapeKey = [this] { editor.setText (shownLabel, false); unfocusAllComponents(); };
                editor.onFocusLost = [this] { commit(); };
                addAndMakeVisible (editor);
            }

            // Closed while typing, e.g. by a click outside the picker: kept, once the picker's gone
            ~NameCell() override
            {
                if (editor.getText() != shownLabel)
                    juce::MessageManager::callAsync ([owner = picker.view, which = control, label = editor.getText()]
                    {
                        if (owner != nullptr)
                            owner->setLabel (which, label);
                    });
            }

            void show (const CompactView::Saved& which, const juce::String& label, const juce::String& ownName)
            {
                control = which;
                shownLabel = label;

                if (! editor.hasKeyboardFocus (true))
                    editor.setText (label, false);

                editor.setTextToShowWhenEmpty (ownName, Colours::dimText);
            }

            void resized() override
            {
                editor.setBounds (getLocalBounds().withTrimmedLeft (nameColumn (getWidth())).withTrimmedRight (4).reduced (0, 2));
            }

        private:
            void commit()
            {
                if (editor.getText() != shownLabel && picker.view != nullptr)
                {
                    shownLabel = editor.getText();
                    picker.view->setLabel (control, shownLabel);
                }
            }

            Picker& picker;
            juce::TextEditor editor;
            CompactView::Saved control;   // As it's saved, which it's found by again
            juce::String shownLabel;
        };

        // A click anywhere else in the picker finishes typing a name, which then shows
        void mouseDown (const juce::MouseEvent& e) override
        {
            auto* focused = juce::Component::getCurrentlyFocusedComponent();

            if (focused != nullptr && focused != e.originalComponent && ! focused->isParentOf (e.originalComponent)
                && dynamic_cast<NameCell*> (focused->getParentComponent()) != nullptr)
                focused->giveAwayKeyboardFocus();
        }

        juce::Component* refreshComponentForRow (int row, bool, juce::Component* existing) override
        {
            const int chosen = juce::isPositiveAndBelow (row, (int) rows.size()) && rows[(size_t) row].param >= 0
                                   ? chosenIndex (rows[(size_t) row].param) : -1;

            if (chosen < 0 || view == nullptr)
            {
                delete existing;
                return nullptr;
            }

            auto* cell = dynamic_cast<NameCell*> (existing);

            if (cell == nullptr)
            {
                delete existing;
                cell = new NameCell (*this);
            }

            const auto& control = *view->controls[(size_t) chosen];
            const auto index = control.savedIndex;

            if (index < view->saved.size())
                cell->show (view->saved[index], juce::String (view->saved[index].label), control.param->getName (64));
            return cell;
        }

        void refilter()
        {
            rows.clear();

            if (view == nullptr)
                return;

            const auto params = describe (view->processor);
            std::vector<std::string> names;

            for (const auto& p : params)
                names.push_back (p.name);

            const auto needle = search.getText().trim();

            for (const auto& g : CompactView::group (names))
            {
                std::vector<int> members;

                for (const auto i : g.members)
                {
                    // The footswitch is the bypass
                    if (params[i].isBypass)
                        continue;

                    if (needle.isEmpty() || juce::String (params[i].name).containsIgnoreCase (needle))
                        members.push_back ((int) i);
                }

                if (members.empty())
                    continue;

                if (! g.label.empty())
                    rows.push_back ({ juce::String (g.label), -1 });

                for (const auto i : members)
                    rows.push_back ({ {}, i });
            }

            list.updateContent();
            list.repaint();
            updateCount();
        }

        void updateCount()
        {
            if (view != nullptr)
                count.setText (juce::String ((int) view->controls.size()) + " of " + juce::String ((int) CompactView::maxControls)
                                   + " shown. Right-click one in the view to move it",
                               juce::dontSendNotification);
        }

        int chosenIndex (int param) const
        {
            if (view == nullptr)
                return -1;

            for (size_t i = 0; i < view->controls.size(); ++i)
                if (view->controls[i]->param->getParameterIndex() == param)
                    return (int) i;

            return -1;
        }

        int getNumRows() override   { return (int) rows.size(); }

        void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool) override
        {
            if (! juce::isPositiveAndBelow (row, (int) rows.size()) || view == nullptr)
                return;

            const auto& r = rows[(size_t) row];

            if (r.param < 0)
            {
                g.setColour (Colours::dimText);
                g.setFont (juce::FontOptions (11.0f).withStyle ("Bold"));
                g.drawText (r.header.toUpperCase(), 6, 0, width - 12, height, juce::Justification::bottomLeft);
                return;
            }

            const bool chosen = chosenIndex (r.param) >= 0;
            const bool full = view->controls.size() >= CompactView::maxControls;
            const auto box = juce::Rectangle<float> (6.0f, (float) height / 2.0f - 7.0f, 14.0f, 14.0f);

            g.setColour (chosen ? Colours::accent : Colours::control);
            g.fillRoundedRectangle (box, 3.0f);

            if (chosen)
            {
                juce::Path tick;
                tick.startNewSubPath (box.getX() + 3.0f, box.getCentreY());
                tick.lineTo (box.getX() + 6.0f, box.getBottom() - 3.5f);
                tick.lineTo (box.getRight() - 3.0f, box.getY() + 3.5f);
                g.setColour (Colours::canvas);
                g.strokePath (tick, juce::PathStrokeType (1.8f));
            }

            auto* param = view->processor.getParameters()[r.param];
            const bool used = param != nullptr && view->isInUse (*param);
            g.setColour ((chosen || ! full) && used ? Colours::text : Colours::dimText);
            g.setFont (juce::FontOptions (13.0f));
            g.drawText (param != nullptr ? param->getName (64) : juce::String(), 28, 0, nameColumn (width) - 34, height, juce::Justification::centredLeft, true);
        }

        void listBoxItemClicked (int row, const juce::MouseEvent&) override
        {
            if (! juce::isPositiveAndBelow (row, (int) rows.size()) || view == nullptr || rows[(size_t) row].param < 0)
                return;

            view->toggleChosen (rows[(size_t) row].param);
            list.updateContent();
            list.repaint();
            updateCount();
        }
    };

    void toggleChosen (int paramIndex)
    {
        auto* param = processor.getParameters()[paramIndex];

        if (param == nullptr)
            return;

        for (auto& c : controls)
        {
            if (c->param == param)
            {
                removeSaved (c->savedIndex);
                return;
            }
        }

        if (controls.size() >= CompactView::maxControls)
            return;

        saved.push_back ({ getParameterId (*param).toStdString(), param->getName (128).toStdString() });
        saveChoice();
        rebuild();
        syncFromPlugin();
    }

    /** Opens the list of the plug-in's parameters to choose from. */
    void showPicker()
    {
        if (picker != nullptr)
            return;

        // On the desktop, as the list is taller than a compact window
        auto& box = juce::CallOutBox::launchAsynchronously (std::make_unique<Picker> (*this), getScreenBounds(), nullptr);
        picker = &box;
    }

    //==============================================================================
    /** The controls as the plug-in's parameters now are, and the footswitch as the node is. */
    void syncFromPlugin()
    {
        updateForModel();

        for (auto& cp : controls)
        {
            auto& c = *cp;
            const auto v = c.param->getValue();

            if (c.dragging || std::abs (v - c.shown) < 1.0e-6f)
                continue;

            c.shown = v;
            const juce::ScopedValueSetter<bool> updating (c.updating, true);

            switch (c.kind)
            {
                case CompactView::Kind::knob:
                    c.knob->setValue ((double) v, juce::dontSendNotification);
                    c.knob->updateText();
                    break;

                case CompactView::Kind::toggle:
                    c.toggle->setToggleState (v >= 0.5f, juce::dontSendNotification);
                    break;

                case CompactView::Kind::stepped:
                    c.steps->setButtonText (withUnit (*c.param, c.param->getCurrentValueAsText()));
                    break;

                case CompactView::Kind::trigger:    // An action: nothing to show
                    break;
            }
        }

        // Not polled: read when the view's made, when it chooses one, and when the plug-in says it's
        // changed (see audioProcessorChanged()). Its name is kept (see readProgramNames())
        if (showsPrograms && programDirty)
        {
            programDirty = false;
            const int current = processor.getCurrentProgram();
            const auto name = programNameOf (current);

            if (current != shownProgram || name != shownProgramName)
            {
                shownProgram = current;
                shownProgramName = name;
                programButton.setButtonText (juce::String (current + 1) + "  " + name);
                previousProgram.setEnabled (CompactView::steppedProgram (programs, current, -1) >= 0);
                nextProgram.setEnabled (CompactView::steppedProgram (programs, current, 1) >= 0);
            }
        }

        if (host.isBypassed != nullptr)
            bypassSwitch.setToggleState (host.isBypassed(), juce::dontSendNotification);
    }

public:
    /** The node's bypass changed, which the graph says (see PluginWindow::nodeBypassChanged()). */
    void bypassChanged()
    {
        if (host.isBypassed != nullptr)
            bypassSwitch.setToggleState (host.isBypassed(), juce::dontSendNotification);
    }

private:
    // Nothing's polled: the plug-in says what's changed, on any thread, and the view follows on the
    // message thread
    void handleAsyncUpdate() override
    {
        if (parametersChanged.exchange (false))
            rebuild();
        else if (programsChanged.exchange (false))
            refreshProgramList();

        syncFromPlugin();
    }

    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& details) override
    {
        // Renamed or re-ranged, or a different set: made again
        if (details.parameterInfoChanged)
            parametersChanged = true;

        // A program chosen, or saved into a slot, which may give it a name
        if (details.programChanged)
            programsChanged = true;

        if (details.parameterInfoChanged || details.programChanged)
            triggerAsyncUpdate();
    }

    // Any parameter, its own bypass included: the shown ones are read again, which is cheap
    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override
    {
        triggerAsyncUpdate();
    }

    // The current program's name read again, as a rig saved into its slot names it; the whole list
    // only if that changed, and laid out again only if the selector comes or goes
    void refreshProgramList()
    {
        const int current = processor.getCurrentProgram();

        if (! juce::isPositiveAndBelow (current, (int) programNames.size())
            || processor.getProgramName (current).toStdString() == programNames[(size_t) current])
        {
            programDirty = true;
            return;
        }

        const bool before = showsPrograms;
        readPrograms (true);

        if (showsPrograms != before)
            rebuild();
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CompactPluginView)
};

}
