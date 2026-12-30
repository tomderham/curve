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
   JUCE Website Terms of Service:
  https://juce.com/juce-website-terms-of-service/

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
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <thread>
#include "UI/MainHostWindow.h"
#include "UI/CurveColours.h"
#include "UI/CurveLookAndFeel.h"
#include "UI/HelpBookManager.h"
#include "Plugins/EffectHelp.h"
#include "Plugins/InternalPlugins.h"
#include "UI/AudioResilienceManager.h"
#include "UI/MicrophonePermission.h"
#include "UI/AppReplacement.h"
#include "UI/ApplicationsFolder.h"
#include "UI/IdleReleaseController.h"
#include "Plugins/AudioWake.h"
#include "Plugins/AudioRecorderNode.h"
#include "Plugins/HarmonyIdeasNode.h"
#include "Plugins/LooperNode.h"
#include "Plugins/LoopPlayerNode.h"
#include "Plugins/PlayerNode.h"
#include "UI/GitHubUpdater.h"
#include "UI/LoginItemManager.h"
#include "UI/SystemSleepManager.h"
#include "UI/VolumeKeyManager.h"
#include "UI/DockIconManager.h"
#include "UI/WindowArrangement.h"
#include "UI/TrayIconController.h"
#include "UI/DefaultPresets.h"
#include "UI/SessionRecovery.h"
#include "AudioDiagnostics.h"
#include "UI/OutputGuard.h"
#include <unistd.h>


#if !(JUCE_PLUGINHOST_VST || JUCE_PLUGINHOST_VST3 || JUCE_PLUGINHOST_AU)
#error                                                                         \
    "If you're building the audio plugin host, you probably want to enable VST and/or AU support"
#endif

class PluginScannerSubprocess final : private ChildProcessWorker,
                                      private AsyncUpdater {
public:
  PluginScannerSubprocess() {
    addDefaultFormatsToManager(formatManager);

    watchdogThread = std::thread([this] {
      while (!shouldStopWatchdog.load(std::memory_order_relaxed)) {
        std::unique_lock<std::mutex> lock(watchdogMutex);

        if (!watchdogArmed.load(std::memory_order_acquire)) {
          // Idle: sleep until a scan arms the watchdog
          watchdogCv.wait_for(lock, std::chrono::milliseconds(500), [this] {
            return shouldStopWatchdog.load(std::memory_order_relaxed) ||
                   watchdogArmed.load(std::memory_order_acquire);
          });
          continue;
        }

        auto now = juce::Time::getMillisecondCounter();
        auto remainingMs = static_cast<juce::int32>(
            watchdogDeadline.load(std::memory_order_relaxed) - now);

        if (remainingMs <= 0) {
          // Plugin hung past the scan timeout; exit immediately to avoid a zombie
          std::_Exit(1);
        }

        // Armed: flags are set without the mutex, so cap the wait in case a
        // notification is missed.
        watchdogCv.wait_for(lock,
                            std::chrono::milliseconds(juce::jmin(remainingMs, 100)),
                            [this] {
          return shouldStopWatchdog.load(std::memory_order_relaxed) ||
                 !watchdogArmed.load(std::memory_order_acquire);
        });
      }
    });
  }

  ~PluginScannerSubprocess() override {
    shouldStopWatchdog.store(true, std::memory_order_relaxed);
    watchdogCv.notify_all();
    if (watchdogThread.joinable())
      watchdogThread.join();
  }

  using ChildProcessWorker::initialiseFromCommandLine;

private:
  struct ScopedWatchdogArmer {
    ScopedWatchdogArmer(std::atomic<bool> &armed,
                        std::atomic<juce::uint32> &deadline,
                        std::condition_variable &cv,
                        juce::uint32 timeoutMs = pluginScanTimeoutMs)
        : isArmed(armed), cvRef(cv) {
      deadline.store(juce::Time::getMillisecondCounter() + timeoutMs,
                     std::memory_order_relaxed);
      armed.store(true, std::memory_order_release);
      cvRef.notify_all();
    }

    ~ScopedWatchdogArmer() {
      isArmed.store(false, std::memory_order_release);
      cvRef.notify_all();
    }

    std::atomic<bool> &isArmed;
    std::condition_variable &cvRef;
  };

  void handleMessageFromCoordinator(const MemoryBlock &mb) override {
    if (mb.isEmpty())
      return;

    const std::lock_guard<std::mutex> lock(mutex);

    if (!needsMessageThread(mb)) {
      if (const auto results = doScan(mb); !results.isEmpty()) {
        sendResults(results);
        return;
      }
    }

    pendingBlocks.emplace(mb);
    triggerAsyncUpdate();
  }

  // VST3 modules may touch AppKit as they load, which throws on other threads
  static bool needsMessageThread(const MemoryBlock &block) {
    MemoryInputStream stream{block, false};
    return stream.readString() == VST3PluginFormat::getFormatName();
  }

  void handleConnectionLost() override {
    // Unconditional kernel-level exit so background threads spawned by plugins
    // cannot keep the child process alive
    std::_Exit(0);
  }

  void handleAsyncUpdate() override {
    for (;;) {
      MemoryBlock block;
      {
        const std::lock_guard<std::mutex> lock(mutex);

        if (pendingBlocks.empty())
          return;

        block = pendingBlocks.front();
        pendingBlocks.pop();
      }

      sendResults(doScan(block));
    }
  }

  OwnedArray<PluginDescription> doScan(const MemoryBlock &block) {
    MemoryInputStream stream{block, false};
    const auto formatName = stream.readString();
    const auto identifier = stream.readString();

    const auto matchingFormat = [&]() -> AudioPluginFormat * {
      for (auto *format : formatManager.getFormats())
        if (format->getName() == formatName)
          return format;

      return nullptr;
    }();

    OwnedArray<PluginDescription> results;

    if (matchingFormat != nullptr) {
      ScopedWatchdogArmer armer(watchdogArmed, watchdogDeadline, watchdogCv);

      // An exception left to reach this thread's entry point would end the
      // thread silently, leaving a worker that can't read messages
      try {
        matchingFormat->findAllTypesForFile(results, identifier);
      } catch (...) {
        results.clear();
      }
    }

    return results;
  }

  void sendResults(const OwnedArray<PluginDescription> &results) {
    XmlElement xml("LIST");

    for (const auto &desc : results)
      xml.addChildElement(desc->createXml().release());

    const auto str = xml.toString();
    sendMessageToCoordinator({str.toRawUTF8(), str.getNumBytesAsUTF8()});
  }

  std::mutex mutex;
  std::queue<MemoryBlock> pendingBlocks;
  AudioPluginFormatManager formatManager;

  std::thread watchdogThread;
  std::mutex watchdogMutex;
  std::condition_variable watchdogCv;
  std::atomic<bool> shouldStopWatchdog{false};
  std::atomic<bool> watchdogArmed{false};
  std::atomic<juce::uint32> watchdogDeadline{0};
};

