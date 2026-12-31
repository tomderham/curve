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

// Draws the guide's pictures from Curve's own windows, with demo presets it makes: the menu bar
// panel, the editor and the Save Preset window. Nothing is shown on screen, and no audio device is
// opened. Run it with run.sh, which gives it a home folder of its own, so it never sees the presets
// and settings of the Curve you use.

// Before JUCE, with macOS's old names that JUCE has too out of the way
#define Point CarbonPoint
#define Component CarbonComponent
#import <Cocoa/Cocoa.h>
#import <Carbon/Carbon.h>
#undef Point
#undef Component

#include <JuceHeader.h>
#include "UI/MainHostWindow.h"
#include "UI/PresetSaveDialog.h"
#include "UI/CurveColours.h"
#include "UI/CurveLookAndFeel.h"
#include "UI/AudioResilienceManager.h"
#include "UI/IdleReleaseController.h"
#include "UI/DockIconManager.h"
#include "UI/WindowArrangement.h"
#include "Plugins/InternalPlugins.h"
#include "Plugins/MasterNodes.h"
#include "Plugins/SceneSync.h"
#include "Plugins/EffectHelp.h"
#include "Plugins/EffectPresets.h"
#include "Plugins/ScalingEditor.h"
#include "Plugins/LooperNode.h"
#include <map>
#include <set>
#include <memory>
#include <optional>

// Built into this file in place of the app's own copy, to draw the panel without opening it
#define private public
#include "UI/MenuBarPanel.mm"
#undef private

using namespace juce;

//==============================================================================
/** An audio interface that isn't there, for the windows to name. It renders in silence. */
struct DemoDevice final : public AudioIODevice, private HighResolutionTimer
{
    DemoDevice() : AudioIODevice ("Audio Interface", "Demo") {}
    ~DemoDevice() override { close(); }

    StringArray getOutputChannelNames() override       { return { "Output 1", "Output 2" }; }
    StringArray getInputChannelNames() override        { return { "Input 1", "Input 2" }; }
    Array<double> getAvailableSampleRates() override   { return { 48000.0 }; }
    Array<int> getAvailableBufferSizes() override      { return { 128 }; }
    int getDefaultBufferSize() override                { return 128; }

    String open (const BigInteger& ins, const BigInteger& outs, double, int) override
    {
        inputs = ins;
        outputs = outs;
        opened = true;
        return {};
    }

    void close() override                              { stop(); opened = false; }
    bool isOpen() override                             { return opened; }

    void start (AudioIODeviceCallback* c) override
    {
        stop();
        callback = c;

        if (callback != nullptr)
        {
            callback->audioDeviceAboutToStart (this);
            startTimer (3);
        }
    }

    void stop() override
    {
        stopTimer();

        if (auto* c = std::exchange (callback, nullptr))
            c->audioDeviceStopped();
    }

    bool isPlaying() override                          { return callback != nullptr; }
    String getLastError() override                     { return {}; }
    int getCurrentBufferSizeSamples() override         { return 128; }
    double getCurrentSampleRate() override             { return 48000.0; }
    int getCurrentBitDepth() override                  { return 24; }
    BigInteger getActiveOutputChannels() const override { return outputs; }
    BigInteger getActiveInputChannels() const override  { return inputs; }
    int getOutputLatencyInSamples() override           { return 0; }
    int getInputLatencyInSamples() override            { return 0; }

    void hiResTimerCallback() override
    {
        in.clear();
        out.clear();

        if (callback != nullptr)
            callback->audioDeviceIOCallbackWithContext (in.getArrayOfReadPointers(), inputs.countNumberOfSetBits(),
                                                        out.getArrayOfWritePointers(), outputs.countNumberOfSetBits(), 128, {});
    }

    AudioIODeviceCallback* callback = nullptr;
    AudioBuffer<float> in { 2, 128 }, out { 2, 128 };
    BigInteger inputs, outputs;
    bool opened = false;
};

