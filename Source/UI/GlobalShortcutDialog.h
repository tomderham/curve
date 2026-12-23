/*
==============================================================================
   Copyright (c) Thomas Derham

   You may also use this code under the terms of the AGPLv3:
   https://www.gnu.org/licenses/agpl-3.0.en.html

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "GlobalShortcutManager.h"
#include "CurveColours.h"

class GlobalShortcutDialog : public juce::Component {
public:
    using SaveCallback = std::function<void(bool enabled, uint32_t keyCode, uint32_t modifiers, const juce::String& text)>;

    /** Which shortcut the dialog sets */
    struct Purpose {
        juce::String title, description;
        bool hasDefault = true; // ⌥⇧C, the menu shortcut's
        GlobalShortcutManager::Shortcut shortcut = GlobalShortcutManager::Shortcut::menu;
    };

    static Purpose menuPurpose() {
        return { "Global Menu Shortcut",
                 "Open Curve's menu bar panel from anywhere on macOS, even when running in the background.", true };
    }

    static Purpose pluginWindowsPurpose() {
        return { "Plug-in Windows Shortcut",
                 "Show or hide the current preset's plug-in windows from anywhere on macOS.", false,
                 GlobalShortcutManager::Shortcut::pluginWindows };
    }

    static Purpose windowLayoutPurpose() {
        return { "Window Layout Shortcut",
                 "Put the current preset's plug-in windows back as its window layout has them, from anywhere on macOS.", false,
                 GlobalShortcutManager::Shortcut::windowLayout };
    }

    GlobalShortcutDialog(bool initialEnabled,
                         uint32_t initialKeyCode,
                         uint32_t initialModifiers,
                         const juce::String& initialText,
                         SaveCallback onSaveCallback,
                         Purpose purposeToUse = menuPurpose())
        : purpose(std::move(purposeToUse)),
          isEnabled(initialEnabled),
          currentKeyCode(initialKeyCode),
          currentModifiers(initialModifiers),
          currentText(initialText),
          onSave(std::move(onSaveCallback))
    {
        setSize(420, 260);

        titleLabel.setText(purpose.title, juce::dontSendNotification);
        titleLabel.setFont(juce::FontOptions(18.0f, juce::Font::bold));
        titleLabel.setColour(juce::Label::textColourId, juce::Colours::white);
        titleLabel.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(titleLabel);

        descLabel.setText(purpose.description, juce::dontSendNotification);
        descLabel.setFont(juce::FontOptions(12.0f));
        descLabel.setColour(juce::Label::textColourId, Curve::Colours::text);
        descLabel.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(descLabel);

        updateShortcutDisplay();
        shortcutBox.setFont(juce::FontOptions(22.0f, juce::Font::bold));
        shortcutBox.setColour(juce::Label::textColourId, juce::Colours::white);
        shortcutBox.setColour(juce::Label::backgroundColourId, Curve::Colours::control);
        shortcutBox.setColour(juce::Label::outlineColourId, Curve::Colours::edge);
        shortcutBox.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(shortcutBox);

        hintLabel.setText("Click 'Record Shortcut' below, then press your desired key combination.",
                          juce::dontSendNotification);
        hintLabel.setFont(juce::FontOptions(11.0f));
        hintLabel.setColour(juce::Label::textColourId, Curve::Colours::dimText);
        hintLabel.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(hintLabel);

        recordButton.setButtonText("Record Shortcut");
        recordButton.onClick = [this] { startRecording(); };
        addAndMakeVisible(recordButton);

        resetButton.setButtonText("Reset to Default");
        resetButton.onClick = [this] {
            isEnabled = true;
            currentKeyCode = GlobalShortcutManager::defaultCarbonKeyCode;
            currentModifiers = GlobalShortcutManager::defaultCarbonModifiers;
            currentText = GlobalShortcutManager::defaultShortcutText();
            isRecording = false;
            hintLabel.setText(juce::String::fromUTF8 ("Reset to default (⌥⇧C)."), juce::dontSendNotification);
            updateShortcutDisplay();
        };
        if (purpose.hasDefault)
            addAndMakeVisible(resetButton);

        disableButton.setButtonText("Disable");
        disableButton.onClick = [this] {
            isEnabled = false;
            isRecording = false;
            hintLabel.setText("Global shortcut disabled.", juce::dontSendNotification);
            updateShortcutDisplay();
        };
        addAndMakeVisible(disableButton);

        saveButton.setButtonText("Save");
        saveButton.onClick = [this] {
            if (isEnabled && currentText.isNotEmpty()
                && !GlobalShortcutManager::isAvailable(currentKeyCode, currentModifiers, purpose.shortcut)) {
                hintLabel.setText(currentText + " is already another shortcut. Record a different one.", juce::dontSendNotification);
                return;
            }

            if (onSave)
                onSave(isEnabled, currentKeyCode, currentModifiers, currentText);
            closeDialog();
        };
        addAndMakeVisible(saveButton);

        cancelButton.setButtonText("Cancel");
        cancelButton.onClick = [this] { closeDialog(); };
        addAndMakeVisible(cancelButton);

        setWantsKeyboardFocus(true);
    }

    void startRecording() {
        isRecording = true;
        shortcutBox.setText("Press key combination...", juce::dontSendNotification);
        shortcutBox.setColour(juce::Label::outlineColourId, Curve::Colours::accent);
        hintLabel.setText(juce::String::fromUTF8 ("Press keys now (e.g. ⌥⇧C). Press Esc to cancel."), juce::dontSendNotification);
        grabKeyboardFocus();
    }

    bool keyPressed(const juce::KeyPress& key) override {
        if (!isRecording)
            return false;

        if (key.isKeyCode(juce::KeyPress::escapeKey)) {
            isRecording = false;
            hintLabel.setText("Recording cancelled.", juce::dontSendNotification);
            updateShortcutDisplay();
            return true;
        }

        auto mods = key.getModifiers();
        // Require at least one non-shift modifier (Command, Alt/Option, or Ctrl)
        if (!mods.isCommandDown() && !mods.isAltDown() && !mods.isCtrlDown()) {
            hintLabel.setText(juce::String::fromUTF8 ("Please include at least Command (⌘), Option (⌥), or Control (⌃)."),
                              juce::dontSendNotification);
            return true;
        }

        uint32_t carbonCode = 0;
        uint32_t carbonMods = 0;
        if (GlobalShortcutManager::juceKeyPressToCarbon(key, carbonCode, carbonMods)) {
            currentKeyCode = carbonCode;
            currentModifiers = carbonMods;
            currentText = GlobalShortcutManager::carbonShortcutToString(carbonCode, carbonMods);
            isEnabled = true;
            isRecording = false;
            hintLabel.setText("Recorded! Click 'Save' to apply.", juce::dontSendNotification);
            updateShortcutDisplay();
            return true;
        }

        return false;
    }

    void resized() override {
        auto r = getLocalBounds().reduced(20, 15);

        titleLabel.setBounds(r.removeFromTop(26));
        descLabel.setBounds(r.removeFromTop(34));

        r.removeFromTop(8);
        shortcutBox.setBounds(r.removeFromTop(48).reduced(40, 0));
        r.removeFromTop(6);
        hintLabel.setBounds(r.removeFromTop(18));

        r.removeFromTop(12);
        auto actionRow = r.removeFromTop(28);
        const int numButtons = purpose.hasDefault ? 3 : 2;
        int actionBtnW = (actionRow.getWidth() - 8 * (numButtons - 1)) / numButtons;
        recordButton.setBounds(actionRow.removeFromLeft(actionBtnW));
        actionRow.removeFromLeft(8);

        if (purpose.hasDefault) {
            resetButton.setBounds(actionRow.removeFromLeft(actionBtnW));
            actionRow.removeFromLeft(8);
        }

        disableButton.setBounds(actionRow);

        r.removeFromTop(14);
        auto bottomRow = r.removeFromBottom(28);
        cancelButton.setBounds(bottomRow.removeFromRight(80));
        bottomRow.removeFromRight(10);
        saveButton.setBounds(bottomRow.removeFromRight(80));
    }

    static void showDialog(bool enabled, uint32_t keyCode, uint32_t modifiers, const juce::String& text, SaveCallback onSave,
                           Purpose purpose = menuPurpose()) {
        const auto title = purpose.title;
        auto* dialogComp = new GlobalShortcutDialog(enabled, keyCode, modifiers, text, std::move(onSave), std::move(purpose));

        juce::DialogWindow::LaunchOptions options;
        options.dialogTitle = title;
        options.content.setOwned(dialogComp);
        options.dialogBackgroundColour = Curve::Colours::surface;
        options.escapeKeyTriggersCloseButton = true;
        options.useNativeTitleBar = true;
        options.resizable = false;

        options.launchAsync();
    }

private:
    void updateShortcutDisplay() {
        if (!isEnabled) {
            shortcutBox.setText("(Disabled)", juce::dontSendNotification);
            shortcutBox.setColour(juce::Label::outlineColourId, Curve::Colours::dimText);
        } else {
            shortcutBox.setText(currentText.isNotEmpty() ? currentText : GlobalShortcutManager::defaultShortcutText(),
                                juce::dontSendNotification);
            shortcutBox.setColour(juce::Label::outlineColourId, Curve::Colours::edge);
        }
    }

    void closeDialog() {
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState(0);
    }

    Purpose purpose;
    bool isEnabled = true;
    uint32_t currentKeyCode = GlobalShortcutManager::defaultCarbonKeyCode;
    uint32_t currentModifiers = GlobalShortcutManager::defaultCarbonModifiers;
    juce::String currentText = GlobalShortcutManager::defaultShortcutText();
    bool isRecording = false;
    SaveCallback onSave;

    juce::Label titleLabel;
    juce::Label descLabel;
    juce::Label shortcutBox;
    juce::Label hintLabel;
    juce::TextButton recordButton;
    juce::TextButton resetButton;
    juce::TextButton disableButton;
    juce::TextButton saveButton;
    juce::TextButton cancelButton;
};