//==============================================================================
// The loaded preset's name, as the editor's title has it, or Untitled for one not saved yet, then
// the master preset's if it sends to the master
static juce::String getPresetName(MainHostWindow &mainWindow) {
  if (mainWindow.graphHolder != nullptr && mainWindow.graphHolder->graph != nullptr)
    if (const auto f = mainWindow.graphHolder->graph->getFile(); f.existsAsFile())
      return mainWindow.withMasterPresetName(f.getFileNameWithoutExtension());

  return mainWindow.withMasterPresetName("Untitled");
}

/*  A menu after Curve's own in the macOS menu bar, titled with the loaded preset's name, so it's
    clear which is loaded with the editor and the panel closed, e.g. with a plug-in window in front.
    It doesn't list the presets, which the menu bar icon and the editor's menu already do: it opens
    them, or the editor.
*/
class PresetMenuBar final : public juce::MenuBarModel {
public:
  PresetMenuBar(MainHostWindow &w, std::function<void()> showPresetsToUse)
      : mainWindow(w), showPresets(std::move(showPresetsToUse)), title(getPresetName(w)) {
    juce::MenuBarModel::setMacMainMenu(this);
  }

  ~PresetMenuBar() override { juce::MenuBarModel::setMacMainMenu(nullptr); }

  // Each change rebuilds the whole menu bar, so only when the name has changed
  void refresh() {
    if (auto name = getPresetName(mainWindow); name != title) {
      title = std::move(name);
      menuItemsChanged();
    }
  }

  juce::StringArray getMenuBarNames() override { return {title}; }

  juce::PopupMenu getMenuForIndex(int, const juce::String &) override {
    juce::PopupMenu menu;
    // What the menu bar icon opens, the panel or its menu, as its shortcut does
    menu.addItem("Show Presets", showPresets);
    menu.addItem("Show Editor", [safeWindow = juce::Component::SafePointer<MainHostWindow>(&mainWindow)] {
      if (auto *w = safeWindow.getComponent())
        w->showWindow();
    });
    return menu;
  }

  void menuItemSelected(int, int) override {}

private:
  MainHostWindow &mainWindow;
  std::function<void()> showPresets;
  juce::String title;
};

//==============================================================================
class PluginHostApp final : public JUCEApplication, private AsyncUpdater {
public:
  PluginHostApp() = default;