struct DemoDeviceType final : public AudioIODeviceType
{
    DemoDeviceType() : AudioIODeviceType ("Demo") {}
    void scanForDevices() override                                   {}
    StringArray getDeviceNames (bool) const override                 { return { "Audio Interface" }; }
    int getDefaultDeviceIndex (bool) const override                  { return 0; }
    int getIndexOfDevice (AudioIODevice* d, bool) const override     { return d != nullptr ? 0 : -1; }
    bool hasSeparateInputsAndOutputs() const override                { return false; }
    AudioIODevice* createDevice (const String&, const String&) override { return new DemoDevice(); }
};

//==============================================================================
// Demo presets, written as files for Curve to load

struct DemoNode { String plugin, name; float x, y; bool bypassed = false; };

static std::unique_ptr<XmlElement> makePreset (const std::vector<DemoNode>& nodes, const String& sceneGroup = {})
{
    InternalPluginFormat format;
    const auto types = format.getAllTypes();
    auto xml = std::make_unique<XmlElement> ("FILTERGRAPH");

    if (sceneGroup.isNotEmpty())
        xml->setAttribute (Curve::Scenes::groupAttribute, sceneGroup);

    int uid = 0;

    for (const auto& n : nodes)
    {
        auto* e = xml->createNewChildElement ("FILTER");
        e->setAttribute ("uid", ++uid);
        e->setAttribute ("x", n.x);
        e->setAttribute ("y", n.y);

        if (n.name.isNotEmpty())  e->setAttribute ("customNodeName", n.name);
        if (n.bypassed)           e->setAttribute ("bypassed", 1);

        const auto found = std::find_if (types.begin(), types.end(), [&n] (const auto& t) { return t.name == n.plugin; });

        if (found == types.end())
        {
            std::cerr << "No plug-in named " << n.plugin << "\n";
            std::exit (1);
        }

        e->addChildElement (found->createXml().release());
    }

    for (int i = 1; i < uid; ++i)
        for (int channel = 0; channel < 2; ++channel)
        {
            auto* c = xml->createNewChildElement ("CONNECTION");
            c->setAttribute ("srcFilter", i);
            c->setAttribute ("srcChannel", channel);
            c->setAttribute ("dstFilter", i + 1);
            c->setAttribute ("dstChannel", channel);
        }

    return xml;
}

static std::vector<DemoNode> makeRig (bool drive, bool delay)
{
    return { { "Audio Input",   {},        0.5f,  0.14f },
             { "Drive",         {},        0.5f,  0.325f, ! drive },
             { "NAM Loader",    "Amp",     0.5f,  0.47f },
             { "Digital Delay", {},        0.5f,  0.655f, ! delay },
             { "Master",        {},        0.5f,  0.84f } };
}

//==============================================================================
/** What the panel shows: the same demo presets, with the levels of someone playing. */
struct DemoSource final : public MenuBarPanelState::Source
{
    MenuBarPanelState::State state;

    DemoSource()
    {
        const auto add = [] (Array<MenuBarPanelState::Preset>& list, const char* name, bool current, const char* key,
                             std::optional<Colour> colour = {}, const char* group = "")
        {
            MenuBarPanelState::Preset p;
            p.name = name;
            p.isCurrent = current;
            p.shortcut = key;
            p.keySlot = String (key).isNotEmpty() ? String (key).getIntValue() - 1 : -1;
            p.groupColour = colour;
            p.group = group;
            list.add (p);
        };

        const auto scene = PluginGraph::getSceneGroupColour ("guitar");
        add (state.presets, "Bass",             false, "1");
        add (state.presets, "Guitar - Clean",   false, "2", scene, "Guitar");
        add (state.presets, "Guitar - Crunch",  true,  "3", scene, "Guitar");
        add (state.presets, "Guitar - Lead",    false, "4", scene, "Guitar");
        add (state.presets, "Music and movies", false, "5");

        state.showsMaster = true;
        add (state.masterPresets, "Headphones",   true,  "");
        add (state.masterPresets, "Speakers",     false, "");

        const auto plugin = [this] (uint32 id, const char* label, bool bypassed, bool open, bool master)
        {
            MenuBarPanelState::Plugin p;
            p.id = id;
            p.label = label;
            p.canBypass = true;
            p.isBypassed = bypassed;
            p.hasEditor = true;
            p.isWindowOpen = open;
            p.isInMaster = master;
            state.plugins.push_back (p);
        };

        plugin (2, "Drive",         false, true,  false);
        plugin (3, "Amp",           false, true,  false);
        plugin (5, "Digital Delay", true,  false, false);
        plugin (6, "Headphone Crossfeed", false, false, true);

        state.deviceName = "Audio Interface";
        state.sampleRate = 48000.0;
        state.bufferSize = 128;
        state.volumeKind = MenuBarPanelState::State::VolumeKind::interface;
        state.interfaceVolume = 0.6f;
        state.volumeDescription = "60%";
        state.numPluginWindows = 2;
        state.hasWindowLayout = true;
    }