  void initialise(const String &commandLine) override {
    // A copy asked to check the microphone permission (see MicrophonePermission): only that
    if (MicrophonePermission::runCheckIfAsked(commandLine))
      std::_Exit(0);

    AppReplacement::remember(); // the app as it is now, to notice a rebuild under it

    auto scannerSubprocess = std::make_unique<PluginScannerSubprocess>();

    if (scannerSubprocess->initialiseFromCommandLine(commandLine, processUID,
                                                     pluginScanHardLimitMs)) {
      storedScannerSubprocess = std::move(scannerSubprocess);
      return;
    }

    // Text that doesn't fit is cut short, with an ellipsis, rather than squashed narrower
    juce::Font::setDefaultMinimumHorizontalScaleFactor (1.0f);

    customLookAndFeel = std::make_unique<CurveLookAndFeel>();
    juce::LookAndFeel::setDefaultLookAndFeel (customLookAndFeel.get());

    // An effect window's help button opens its entry in Curve Help
    Curve::EffectHelp::handler() = [] (const juce::String& anchor) { HelpBookManager::showHelp (anchor); };

    // Opened from its disk image, or from where it was downloaded, Curve offers to move itself
    // to Applications first, before it keeps settings, opens the interface or adds a login item
    // for a copy that won't stay
    if (auto misplaced = ApplicationsFolder::findMisplaced(ApplicationsFolder::getRunningBundlePath())) {
      offerToMoveToApplications(*misplaced);
      return;
    }

    // initialise our settings file..

    PropertiesFile::Options options;
    options.applicationName = "Curve";
    options.filenameSuffix = "settings";
    options.osxLibrarySubFolder = "Preferences";

    appProperties.reset(new ApplicationProperties());
    appProperties->setStorageParameters(options);

    lastShutdownClean = appProperties->getUserSettings()->getBoolValue(
        "lastShutdownClean", true);
    appProperties->getUserSettings()->setValue("lastShutdownClean", false);
    appProperties->getUserSettings()->saveIfNeeded();

    // Before any audio device is opened, so what happens as it is gets logged, if that's turned on
    AudioDiagnostics::getInstance().startFromSettings();

    // How often the interface restarts because of what macOS says of it, not Curve: each is a gap.
    // One for its inputs and one for its outputs can come together, and make a single restart
    AudioIODeviceType::setDeviceChangeObserver ([] (const String& device, const String& what)
    {
        static std::atomic<int> count { 0 };
        const int number = ++count;
        CURVE_AUDIO_LOG ("[DeviceChange] '%s', %s (%d since Curve opened)", device.toRawUTF8(), what.toRawUTF8(), number);
    });

    SystemSleepManager::applyCurrentSetting();
    OutputGuard::enabled.store (appProperties->getUserSettings()->getBoolValue (OutputGuard::settingKey, true));
    VolumeKeyManager::start();

    // create presets folder if it doesn't exist
    auto appDataDir =
        juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
            .getChildFile("Application Support")
            .getChildFile(JUCEApplication::getInstance()->getApplicationName());
    auto presetsDir = appDataDir.getChildFile("Presets");
    if (!appDataDir.exists())
      appDataDir.createDirectory();
    if (!presetsDir.exists())
      presetsDir.createDirectory();

    // Held for the app's life, so recordings being normalized carry on as presets change. Before any
    // recorder can start, recordings left part way to being normalized, e.g. by a crash, are kept
    recordingNormalizer = std::make_unique<SharedResourcePointer<RecordingNormalizer>>();
    AudioRecorderNode::recoverUnfinishedRecordings();

    mainWindow.reset(new MainHostWindow());

    // Show editor window on first launch; hide initially on subsequent launches
    bool isFirstLaunch = false;
    if (auto *settings = getAppProperties().getUserSettings()) {
      if (!settings->getBoolValue("hasRunBefore", false)) {
        isFirstLaunch = true;
        settings->setValue("hasRunBefore", true);
        settings->saveIfNeeded();
      }
    }

    if (isFirstLaunch) {
      juce::MessageManager::callAsync(
          [weakWin =
               juce::Component::SafePointer<MainHostWindow>(mainWindow.get())] {
            if (auto *w = weakWin.getComponent())
              w->showWindow();
          });
    } else {
      mainWindow->hideWindow();
    }

    // initialize app Github updater
    githubUpdater.reset(new GitHubUpdater());
    githubUpdater->onUpdateAvailable =
        [weakWindow =
             juce::Component::SafePointer<MainHostWindow>(mainWindow.get())](
            const juce::String &ver, const juce::String &url) {
          if (auto *w = weakWindow.getComponent())
            w->showUpdateBanner(ver, url);
        };
    githubUpdater->start("tomderham", "curve", options.applicationName);

    // initialize menu bar controller
    trayIcon.reset(new TrayIconController(*mainWindow, *githubUpdater));

    // The loaded preset's name in the macOS menu bar, after Curve's
    presetMenuBar = std::make_unique<PresetMenuBar>(*mainWindow, [this] {
      if (trayIcon != nullptr)
        trayIcon->toggleMenuFromShortcut();
    });
    mainWindow->onTitleChanged = [this] {
      if (presetMenuBar != nullptr)
        presetMenuBar->refresh();
    };

    // optional Dock icon; clicking it brings the plug-in windows to the front, showing them if
    // they're hidden or minimised, and the editor if it's open, or opens the editor if no window is
    DockIconManager::applyCurrentSetting();

    // An alert, such as About Curve, or an Open or Save panel, on the Space being shown
    WindowArrangement::keepPanelsOnActiveSpace();
    DockIconManager::setReopenCallback(
        [weakWin =
             juce::Component::SafePointer<MainHostWindow>(mainWindow.get())] {
          if (auto *w = weakWin.getComponent()) {
            auto *graph = w->graphHolder != nullptr ? w->graphHolder->graph.get() : nullptr;
            const bool hasPluginWindows = graph != nullptr && graph->getNumPluginWindows() > 0;

            if (hasPluginWindows) {
              if (graph->arePluginWindowsHidden() || !graph->getMinimisedPluginWindows().isEmpty())
                graph->showPluginWindows();
              else
                graph->bringPluginWindowsToFront();
            }

            if (w->isVisible() || !hasPluginWindows)
              w->showWindow();
          }
        });

    // and its menu has the menu bar panel's buttons for the editor and the plug-in windows
    DockIconManager::setMenuItems(
        [weakWin =
             juce::Component::SafePointer<MainHostWindow>(mainWindow.get())] {
          std::vector<DockIconManager::MenuItem> items;
          auto *w = weakWin.getComponent();

          if (w == nullptr)
            return items;

          const bool showing = w->isVisible();
          const bool inView = showing && WindowArrangement::isInView(*w);

          items.push_back({!showing ? "Show Editor" : inView ? "Hide Editor" : "Bring Editor to Front",
                           [weakWin] {
                             if (auto *window = weakWin.getComponent()) {
                               if (window->isVisible() && WindowArrangement::isInView(*window))
                                 window->hideWindow();
                               else
                                 window->showWindow();
                             }
                           }});

          auto *graph = w->graphHolder != nullptr ? w->graphHolder->graph.get() : nullptr;

          if (graph != nullptr && graph->getNumPluginWindows() > 0)
            items.push_back({graph->arePluginWindowsHidden() ? "Show Plug-in Windows" : "Hide Plug-in Windows",
                             [weakWin] {
                               if (auto *window = weakWin.getComponent())
                                 if (window->graphHolder != nullptr && window->graphHolder->graph != nullptr)
                                   window->graphHolder->graph->togglePluginWindows();
                             }});

          // A minimised window goes into the Dock icon, with no other way back: each by its name,
          // to restore it on its own
          if (graph != nullptr)
            for (auto minimised : graph->getMinimisedPluginWindows())
              if (minimised != nullptr)
                items.push_back({minimised->getName(), [minimised] {
                                   if (auto *pluginWindow = minimised.getComponent()) {
                                     pluginWindow->setMinimised(false);
                                     WindowArrangement::bringToFront({pluginWindow});
                                   }
                                 }});

          return items;
        });

    mainWindow->onShowAppMenu = [this](juce::Component *target) {
      if (mainWindow != nullptr && githubUpdater != nullptr) {
        auto menu = TrayIconController::buildAppMenu(*mainWindow,
                                                     *githubUpdater, false, nullptr,
                                                     [this] {
                                                       if (trayIcon != nullptr)
                                                         trayIcon->showPreferences();
                                                     });
        juce::PopupMenu::Options menuOptions;
        if (target != nullptr) {
          menuOptions = menuOptions.withTargetComponent(target);
        } else {
          auto mousePos = juce::Desktop::getInstance().getMousePosition();
          menuOptions = menuOptions.withTargetScreenArea(
              juce::Rectangle<int>(mousePos.x, mousePos.y, 1, 1));
        }

        menu.showMenuAsync(menuOptions);
      }
    };

    // initialize audio resilience manager
    auto &deviceManager = mainWindow->getDeviceManager();
    const auto anyNode = [](const std::function<bool(juce::AudioProcessor &)> &matches) {
      if (auto *app = dynamic_cast<PluginHostApp *>(
              juce::JUCEApplication::getInstance()))
        if (app->mainWindow != nullptr && app->mainWindow->graphHolder != nullptr)
          for (auto *pluginGraph : {app->mainWindow->graphHolder->graph.get(),
                                    app->mainWindow->graphHolder->masterGraph.get()})
            if (pluginGraph != nullptr)
              for (auto *node : pluginGraph->graph.getNodes())
                if (matches(*node->getProcessor()))
                  return true;
      return false;
    };

    // Whether the input is opened (see AudioInputNeed)
    AudioResilienceManager::InputUse inputUse;
    inputUse.isUsed = [] {
      if (auto *app = dynamic_cast<PluginHostApp *>(
              juce::JUCEApplication::getInstance()))
        if (app->mainWindow != nullptr && app->mainWindow->graphHolder != nullptr) {
          auto &holder = *app->mainWindow->graphHolder;
          if (holder.graph == nullptr)
            return false;
          return holder.graph->usesAudioInput() ||
                 (holder.masterGraph != nullptr && holder.graph->sendsToMaster() &&
                  holder.masterGraph->usesAudioInput());
        }
      return false;
    };
    inputUse.isRecording = [anyNode] {
      return anyNode([](juce::AudioProcessor &p) {
        auto *recorder = dynamic_cast<AudioRecorderNode *>(&p);
        return recorder != nullptr && recorder->isRecording();
      });
    };
    inputUse.isPlaying = [anyNode] {
      if (auto *app = dynamic_cast<PluginHostApp *>(
              juce::JUCEApplication::getInstance()))
        if (app->mainWindow != nullptr && app->mainWindow->graphHolder != nullptr &&
            app->mainWindow->graphHolder->graph != nullptr &&
            app->mainWindow->graphHolder->graph->getTransport().isPlaying())
          return true;

      return anyNode([](juce::AudioProcessor &p) {
        if (auto *looper = dynamic_cast<LooperNode *>(&p))
          return looper->getState() != LooperNode::State::empty &&
                 looper->getState() != LooperNode::State::stopped;
        if (auto *player = dynamic_cast<PlayerNode *>(&p))
          return player->isPlaying();
        if (auto *harmony = dynamic_cast<HarmonyIdeasNode *>(&p))
          return harmony->isPlaying();
        auto *loops = dynamic_cast<LoopPlayerNode *>(&p);
        return loops != nullptr && loops->isActive();
      });
    };
    inputUse.holdOutput = [](bool shouldHold) {
      if (auto *app = dynamic_cast<PluginHostApp *>(
              juce::JUCEApplication::getInstance()))
        if (app->mainWindow != nullptr && app->mainWindow->graphHolder != nullptr) {
          if (shouldHold)
            app->mainWindow->graphHolder->fadeOutForRestart();
          else
            app->mainWindow->graphHolder->fadeInOutput();
        }
    };

    resilienceManager.reset(new AudioResilienceManager(deviceManager, [] {
      if (auto *app = dynamic_cast<PluginHostApp *>(
              juce::JUCEApplication::getInstance())) {
        if (app->mainWindow != nullptr &&
            app->mainWindow->graphHolder != nullptr) {
          app->mainWindow->graphHolder->propagateDeviceSettingsToNodes();
        }
      }
    }, std::move(inputUse)));

    resilienceManager->onEverySecond = [] {
      if (auto *app = dynamic_cast<PluginHostApp *>(
              juce::JUCEApplication::getInstance()))
        if (app->mainWindow != nullptr && app->mainWindow->graphHolder != nullptr)
          app->mainWindow->graphHolder->updateOverloadWatch();
    };

    idleReleaseController.reset(new IdleReleaseController(deviceManager, [] {
      // Never release the interface mid-recording, or while the transport plays, which may be
      // driving a host-synced plug-in through a quiet passage
      if (auto *app = dynamic_cast<PluginHostApp *>(
              juce::JUCEApplication::getInstance()))
        if (app->mainWindow != nullptr && app->mainWindow->graphHolder != nullptr &&
            app->mainWindow->graphHolder->graph != nullptr) {
          if (app->mainWindow->graphHolder->graph->getTransport().isPlaying())
            return true;

          for (auto *pluginGraph : {app->mainWindow->graphHolder->graph.get(),
                                    app->mainWindow->graphHolder->masterGraph.get()})
            if (pluginGraph != nullptr)
              for (auto *node : pluginGraph->graph.getNodes())
                if (auto *recorder = dynamic_cast<AudioRecorderNode *>(node->getProcessor()))
                  if (recorder->isRecording())
                    return true;
        }
      return false;
    }, [] {
      // Whether the preset routes the Audio Input node to anything
      using IONode = juce::AudioProcessorGraph::AudioGraphIOProcessor;
      if (auto *app = dynamic_cast<PluginHostApp *>(
              juce::JUCEApplication::getInstance()))
        if (app->mainWindow != nullptr && app->mainWindow->graphHolder != nullptr &&
            app->mainWindow->graphHolder->graph != nullptr) {
          auto &graph = app->mainWindow->graphHolder->graph->graph;
          for (auto &connection : graph.getConnections())
            if (auto *node = graph.getNodeForId(connection.source.nodeID))
              if (auto *io = dynamic_cast<IONode *>(node->getProcessor()))
                if (io->getType() == IONode::audioInputNode)
                  return true;
        }
      return false;
    }, [](bool shouldHold) {
      if (auto *app = dynamic_cast<PluginHostApp *>(
              juce::JUCEApplication::getInstance()))
        if (app->mainWindow != nullptr && app->mainWindow->graphHolder != nullptr) {
          if (shouldHold)
            app->mainWindow->graphHolder->holdOutputUntilFadeIn();
          else
            app->mainWindow->graphHolder->fadeInOutput();
        }
    }));

    // A node starting sound by itself (a Player's Play, say) takes back an interface released while idle
    Curve::AudioWake::handler() = [] {
      if (auto *idle = ::getIdleReleaseController())
        idle->resumeIfReleased();
    };

    commandManager.registerAllCommandsForTarget(mainWindow.get());

    // Defer plugin loading to an async update so instantiation happens once the
    // application event loop is fully initialized.
    triggerAsyncUpdate();
  }

  void handleAsyncUpdate() override {
    File fileToOpen;

    for (int i = 0; i < getCommandLineParameterArray().size(); ++i) {
      fileToOpen = File::getCurrentWorkingDirectory().getChildFile(
          getCommandLineParameterArray()[i]);

      if (fileToOpen.existsAsFile())
        break;
    }

    const bool isOpeningRequestedFile = fileToOpen.existsAsFile();

    if (!fileToOpen.existsAsFile()) {
      RecentlyOpenedFilesList recentFiles;
      recentFiles.restoreFromString(
          getAppProperties().getUserSettings()->getValue(
              "recentFilterGraphFiles"));

      if (recentFiles.getNumFiles() > 0)
        fileToOpen = recentFiles.getFile(0);
    }

    // Following macOS with "Also load at launch": the default preset of the interface macOS is
    // using replaces the preset used last (but not a preset Curve was asked to open)
    bool isOpeningInterfaceDefault = false;

    if (!isOpeningRequestedFile && AudioResilienceManager::isFollowingSystemOutput() &&
        DefaultPresets::shouldLoadAtLaunch()) {
      juce::String deviceName;
      if (auto *device = mainWindow->getDeviceManager().getCurrentAudioDevice())
        deviceName = device->getName();
      else
        deviceName = AudioResilienceManager::getFollowedOutputDeviceName();

      auto defaultPreset = DefaultPresets::getPresetFile(
          DefaultPresets::getPresetFileName(getMacOSOutputDeviceUID(deviceName)));
      if (defaultPreset.existsAsFile()) {
        fileToOpen = defaultPreset;
        isOpeningInterfaceDefault = true;
      }
    }

    // Unsaved changes kept when Curve last quit, or saved in case it crashed (see SessionRecovery)
    std::shared_ptr<SessionRecovery::Kept> kept = SessionRecovery::read();

    SessionRecoveryCore::Launch launch;
    launch.keepOnQuit = SessionRecovery::isKeepOnQuitEnabled();
    launch.saveForCrashes = SessionRecovery::isSaveForCrashesEnabled();
    launch.hasKeptChanges = kept != nullptr && kept->graph != nullptr;
    launch.hasKeptMasterChanges = kept != nullptr && kept->master != nullptr;
    launch.lastShutdownClean = lastShutdownClean && !SessionRecovery::wasLeftUnanswered();
    launch.isOpeningRequestedFile = isOpeningRequestedFile;
    launch.isOpeningInterfaceDefault = isOpeningInterfaceDefault;

    juce::String deviceName;
    if (auto *device = mainWindow->getDeviceManager().getCurrentAudioDevice())
      deviceName = device->getName();
    else if (AudioResilienceManager::isFollowingSystemOutput())
      deviceName = AudioResilienceManager::getFollowedOutputDeviceName();

    if (launch.hasKeptChanges) {
      launch.keptForPresetToOpen = kept->preset == fileToOpen;
      launch.onSameInterface = kept->deviceUID.isNotEmpty() && deviceName.isNotEmpty() &&
                               kept->deviceUID == getMacOSOutputDeviceUID(deviceName);
      launch.presetChangedSince = kept->presetChangedSince();
    }

    if (launch.hasKeptMasterChanges)
      launch.masterPresetChangedSince = kept->masterPresetChangedSince();

    using Action = SessionRecoveryCore::Action;
    const auto decision = SessionRecoveryCore::decide(launch);

    // The master's changes, unless they're asked about: restored first, so the preset finds the
    // master loaded with them, or discarded
    if (launch.hasKeptMasterChanges && decision.masterAction != Action::ask) {
      if (decision.masterAction == Action::restore)
        mainWindow->restoreUnsavedMasterChanges(*kept->master, kept->masterPreset);
      else
        SessionRecovery::discard(SessionRecovery::Part::master);
    }

    if (decision.action == Action::ask || decision.masterAction == Action::ask) {
      // Only the master's asked about, Curve having shut down cleanly: the preset as decided first.
      // After a crash, the dialog asks about the preset too
      if (decision.action != Action::ask && launch.lastShutdownClean) {
        if (decision.action == Action::restore) {
          mainWindow->restoreUnsavedChanges(*kept->graph, kept->preset);
        } else {
          if (launch.hasKeptChanges)
            SessionRecovery::discard(SessionRecovery::Part::preset);
          openAsBefore(fileToOpen);
        }
      }

      askAboutKeptChanges(kept, fileToOpen, decision, deviceName);
    } else if (decision.action == Action::restore) {
      mainWindow->restoreUnsavedChanges(*kept->graph, kept->preset);
      startSessionRecovery();
    } else {
      if (launch.hasKeptChanges)
        SessionRecovery::discard(SessionRecovery::Part::preset);
      if (SessionRecovery::wasLeftUnanswered())
        SessionRecovery::setAsking(false);

      openAsBefore(fileToOpen);
      startSessionRecovery();
    }

    maybeShowLoginItemFirstRunPrompt();
  }