    MenuBarPanelState::State getState() const override      { return state; }
    MenuBarPanelState::State getLiveState() const override  { return state; }
    void setListening (bool) override {}
    void loadPreset (const File&) override {}
    void loadMasterPreset (const File&) override {}
    void assignKey (const File&, int) override {}
    void saveAsPreset() override {}
    void setBypassed (uint32, bool) override {}
    void setMuted (uint32, bool) override {}
    void toggleEditor (uint32) override {}
    void hideFromPanel (uint32) override {}
    void setVolume (int, bool) override {}
    void setInterfaceVolume (float) override {}
    void toggleGraphEditor() override {}
    void togglePluginWindows() override {}
    void restoreWindowLayout() override {}
    void setOutputSwitch (MenuBarPanelState::OutputSwitch, bool) override {}
    void setMetering (bool) override {}
    void setPluginMetering (bool) override {}
    void readOutputPeaks (float& left, float& right) override { left = 0.32f; right = 0.26f; }
    MenuBarPanelState::MeterReading readMeter (uint32) override { return {}; }
    MenuBarPanelState::TunerReading readTuner (uint32) override { return {}; }
    void setTunerMuted (uint32, bool) override {}
    void setTempo (double) override {}
    void tapTempo() override {}
    void setTimeSignature (const String&) override {}
    void setTransportPlaying (bool) override {}
    void setWindowKeptOnTop (uint32, bool) override {}
    void togglePluginWindowLock() override {}
};

//==============================================================================
// At Retina size, in a window's shape with its shadow, on a clear background

static constexpr int shadowMargin = 24;

static void save (const Image& image, const File& file)
{
    file.deleteFile();
    FileOutputStream stream (file);

    if (! stream.openedOk() || ! PNGImageFormat().writeImageToStream (image, stream))
    {
        std::cerr << "Couldn't write " << file.getFullPathName() << "\n";
        std::exit (1);
    }

    std::cout << file.getFileName() << "  " << image.getWidth() << " x " << image.getHeight() << "\n";
}

static Image frame (const Image& content, float corner, const String& title = {})
{
    const float w = (float) content.getWidth() * 0.5f, h = (float) content.getHeight() * 0.5f;
    const float bar = title.isNotEmpty() ? 28.0f : 0.0f;
    const Rectangle<float> window ((float) shadowMargin, (float) shadowMargin, w, h + bar);

    Image result (Image::ARGB, roundToInt ((w + 2 * shadowMargin) * 2), roundToInt ((h + bar + 2 * shadowMargin) * 2), true);
    Graphics g (result);
    g.addTransform (AffineTransform::scale (2.0f));

    Path shape;
    shape.addRoundedRectangle (window, corner);
    DropShadow (Colours::black.withAlpha (0.4f), 16, { 0, 5 }).drawForPath (g, shape);

    {
        Graphics::ScopedSaveState saved (g);
        g.reduceClipRegion (shape);

        if (bar > 0.0f)
        {
            g.setColour (Colour (0xff38383a));
            g.fillRect (window.withHeight (bar));

            int i = 0;
            for (const auto colour : { 0xffff5f57, 0xfffebc2e, 0xff28c840 })
            {
                g.setColour (Colour ((uint32) colour));
                g.fillEllipse (Rectangle<float> (12.0f, 12.0f).withCentre ({ window.getX() + 16.0f + 20.0f * (float) i++, window.getY() + bar * 0.5f }));
            }

            g.setColour (Colours::white.withAlpha (0.85f));
            g.setFont (FontOptions { 13.0f, Font::bold });
            g.drawText (title, window.withHeight (bar).withTrimmedLeft (w < 200.0f ? 56.0f : 0.0f), Justification::centred);
        }

        g.setOpacity (1.0f);
        g.drawImage (content, window.withTrimmedTop (bar));
    }

    g.setColour (Colours::white.withAlpha (0.16f));
    g.drawRoundedRectangle (window.reduced (0.25f), corner, 0.5f);
    return result;
}