  void startSessionRecovery() {
    if (mainWindow != nullptr)
      if (auto *recovery = mainWindow->getSessionRecovery())
        recovery->start();
  }

  // Changes kept from before, to the preset or the master or both, and a reason not to restore
  // them without asking. After a crash, whether to open the preset at all is asked too
  void askAboutKeptChanges(std::shared_ptr<SessionRecovery::Kept> kept, const File &fileToOpen,
                           SessionRecoveryCore::Decision decision, const juce::String &deviceName) {
    using Reason = SessionRecoveryCore::Reason;
    using Action = SessionRecoveryCore::Action;

    const bool askPreset = decision.action == Action::ask;
    const bool askMaster = decision.masterAction == Action::ask;
    const bool crashed = decision.reason == Reason::didntShutDownCleanly ||
                         decision.masterReason == Reason::didntShutDownCleanly;

    // The preset is in question after a crash even with no changes kept to it: it may be what
    // crashed Curve
    const bool aboutPreset = askPreset || crashed;

    const auto quoted = [](const File &f) {
      return juce::String("\"") + f.getFileNameWithoutExtension() +
             juce::String("\"");
    };

    juce::StringArray keptFor;
    if (askPreset)
      keptFor.add(kept->describePreset());
    if (askMaster)
      keptFor.add(kept->describeMasterPreset());

    juce::String message = "Curve kept the changes to " + keptFor.joinIntoString(" and ") +
                           " that weren't saved, as they were at " +
                           kept->keptAt.toString(true, true, false) + ".";

    if (crashed) {
      message << "\n\nIt looks like Curve didn't shut down cleanly last time. If a plug-in's "
                 "settings caused that, restoring them could cause it again.";
    } else {
      switch (askPreset ? decision.reason : Reason::none) {
      case Reason::requestedFile:
        message << "\n\nCurve was asked to open " << quoted(fileToOpen) << ".";
        break;
      case Reason::interfaceDefault:
        message << "\n\n" << quoted(fileToOpen) << " is the default preset for "
                << (deviceName.isNotEmpty() ? deviceName : juce::String("the interface"))
                << ", the interface in use now.";
        break;
      case Reason::presetChanged:
        message << "\n\nThe preset has been changed since. Restoring them doesn't change its file "
                   "unless you save.";
        break;
      case Reason::none:
      case Reason::didntShutDownCleanly:
      case Reason::masterPresetChanged:
        break;
      }

      if (askMaster && decision.masterReason == Reason::masterPresetChanged)
        message << "\n\nThe master preset has been changed since. Restoring them doesn't change "
                   "its file unless you save.";
    }

    // Not restoring them: the preset to open instead, or the master as saved
    const bool canOpen = aboutPreset && fileToOpen.existsAsFile();
    const bool masterSaved = askMaster && kept->masterPreset.existsAsFile();
    const juce::String openText =
        canOpen ? (askPreset && kept->preset == fileToOpen ? juce::String("Open Saved Preset")
                                                           : "Open " + quoted(fileToOpen))
        : (masterSaved && !askPreset) ? juce::String("Open Saved Master Preset")
                                      : juce::String("Discard Changes");

    // Not opening anything, as before, in case the preset itself is what crashed it
    const bool offerNothing = crashed && canOpen;
    const auto icon = crashed ? juce::MessageBoxIconType::WarningIcon
                              : juce::MessageBoxIconType::QuestionIcon;

    auto options = offerNothing
                       ? juce::MessageBoxOptions::makeOptionsYesNoCancel(
                             icon, "Restore Unsaved Changes?", message, "Restore Changes",
                             openText, "Don't Open a Preset")
                       : juce::MessageBoxOptions::makeOptionsOkCancel(
                             icon, "Restore Unsaved Changes?", message, "Restore Changes", openText);

    SessionRecovery::setAsking(true);
    askingAfterCrash = crashed;

    // Curve stays in the background after launch, which would leave this modal box behind other
    // apps' windows, where Curve seems stuck until it's found and answered
    juce::Process::makeForegroundProcess();

    // Plain button indices: Restore, Open (or Discard), Don't Open
    juce::NativeMessageBox::showAsync(options, [this, kept, fileToOpen, askPreset, askMaster,
                                                canOpen](int button) {
      // Closed by Curve quitting, e.g. at logout, which macOS reports as the first button: not
      // an answer, so it's asked again next time, as shutdown() leaves it
      if (juce::MessageManager::getInstance()->hasStopMessageBeenSent())
        return;

      SessionRecovery::setAsking(false);
      askingAfterCrash = false;

      if (mainWindow == nullptr)
        return;

      if (button == 0) {
        // The master first, so the preset finds it loaded with them
        if (askMaster)
          mainWindow->restoreUnsavedMasterChanges(*kept->master, kept->masterPreset);

        if (askPreset)
          mainWindow->restoreUnsavedChanges(*kept->graph, kept->preset);
        else if (canOpen) // after a crash, with only the master's changes kept: the preset as before
          mainWindow->loadPreset(fileToOpen);
      } else {
        if (askPreset)
          SessionRecovery::discard(SessionRecovery::Part::preset);
        if (askMaster)
          SessionRecovery::discard(SessionRecovery::Part::master);

        if (button == 1 && canOpen)
          mainWindow->loadPreset(fileToOpen);
      }

      startSessionRecovery();
    });
  }

  void offerToMoveToApplications(const ApplicationsFolder::Misplaced &misplaced) {
    const juce::String message =
        misplaced.diskImageVolume.empty()
            ? "Curve needs to be in your Applications folder to open at login and show Curve "
              "Help. Move it there now?"
            : "Curve is running from its disk image, and stops working once the disk image is "
              "ejected. Move it to your Applications folder now?";

    auto options = juce::MessageBoxOptions::makeOptionsOkCancel(
        juce::MessageBoxIconType::QuestionIcon, "Move Curve to Applications?", message,
        "Move to Applications", "Quit");

    // As for the recovery box: Curve stays in the background, which would leave this behind
    // other apps' windows
    juce::Process::makeForegroundProcess();

    juce::NativeMessageBox::showAsync(options, [misplaced](int button) {
      if (button != 0 || juce::MessageManager::getInstance()->hasStopMessageBeenSent()) {
        JUCEApplicationBase::quit();
        return;
      }

      std::string error;
      const auto installed = ApplicationsFolder::install(misplaced, "/Applications", error);

      if (installed.empty()) {
        // Shown where it is, with Applications beside it, to drag across by hand
        juce::File(misplaced.bundlePath).revealToUser();
        juce::File("/Applications").startAsProcess();

        juce::NativeMessageBox::showAsync(
            juce::MessageBoxOptions()
                .withIconType(juce::MessageBoxIconType::WarningIcon)
                .withTitle("Curve Couldn't Be Moved")
                .withMessage("Drag Curve to your Applications folder in Finder, then open it "
                             "from there.\n\n" + juce::String(error))
                .withButton("Quit"),
            [](int) { JUCEApplicationBase::quit(); });
        return;
      }

      // Opened once this copy has quit, as only one Curve runs at a time
      if (!ApplicationsFolder::openOnceQuit((int) getpid(), installed, misplaced.diskImageVolume)) {
        // It's installed, but can't be opened from here: shown, to open by hand
        juce::File(installed).revealToUser();

        juce::NativeMessageBox::showAsync(
            juce::MessageBoxOptions()
                .withIconType(juce::MessageBoxIconType::InfoIcon)
                .withTitle("Curve Is in Applications")
                .withMessage("Curve couldn't reopen itself. Open it from your Applications folder.")
                .withButton("Quit"),
            [](int) { JUCEApplicationBase::quit(); });
        return;
      }

      JUCEApplicationBase::quit();
    });
  }