static Image draw (Component& c)
{
    return c.createComponentSnapshot (c.getLocalBounds(), false, 2.0f);
}

static void drawPanel (const File& folder)
{
    for (auto* key : { MenuBarPanel::showPluginsSetting, MenuBarPanel::showVolumeSetting, MenuBarPanel::showMeterSetting,
                       MenuBarPanel::showOutputSetting })
        MenuBarPanel::setSetting (key, true);

    MenuBarPanel::setBackground (MenuBarPanel::Background::solid);

    NSAppearance* dark = [NSAppearance appearanceNamed: NSAppearanceNameDarkAqua];
    [NSApp setAppearance: dark];

    DemoSource source;
    MenuBarPanel::Impl panel (source, {});
    panel.controller = [[NSViewController alloc] init];
    panel.root = [[[CurvePanelView alloc] initWithFrame: NSMakeRect (0, 0, 320, 100)] autorelease];
    [panel.controller setView: panel.root];

    // In a window that's never shown
    NSWindow* window = [[[NSWindow alloc] initWithContentRect: NSMakeRect (0, 0, 600, 1000) styleMask: NSWindowStyleMaskBorderless
                                                      backing: NSBackingStoreBuffered defer: YES] autorelease];
    [window setReleasedWhenClosed: NO];
    [window setAppearance: dark];
    [[window contentView] addSubview: panel.root];
    panel.rebuild();

    for (int i = 0; i < 4; ++i)
        [panel.meter showPeaks: 0.32f right: 0.26f];

    [window layoutIfNeeded];

    const auto size = [panel.root bounds].size;
    NSBitmapImageRep* rep = [[[NSBitmapImageRep alloc] initWithBitmapDataPlanes: nullptr
                                                                     pixelsWide: (NSInteger) (size.width * 2) pixelsHigh: (NSInteger) (size.height * 2)
                                                                  bitsPerSample: 8 samplesPerPixel: 4 hasAlpha: YES isPlanar: NO
                                                                 colorSpaceName: NSDeviceRGBColorSpace bytesPerRow: 0 bitsPerPixel: 0] autorelease];
    [rep setSize: size];
    [panel.root cacheDisplayInRect: [panel.root bounds] toBitmapImageRep: rep];

    NSData* png = [rep representationUsingType: NSBitmapImageFileTypePNG properties: @{}];
    const auto views = ImageFileFormat::loadFrom ([png bytes], (size_t) [png length]);

    Image content (Image::ARGB, views.getWidth(), views.getHeight(), true);
    Graphics g (content);
    g.fillAll (Colour (0xff26262c));
    g.drawImageAt (views, 0, 0);
    save (frame (content, 14.0f), folder.getChildFile ("menu-bar-panel@2x.png"));

    [panel.root removeFromSuperview];
}

//==============================================================================
/** One of Curve's plug-ins, with its window. */
struct DemoPlugin
{
    DemoPlugin (const String& pluginName, const String& windowTitle, int factoryPreset = -1) : title (windowTitle)
    {
        InternalPluginFormat format;
        const auto types = format.getAllTypes();
        const auto found = std::find_if (types.begin(), types.end(), [&] (const auto& t) { return t.name == pluginName; });
        String error = "there's no such plug-in";

        if (found != types.end())
            processor = format.createInstanceFromDescription (*found, 48000.0, 128, error);

        if (processor == nullptr)
        {
            std::cerr << "Couldn't make " << pluginName << ": " << error << "\n";
            std::_Exit (1);
        }

        processor->prepareToPlay (48000.0, 128);

        if (auto* withPresets = dynamic_cast<Curve::HasEffectPresets*> (processor.get()); withPresets != nullptr && factoryPreset >= 0)
            withPresets->getEffectPresets().loadFactory (factoryPreset);
    }