  // As Curve opened before it could keep unsaved changes
  void openAsBefore(const File &fileToOpen) {
    if (fileToOpen.existsAsFile()) {
      if (!lastShutdownClean) {
        // Presets from MIDI, the panel or the interface's default wait meanwhile, as the answer
        // decides whether this one loads
        SessionRecovery::setShowingStartupAlert(true);
        askingAfterCrash = true; // Quit meanwhile, it still didn't shut down cleanly

        juce::Process::makeForegroundProcess(); // as for the recovery box: not hidden behind other apps
        juce::NativeMessageBox::showOkCancelBox(
            juce::MessageBoxIconType::WarningIcon, "Curve Startup Recovery",
            "It looks like Curve didn't shut down cleanly last time. Would you "
            "like to load your last active preset (" +
                fileToOpen.getFileNameWithoutExtension() + ") anyway?",
            nullptr,
            juce::ModalCallbackFunction::create([this, fileToOpen](int result) {
              // Closed by Curve quitting, not answered (see above)
              if (juce::MessageManager::getInstance()->hasStopMessageBeenSent())
                return;

              SessionRecovery::setShowingStartupAlert(false);
              askingAfterCrash = false;

              if (result == 1 && mainWindow != nullptr) // OK / Load
              {
                mainWindow->loadPreset(fileToOpen);
              }
            }));
      } else {
        mainWindow->loadPreset(fileToOpen);
      }
    }
  }

  void maybeShowLoginItemFirstRunPrompt() {
    auto *settings = getAppProperties().getUserSettings();
    if (settings == nullptr)
      return;

    if (settings->getBoolValue("hasPromptedLoginItem", false)) {
      // macOS is the source of truth: notRegistered is what we see after the
      // user removes Curve from Login Items, so never re-register silently.
      if (settings->getBoolValue("openAtLogin", false) &&
          LoginItemManager::getStatus() ==
              LoginItemManager::Status::notRegistered) {
        settings->setValue("openAtLogin", false);
        settings->saveIfNeeded();
      }

      return;
    }

    askAboutLoginItemWhenFree();
  }

  // After a moment, and once nothing else is asking, e.g. the startup-recovery dialog above or
  // Audio Settings, so it doesn't stack on another dialog
  static void askAboutLoginItemWhenFree() {
    juce::Timer::callAfterDelay(1500, [] {
      auto *userSettings = getUserSettings();
      if (userSettings == nullptr ||
          userSettings->getBoolValue("hasPromptedLoginItem", false))
        return;

      if (isPresetLoadBlocked()) {
        askAboutLoginItemWhenFree();
        return;
      }

      juce::Process::makeForegroundProcess(); // as for the recovery box: not hidden behind other apps

      // Turning it on shows in Preferences: nothing more to say once it's done. If macOS doesn't
      // allow it, attemptToEnableLoginItem() says so
      auto options = juce::MessageBoxOptions::makeOptionsOkCancel(
          juce::MessageBoxIconType::QuestionIcon, "Open Curve at Login?",
          "Curve can open automatically each time you log in, so your audio goes through it "
          "from the start. You can change this later in Preferences..., on the General tab.",
          "Open at Login", "Not Now");

      juce::NativeMessageBox::showAsync(options, [](int result) {
        auto *s = getUserSettings();
        if (s == nullptr)
          return;

        if (result == 0) // Open at Login: showAsync() numbers the buttons from 0, in order
          attemptToEnableLoginItem();

        s->setValue("hasPromptedLoginItem", true);
        s->saveIfNeeded();
      });
    });
  }

  void shutdown() override {
    if (mainWindow != nullptr)
      mainWindow->onTitleChanged = nullptr;
    presetMenuBar = nullptr;
    trayIcon = nullptr;
    VolumeKeyManager::stop();
    Curve::AudioWake::handler() = nullptr;
    idleReleaseController = nullptr;
    resilienceManager = nullptr;
    githubUpdater = nullptr;
    mainWindow = nullptr;

    // Once the recorders are gone: waits a few seconds for a recording being normalized, and lists
    // what was saved while the settings are still there
    recordingNormalizer = nullptr;

    // Only once the plug-ins and the audio are gone, so a crash while they're torn down, or while a
    // plug-in saves its state as Curve quits, isn't taken for a clean shutdown next time. Scanner
    // subprocesses exit early without initializing appProperties
    if (appProperties != nullptr) {
      AudioDiagnostics::getInstance().shutdown();

      // Quit while asking about changes kept from before: they're kept, and asked about again next
      // time for the reason they were, not as if Curve had crashed. If it was asking because Curve
      // had crashed, that's still so, so the next launch warns again rather than restoring them
      if (SessionRecovery::wasLeftUnanswered())
        SessionRecovery::setAsking(false);

      appProperties->getUserSettings()->setValue("lastShutdownClean", !askingAfterCrash);
      appProperties->getUserSettings()->saveIfNeeded();
    }

    appProperties = nullptr;
    juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
    customLookAndFeel = nullptr;
  }

  void suspended() override {}

  void systemRequestedQuit() override {
    if (mainWindow != nullptr)
      mainWindow->askToStopNamCapture([this] {
        if (mainWindow != nullptr)
          mainWindow->tryToQuitApplication();
      });
    else
      JUCEApplicationBase::quit();
  }


  const String getApplicationName() override {
    return ProjectInfo::projectName;
  }
  const String getApplicationVersion() override {
    return ProjectInfo::versionString;
  }
  bool moreThanOneInstanceAllowed() override {
    return getCommandLineParameters().contains(processUID) ||
           getCommandLineParameters().contains(MicrophonePermission::checkArgument);
  }

  ApplicationCommandManager commandManager;
  std::unique_ptr<ApplicationProperties> appProperties;

  // See loadDefaultPresetForOutputDevice() in DefaultPresets.h
  void loadDefaultPresetFor(const juce::String &deviceName) {
    if (mainWindow == nullptr || !AudioResilienceManager::isFollowingSystemOutput())
      return;

    // Not under an open dialog or menu: a Save Preset window or prompt may be about to save
    // scenes planned for the loaded preset. Load once it's closed, unless a later switch
    // has replaced this one.
    const auto request = ++defaultPresetRequest;
    if (isPresetLoadBlocked()) {
      waitToLoadDefaultPreset(deviceName, request);
      return;
    }

    auto presetFileName =
        DefaultPresets::getPresetFileName(getMacOSOutputDeviceUID(deviceName));
    if (presetFileName.isEmpty())
      return; // no default: keep the loaded preset

    auto showStatus = [this](const juce::String &message) {
      if (mainWindow->graphHolder != nullptr)
        mainWindow->graphHolder->showStatusMessage(message, 5000);
    };

    auto file = DefaultPresets::getPresetFile(presetFileName);
    if (!file.existsAsFile()) {
      showStatus("The default preset for " + deviceName + ", " +
                 juce::File(presetFileName).getFileNameWithoutExtension() +
                 ", wasn't found, so the current preset is still loaded.");
      return;
    }

    // Loaded as if picked from the preset menu, which doesn't ask about unsaved changes either:
    // the changed flag isn't reliable enough to guard with (a device switch sets it, and changes
    // made inside a plug-in don't)
    if (mainWindow->graphHolder != nullptr &&
        mainWindow->graphHolder->graph != nullptr &&
        mainWindow->graphHolder->graph->getFile() == file)
      return;

    mainWindow->loadPreset(file);
    showStatus("Loaded " + file.getFileNameWithoutExtension() +
               ", the default preset for " + deviceName + ".");
  }

  // A dialog or menu is open, or the native prompt about unsaved changes kept from before, which
  // JUCE doesn't count as modal: a preset loaded under it would be replaced by what it restores
  static bool isPresetLoadBlocked() {
    return juce::Component::getNumCurrentlyModalComponents() > 0 || SessionRecovery::isAsking();
  }

  void waitToLoadDefaultPreset(const juce::String &deviceName, juce::uint32 request) {
    juce::Timer::callAfterDelay(300, [this, deviceName, request] {
      if (request != defaultPresetRequest)
        return; // a later switch replaced it

      if (isPresetLoadBlocked()) {
        waitToLoadDefaultPreset(deviceName, request);
        return;
      }

      // Still on that interface?
      if (mainWindow != nullptr)
        if (auto *device = mainWindow->getDeviceManager().getCurrentAudioDevice())
          if (device->getName() == deviceName)
            loadDefaultPresetFor(deviceName);
    });
  }

  juce::uint32 defaultPresetRequest = 0;

  AudioResilienceManager *getResilienceManager() const {
    return resilienceManager.get();
  }

  IdleReleaseController *getIdleReleaseController() const {
    return idleReleaseController.get();
  }

  MainHostWindow *getMainWindow() const { return mainWindow.get(); }

  GraphDocumentComponent *getGraphHolder() const {
    return mainWindow != nullptr ? mainWindow->graphHolder.get() : nullptr;
  }

private:
  std::unique_ptr<MainHostWindow> mainWindow;
  std::unique_ptr<CurveLookAndFeel> customLookAndFeel;
  std::unique_ptr<PluginScannerSubprocess> storedScannerSubprocess;
  std::unique_ptr<GitHubUpdater> githubUpdater;
  std::unique_ptr<AudioResilienceManager> resilienceManager;
  std::unique_ptr<IdleReleaseController> idleReleaseController;
  std::unique_ptr<TrayIconController> trayIcon;
  std::unique_ptr<PresetMenuBar> presetMenuBar;
  std::unique_ptr<SharedResourcePointer<RecordingNormalizer>> recordingNormalizer;
  bool lastShutdownClean = true;
  bool askingAfterCrash = false; // the restore prompt is open because Curve didn't shut down cleanly
};

static PluginHostApp &getApp() {
  return *dynamic_cast<PluginHostApp *>(JUCEApplication::getInstance());
}

ApplicationProperties &getAppProperties() { return *getApp().appProperties; }
PropertiesFile *getUserSettings() {
  if (auto *app = dynamic_cast<PluginHostApp *>(JUCEApplication::getInstance()))
    if (app->appProperties != nullptr)
      return app->appProperties->getUserSettings();
  return nullptr;
}
ApplicationCommandManager &getCommandManager() {
  return getApp().commandManager;
}

AudioResilienceManager *getResilienceManager() {
  if (auto *app = dynamic_cast<PluginHostApp *>(JUCEApplication::getInstance()))
    return app->getResilienceManager();
  return nullptr;
}

void loadDefaultPresetForOutputDevice(const juce::String &juceDeviceName) {
  if (auto *app = dynamic_cast<PluginHostApp *>(JUCEApplication::getInstance()))
    app->loadDefaultPresetFor(juceDeviceName);
}

IdleReleaseController *getIdleReleaseController() {
  if (auto *app = dynamic_cast<PluginHostApp *>(JUCEApplication::getInstance()))
    return app->getIdleReleaseController();
  return nullptr;
}

// The loaded preset's graph and MIDI engine, for Curve's own plug-ins that control them, e.g. the
// Transport tool. Message thread only
PluginGraph *getCurrentPluginGraph();
MidiControlEngine *getCurrentMidiEngine();

PluginGraph *getCurrentPluginGraph() {
  if (auto *app = dynamic_cast<PluginHostApp *>(JUCEApplication::getInstance()))
    if (auto *holder = app->getGraphHolder())
      return holder->graph.get();
  return nullptr;
}

MidiControlEngine *getCurrentMidiEngine() {
  if (auto *app = dynamic_cast<PluginHostApp *>(JUCEApplication::getInstance()))
    if (auto *holder = app->getGraphHolder())
      return holder->midiEngine.get();
  return nullptr;
}

// The loaded preset's name, and the master preset's, for Curve's own plug-ins that show which is
// loaded, e.g. the Transport tool. Message thread only
juce::String getCurrentPresetName();

juce::String getCurrentPresetName() {
  if (auto *app = dynamic_cast<PluginHostApp *>(JUCEApplication::getInstance()))
    if (auto *w = app->getMainWindow())
      return getPresetName(*w);
  return {};
}

// How long after the preset plays something it's heard, for windows that show the beat, e.g. the
// Transport tool's. Message thread only
double getPlaybackDelaySeconds();

double getPlaybackDelaySeconds() {
  if (auto *app = dynamic_cast<PluginHostApp *>(JUCEApplication::getInstance()))
    if (auto *holder = app->getGraphHolder())
      return holder->getPlaybackDelaySeconds();
  return 0.0;
}

// Application entry point
JUCE_CREATE_APPLICATION_DEFINE(PluginHostApp)

int main(int argc, char *argv[]) {
  juce::JUCEApplicationBase::createInstance = &juce_CreateApplication;
  return juce::JUCEApplicationBase::main(argc, (const char **)argv);
}