    /** Sets a parameter, by its name, to a value as its window shows it. */
    void set (const String& parameter, const String& value)
    {
        for (auto* p : processor->getParameters())
            if (p->getName (100) == parameter)
            {
                p->setValueNotifyingHost (p->getValueForText (value));
                return;
            }

        std::cerr << title << " has no " << parameter << "\n";
        std::_Exit (1);
    }

    /** Runs it, with silence going in. */
    void play (double seconds)
    {
        AudioBuffer<float> buffer (jmax (processor->getTotalNumInputChannels(), processor->getTotalNumOutputChannels()), 128);
        MidiBuffer midi;

        for (int i = 0; i < roundToInt (seconds * 48000.0 / 128.0); ++i)
        {
            buffer.clear();
            processor->processBlock (buffer, midi);
        }
    }

    void open()    { editor.reset (processor->createEditorAndMakeActive()); }

    /** Its window, at the size that suits a view. */
    Image drawWindow (Curve::WindowView view = Curve::WindowView::all)
    {
        if (auto* scaling = dynamic_cast<Curve::ScalingEditor*> (editor.get()); scaling != nullptr && view != Curve::WindowView::all)
        {
            const auto size = scaling->getViewSize (view);
            scaling->setNamedByWindow (true);
            scaling->setView (view);
            scaling->setSize (size.x, size.y);
        }

        return frame (draw (*editor), 10.0f, title);
    }

    ~DemoPlugin()  { editor = nullptr; }

    String title;
    std::unique_ptr<AudioPluginInstance> processor;
    std::unique_ptr<AudioProcessorEditor> editor;
};

//==============================================================================
class GuidePictures final : public JUCEApplication
{
public:
    const String getApplicationName() override       { return "Curve"; }
    const String getApplicationVersion() override    { return "2.0.0"; }
    bool moreThanOneInstanceAllowed() override       { return true; }

    void initialise (const String&) override
    {
        const auto args = getCommandLineParameterArray();
        const auto home = File::getSpecialLocation (File::userApplicationDataDirectory).getParentDirectory();

        // Never the home folder of the Curve you use
        if (args.size() != 2 || home != File (args[1]))
        {
            std::cerr << "Run this with run.sh, which gives it a home folder of its own, not " << home.getFullPathName() << "\n";
            std::_Exit (1);
        }

        folder = File (args[0]);

        Font::setDefaultMinimumHorizontalScaleFactor (1.0f);
        lookAndFeel = std::make_unique<CurveLookAndFeel>();
        LookAndFeel::setDefaultLookAndFeel (lookAndFeel.get());
        Curve::EffectHelp::handler() = [] (const String&) {};   // for the windows to have their help buttons

        PropertiesFile::Options options;
        options.applicationName = "Curve";
        options.filenameSuffix = "settings";
        options.osxLibrarySubFolder = "Preferences";
        properties.setStorageParameters (options);

        const auto presets = PluginGraph::getPresetsDirectory(), masters = PluginGraph::getMasterPresetsDirectory();
        presets.createDirectory();
        masters.createDirectory();

        const auto write = [] (const File& dir, const char* name, std::unique_ptr<XmlElement> xml)
        {
            xml->writeTo (dir.getChildFile (String (name) + ".filtergraph"));
        };

        write (presets, "Bass", makePreset ({ { "Audio Input", {}, 0.5f, 0.2f }, { "Compressor", {}, 0.5f, 0.5f }, { "Master", {}, 0.5f, 0.8f } }));
        write (presets, "Guitar - Clean",  makePreset (makeRig (false, false), "guitar"));
        write (presets, "Guitar - Crunch", makePreset (makeRig (true, false), "guitar"));
        write (presets, "Guitar - Lead",   makePreset (makeRig (true, true), "guitar"));
        write (presets, "Music and movies", makePreset ({ { "Audio Input", {}, 0.5f, 0.2f }, { "Master", {}, 0.5f, 0.8f } }));
        write (masters, "Headphones", makePreset ({ { "From Preset", {}, 0.5f, 0.2f }, { "Headphone Crossfeed", {}, 0.5f, 0.5f }, { "Audio Output", {}, 0.5f, 0.8f } }));

        window = std::make_unique<MainHostWindow>();

        auto& devices = window->getDeviceManager();
        devices.addAudioDeviceType (std::make_unique<DemoDeviceType>());
        devices.setCurrentAudioDeviceType ("Demo", true);
        auto setup = devices.getAudioDeviceSetup();
        setup.inputDeviceName = setup.outputDeviceName = "Audio Interface";
        setup.useDefaultInputChannels = setup.useDefaultOutputChannels = false;
        setup.inputChannels.setRange (0, 2, true);
        setup.outputChannels.setRange (0, 2, true);

        if (const auto error = devices.setAudioDeviceSetup (setup, true); error.isNotEmpty())
            std::cerr << error << "\n";

        window->setSize (720, 500);
        window->graphHolder->masterGraph->setLastDocumentOpened (masters.getChildFile ("Headphones.filtergraph"));
        window->loadPreset (presets.getChildFile ("Guitar - Crunch.filtergraph"));
        Timer::callAfterDelay (3000, [this] { saveScenes(); });
    }

    // Saved by Curve, so the scenes have their plug-ins' settings, as yours would
    void saveScenes()
    {
        auto& graph = *window->graphHolder->graph;

        if (const auto result = graph.saveScene (graph.prepareSceneSave (graph.getFile(), false)); result.failed())
        {
            std::cerr << result.getErrorMessage() << "\n";
            std::_Exit (1);
        }

        Timer::callAfterDelay (500, [this] { drawWindows(); });
    }

    void drawWindows()
    {
        auto& holder = *window->graphHolder;
        save (frame (draw (holder), 10.0f, window->getName()), folder.getChildFile ("editor@2x.png"));

        dialog = std::make_unique<PresetSaveDialog> (*holder.graph);
        dialog->setSize (520, 554);

        for (auto* child : dialog->getChildren())
            if (auto* name = dynamic_cast<TextEditor*> (child))
                name->setText ("Guitar - Solo", true);

        for (auto* child : dialog->getChildren())
            if (auto* toggle = dynamic_cast<RadioToggle*> (child); toggle != nullptr && toggle->getButtonText().startsWith ("Scene"))
                toggle->setToggleState (true, sendNotificationSync);

        // Once it has laid itself out for the name
        Timer::callAfterDelay (500, [this] { drawDialogs(); });
    }

    void drawDialogs()
    {
        Image content (Image::ARGB, 1040, 1108, true);

        {
            Graphics g (content);
            g.fillAll (lookAndFeel->findColour (ResizableWindow::backgroundColourId));
            g.drawImageAt (draw (*dialog), 0, 0);
        }

        save (frame (content, 10.0f, "Save Preset"), folder.getChildFile ("save-preset@2x.png"));
        drawPanel (folder);
        openPlugins();
    }

    void openPlugins()
    {
        const auto add = [this] (const char* name, const char* title, int preset = -1) -> DemoPlugin&
        {
            plugins.push_back (std::make_unique<DemoPlugin> (name, title, preset));
            return *plugins.back();
        };

        add ("Drive", "Rodent", 3);
        add ("Graphic EQ", "Guitar EQ", 1);
        add ("Headphone Speaker Emulation", "Headphone Speaker Emulation", 2);
        add ("BBD Modulation", "Chorus").set ("Model", "Chorus");
        add ("Tape Echo", "Tape Echo", 1);
        auto& looper = add ("Looper", "Looper");

        // Four chords, each dying away
        AudioBuffer<float> loop (2, 48000 * 8);

        for (int i = 0; i < loop.getNumSamples(); ++i)
        {
            const float t = (float) (i % 96000) / 48000.0f, strum = (float) (i % 24000) / 48000.0f;
            const float level = 0.5f * std::exp (-1.2f * t) * (0.45f + 0.55f * std::exp (-9.0f * strum));

            for (int c = 0; c < 2; ++c)
                loop.setSample (c, i, level * (std::sin (691.0f * t) + 0.5f * std::sin (1036.0f * t)) * 0.7f);
        }

        const auto file = File::createTempFile (".wav");

        {
            std::unique_ptr<AudioFormatWriter> writer (WavAudioFormat().createWriterFor (new FileOutputStream (file), 48000.0, 2, 24, {}, 0));
            writer->writeFromAudioSampleBuffer (loop, 0, loop.getNumSamples());
        }

        dynamic_cast<LooperNode&> (*looper.processor).loadLoop (file);
        looper.play (0.1);          // takes up the loop
        looper.set ("Loop", "On");  // the main footswitch
        looper.play (3.0);
        file.deleteFile();

        add ("Tape Echo", "Tape Echo", 10);     // Sliding Head
        add ("Granular", "Granular", 3);        // Music Box

        for (auto& p : plugins)
            p->open();

        // Once the room's worked out, and the windows have heard about their presets
        Timer::callAfterDelay (4000, [this] { drawPlugins(); });
    }

    void drawPlugins()
    {
        using View = Curve::WindowView;
        const auto to = [this] (const char* name) { return folder.getChildFile (String (name) + "@2x.png"); };

        auto& drive = *plugins[0];
        const auto all = drive.drawWindow(), live = drive.drawWindow (View::live), footswitch = drive.drawWindow (View::footswitch);

        // The smaller two one above the other, beside the full window
        Image sizes (Image::ARGB, all.getWidth() + live.getWidth(), jmax (all.getHeight(), live.getHeight() + footswitch.getHeight()), true);

        {
            Graphics g (sizes);
            g.drawImageAt (all, 0, 0);
            g.drawImageAt (live, all.getWidth(), 0);
            g.drawImageAt (footswitch, all.getWidth(), live.getHeight());
        }

        save (sizes, to ("window-sizes"));

        save (plugins[1]->drawWindow(), to ("graphic-eq"));
        save (plugins[2]->drawWindow(), to ("speaker-emulation"));
        save (plugins[3]->drawWindow(), to ("bbd-modulation"));
        save (plugins[4]->drawWindow(), to ("tape-echo"));
        save (plugins[5]->drawWindow(), to ("looper"));
        save (plugins[6]->drawWindow(), to ("tape-echo-sliding-head"));
        save (plugins[7]->drawWindow(), to ("granular"));

        std::cout.flush();
        std::_Exit (0);
    }

    void shutdown() override {}

    File folder;
    ApplicationProperties properties;
    ApplicationCommandManager commandManager;
    std::unique_ptr<CurveLookAndFeel> lookAndFeel;
    std::unique_ptr<MainHostWindow> window;
    std::unique_ptr<PresetSaveDialog> dialog;
    std::vector<std::unique_ptr<DemoPlugin>> plugins;
};

//==============================================================================
// What the rest of Curve asks the app for (see HostStartup.cpp)
static GuidePictures& getApp()                      { return *dynamic_cast<GuidePictures*> (JUCEApplication::getInstance()); }
ApplicationProperties& getAppProperties()           { return getApp().properties; }
PropertiesFile* getUserSettings()                   { return getApp().properties.getUserSettings(); }
ApplicationCommandManager& getCommandManager()      { return getApp().commandManager; }
AudioResilienceManager* getResilienceManager()      { return nullptr; }
IdleReleaseController* getIdleReleaseController()   { return nullptr; }
void loadDefaultPresetForOutputDevice (const String&);
void loadDefaultPresetForOutputDevice (const String&) {}
PluginGraph* getCurrentPluginGraph();
PluginGraph* getCurrentPluginGraph()                { return getApp().window != nullptr ? getApp().window->graphHolder->graph.get() : nullptr; }
MidiControlEngine* getCurrentMidiEngine();
MidiControlEngine* getCurrentMidiEngine()           { return getApp().window != nullptr ? getApp().window->graphHolder->midiEngine.get() : nullptr; }
String getCurrentPresetName();
String getCurrentPresetName()                       { return {}; }
double getPlaybackDelaySeconds();
double getPlaybackDelaySeconds()                    { return 0.0; }

START_JUCE_APPLICATION (GuidePictures)
