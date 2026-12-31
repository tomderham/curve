// Tests for the scene syncing in Source/Plugins/SceneSync.h
// Build and run: tests/preset-scenes/run.sh

#include <juce_core/juce_core.h>

using namespace juce;

#include "../../Source/Plugins/SceneSync.h"

#include <cstdio>

using namespace Curve::Scenes;

static int failures = 0;

static bool hasSharedChangesForTest (const SharedChanges& c)
{
    return c.changesSound() || ! c.addedNodes.isEmpty() || ! c.addedIONodes.isEmpty() || c.midiMappingsChanged;
}

#define CHECK(condition) \
    do { if (! (condition)) { std::printf ("FAILED line %d: %s\n", __LINE__, #condition); ++failures; } } while (false)

static std::unique_ptr<XmlElement> parse (const char* text)
{
    auto xml = parseXML (String (text));
    jassert (xml != nullptr);
    return xml;
}

static const XmlElement* node (const XmlElement& graph, int uid)
{
    for (auto* n : graph.getChildWithTagNameIterator ("FILTER"))
        if (n->getIntAttribute ("uid") == uid)
            return n;

    return nullptr;
}

static String state (const XmlElement& graph, int uid)
{
    auto* n = node (graph, uid);
    auto* s = n != nullptr ? n->getChildByName ("STATE") : nullptr;
    return s != nullptr ? s->getAllSubText() : String();
}

static bool bypassed (const XmlElement& graph, int uid)
{
    auto* n = node (graph, uid);
    return n != nullptr && n->getBoolAttribute ("bypassed");
}

// Studio: EQ (2) is bypassed; the crossfeed (3) varies by scene
static const char* studio = R"(
<FILTERGRAPH sceneGroup="g1">
  <FILTER uid="1" x="0.5" y="0.1"><STATE>io</STATE></FILTER>
  <FILTER uid="2" x="0.5" y="0.4" bypassed="1"><STATE>eq-A</STATE></FILTER>
  <FILTER uid="3" x="0.5" y="0.6" varyByScene="1"><STATE>xfeed-studio</STATE></FILTER>
  <CONNECTION srcFilter="1" srcChannel="0" dstFilter="2" dstChannel="0"/>
</FILTERGRAPH>)";

static const char* late = R"(
<FILTERGRAPH sceneGroup="g1">
  <FILTER uid="1" x="0.5" y="0.1"><STATE>io</STATE></FILTER>
  <FILTER uid="2" x="0.5" y="0.4"><STATE>eq-A</STATE></FILTER>
  <FILTER uid="3" x="0.5" y="0.6" varyByScene="1"><STATE>xfeed-late</STATE></FILTER>
  <CONNECTION srcFilter="1" srcChannel="0" dstFilter="2" dstChannel="0"/>
</FILTERGRAPH>)";

static void testScenesShareGraph()
{
    CHECK (shareGraph (*parse (studio), *parse (late)));
}

static void testDifferentSharedStateDoesNotShare()
{
    auto other = parse (late);
    node (*other, 2)->getChildByName ("STATE")->getFirstChildElement()->setText ("eq-B");
    CHECK (! shareGraph (*parse (studio), *other));
}

static void testDifferentConnectionsDoNotShare()
{
    auto other = parse (late);
    other->removeChildElement (other->getChildByName ("CONNECTION"), true);
    CHECK (! shareGraph (*parse (studio), *other));
}

static void testSharedChangeReachesOtherScene()
{
    // Saved from Studio after changing the EQ, a shared node
    auto saved = parse (studio);
    node (*saved, 2)->getChildByName ("STATE")->getFirstChildElement()->setText ("eq-B");

    const auto result = createOtherScene (*saved, *parse (late));
    CHECK (state (*result, 2) == "eq-B");
    CHECK (! bypassed (*result, 2));                  // Late's own bypass
    CHECK (state (*result, 3) == "xfeed-late");       // Late's own crossfeed
    CHECK (result->getStringAttribute ("sceneGroup") == "g1");
    CHECK (shareGraph (*saved, *result));
}

static void testNewNodeIsBypassedInOtherScenes()
{
    auto saved = parse (studio);
    auto* added = saved->createNewChildElement ("FILTER");
    added->setAttribute ("uid", 4);
    added->createNewChildElement ("STATE")->addTextElement ("limiter");

    const auto result = createOtherScene (*saved, *parse (late));
    CHECK (bypassed (*result, 4));
    CHECK (state (*result, 4) == "limiter");
    CHECK (! bypassed (*saved, 4));
}

static void testRemovedNodeIsRemovedEverywhere()
{
    auto saved = parse (studio);
    saved->removeChildElement (const_cast<XmlElement*> (node (*saved, 3)), true);

    const auto result = createOtherScene (*saved, *parse (late));
    CHECK (node (*result, 3) == nullptr);
}

static void testNewlyVaryingNodeKeepsEachScenesState()
{
    // Studio marks the EQ as varying and changes it: Late keeps the EQ it had
    auto saved = parse (studio);
    auto* eq = const_cast<XmlElement*> (node (*saved, 2));
    eq->setAttribute ("varyByScene", true);
    eq->getChildByName ("STATE")->getFirstChildElement()->setText ("eq-studio");

    const auto result = createOtherScene (*saved, *parse (late));
    CHECK (state (*result, 2) == "eq-A");
    CHECK (node (*result, 2)->getBoolAttribute ("varyByScene"));
}

static void testNoLongerVaryingNodeTakesSavedState()
{
    auto saved = parse (studio);
    const_cast<XmlElement*> (node (*saved, 3))->removeAttribute ("varyByScene");

    const auto result = createOtherScene (*saved, *parse (late));
    CHECK (state (*result, 3) == "xfeed-studio");
}

static void testRoundTripThroughFileText()
{
    // The check on saving compares a file read back with one read from disk
    auto saved = parse (studio);
    auto reread = parseXML (saved->toString());
    CHECK (reread != nullptr && shareGraph (*saved, *reread));
}

static void testBypassOnlyChangesNothingShared()
{
    // Saved from Studio with the EQ turned on: Late keeps its own bypass, so nothing to warn of
    auto saved = parse (studio);
    const_cast<XmlElement*> (node (*saved, 2))->removeAttribute ("bypassed");

    const auto changes = describeChanges (*saved, *parse (late));
    CHECK (! changes.changesSound());
    CHECK (changes.addedNodes.isEmpty());
}

static void testVaryingStateIsNotAChange()
{
    auto saved = parse (studio);
    node (*saved, 3)->getChildByName ("STATE")->getFirstChildElement()->setText ("xfeed-new");

    CHECK (! describeChanges (*saved, *parse (late)).changesSound());
}

static void testSharedSettingChangeIsNamed()
{
    auto saved = parse (studio);
    auto* eq = const_cast<XmlElement*> (node (*saved, 2));
    eq->setAttribute ("customNodeName", "Room EQ");
    eq->getChildByName ("STATE")->getFirstChildElement()->setText ("eq-B");

    const auto changes = describeChanges (*saved, *parse (late));
    CHECK (changes.changedNodes == StringArray ("Room EQ"));
    CHECK (! changes.connectionsChanged);
}

static void testAddedRemovedAndConnectionsAreDescribed()
{
    auto saved = parse (studio);
    saved->removeChildElement (const_cast<XmlElement*> (node (*saved, 3)), true);
    saved->removeChildElement (saved->getChildByName ("CONNECTION"), true);
    auto* added = saved->createNewChildElement ("FILTER");
    added->setAttribute ("uid", 4);
    added->createNewChildElement ("PLUGIN")->setAttribute ("name", "Limiter");

    const auto changes = describeChanges (*saved, *parse (late));
    CHECK (changes.addedNodes == StringArray ("Limiter"));
    CHECK (changes.removedNodes == StringArray ("Node 3"));
    CHECK (changes.connectionsChanged);
    CHECK (changes.changesSound());
}

static void testMovingANodeIsNotAChange()
{
    auto saved = parse (studio);
    const_cast<XmlElement*> (node (*saved, 2))->setAttribute ("x", "0.9");

    CHECK (! describeChanges (*saved, *parse (late)).changesSound());
}

static void testPluginDescriptionTimesAreIgnored()
{
    // A plug-in's description gets a new infoUpdateTime each time it's created, i.e. each load
    auto withTime = [] (const char* graph, const char* time)
    {
        auto xml = parse (graph);
        auto* plugin = const_cast<XmlElement*> (node (*xml, 2))->createNewChildElement ("PLUGIN");
        plugin->setAttribute ("name", "AUNBandEQ");
        plugin->setAttribute ("infoUpdateTime", time);
        return xml;
    };

    const auto saved = withTime (studio, "1a1dbf65d96");
    const auto other = withTime (late, "1a190114a49");

    CHECK (shareGraph (*saved, *other));
    CHECK (! describeChanges (*saved, *other).changesSound());
}

static void testVaryingNodeWithoutStateKeepsNone()
{
    // Late's crossfeed has no STATE, e.g. a file edited by hand: it doesn't get Studio's
    auto other = parse (late);
    auto* xfeed = const_cast<XmlElement*> (node (*other, 3));
    xfeed->removeChildElement (xfeed->getChildByName ("STATE"), true);

    const auto result = createOtherScene (*parse (studio), *other);
    CHECK (node (*result, 3)->getChildByName ("STATE") == nullptr);
}

static void testVaryingNodeGetsOwnStateWhenSavedHasNone()
{
    auto saved = parse (studio);
    auto* xfeed = const_cast<XmlElement*> (node (*saved, 3));
    xfeed->removeChildElement (xfeed->getChildByName ("STATE"), true);

    const auto result = createOtherScene (*saved, *parse (late));
    CHECK (state (*result, 3) == "xfeed-late");
}

// Audio Output saved with a 14-channel interface in one scene and 2-channel headphones in the
// other: its channel count is the interface's, so it's neither shared nor a change
static const char* withOutput (const char* numInputs, const char* layout, const char* extraConnection)
{
    static String text;
    text = String (R"(
<FILTERGRAPH sceneGroup="g2">
  <FILTER uid="9" x="0.5" y="0.9">
    <PLUGIN name="Audio Output" format="Internal" file="" uniqueId="724248cb" numInputs=")") + numInputs
         + R"(" numOutputs="0"/>
    <STATE>out</STATE>
    <LAYOUT><INPUTS><BUS index="0" layout=")" + layout + R"("/></INPUTS></LAYOUT>
  </FILTER>
  <FILTER uid="2" x="0.5" y="0.4"><STATE>eq-A</STATE></FILTER>
  <CONNECTION srcFilter="2" srcChannel="0" dstFilter="9" dstChannel="0"/>
  <CONNECTION srcFilter="2" srcChannel="1" dstFilter="9" dstChannel="3"/>
  )" + extraConnection + "\n</FILTERGRAPH>";
    return text.toRawUTF8();
}

static void testAudioDeviceChannelsAreEachScenes()
{
    auto onInterface  = parse (withOutput ("14", "14", ""));
    auto onHeadphones = parse (withOutput ("2", "L R", ""));

    CHECK (shareGraph (*onInterface, *onHeadphones));
    CHECK (! describeChanges (*onHeadphones, *onInterface).changesSound());

    auto updated = createOtherScene (*onHeadphones, *onInterface);
    auto* output = node (*updated, 9);
    CHECK (output->getChildByName ("PLUGIN")->getStringAttribute ("numInputs") == "14");
    CHECK (output->getChildByName ("LAYOUT")->getChildByName ("INPUTS")->getChildByName ("BUS")->getStringAttribute ("layout") == "14");

    // Connections to it are still shared, including to outputs the headphones don't have
    CHECK (getConnections (*updated) == getConnections (*onHeadphones));
}

static void testConnectionToAudioDeviceIsStillAChange()
{
    auto before = parse (withOutput ("14", "14", ""));
    auto after  = parse (withOutput ("2", "L R", R"(<CONNECTION srcFilter="2" srcChannel="0" dstFilter="9" dstChannel="2"/>)"));

    CHECK (! shareGraph (*before, *after));
    CHECK (describeChanges (*after, *before).connectionsChanged);
}

// Opening or moving a plug-in window in one scene isn't a change to the others, which keep their own
static void testPluginWindowsAreEachScenes()
{
    auto early = parse (R"(<FILTERGRAPH sceneGroup="g">
  <FILTER uid="2" x="0.5" y="0.4" uiopen_Normal="1" uiLastX_Normal="10" uiLastY_Normal="20"><STATE>eq</STATE></FILTER>
</FILTERGRAPH>)");
    auto late = parse (R"(<FILTERGRAPH sceneGroup="g">
  <FILTER uid="2" x="0.5" y="0.4" uiopen_Normal="0" uiLastX_Normal="300" uiLastY_Normal="400"><STATE>eq</STATE></FILTER>
</FILTERGRAPH>)");

    CHECK (shareGraph (*early, *late));

    auto updated = createOtherScene (*early, *late);
    CHECK (! node (*updated, 2)->getBoolAttribute ("uiopen_Normal"));
    CHECK (node (*updated, 2)->getStringAttribute ("uiLastX_Normal") == "300");

    // Nor its size, display or stacking
    auto arranged = parse (R"(<FILTERGRAPH sceneGroup="g">
  <FILTER uid="2" x="0.5" y="0.4" uiopen_Normal="1" uiLastW_Normal="800" uiLastH_Normal="600"
          uiDisplay_Normal="37D8832A-2D66-02CA-B9F7-8F30A301B230" uiDisplayX_Normal="40" uiDisplayY_Normal="60"
          uiStack_Normal="7"><STATE>eq</STATE></FILTER>
</FILTERGRAPH>)");
    CHECK (shareGraph (*early, *arranged));
    CHECK (node (*createOtherScene (*arranged, *early), 2)->getStringAttribute ("uiLastW_Normal").isEmpty());
    CHECK (node (*createOtherScene (*early, *arranged), 2)->getStringAttribute ("uiDisplay_Normal") == "37D8832A-2D66-02CA-B9F7-8F30A301B230");

    // Nor whether its windows are locked in place: each scene has its own lock, as its own layout
    auto locked = parse (R"(<FILTERGRAPH sceneGroup="g" pluginWindowsLocked="1">
  <FILTER uid="2" x="0.5" y="0.4" uiopen_Normal="1" uiLastX_Normal="10" uiLastY_Normal="20"><STATE>eq</STATE></FILTER>
</FILTERGRAPH>)");
    CHECK (shareGraph (*early, *locked));
    CHECK (! createOtherScene (*locked, *early)->hasAttribute ("pluginWindowsLocked"));
    CHECK (createOtherScene (*early, *locked)->getBoolAttribute ("pluginWindowsLocked"));

    // Nor one that the other scene has no position for
    auto noWindow = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4"><STATE>eq</STATE></FILTER></FILTERGRAPH>)");
    CHECK (! createOtherScene (*early, *noWindow)->getChildByName ("FILTER")->hasAttribute ("uiLastX_Normal"));
}

// I/O nodes and meters can't be bypassed, so are added to the other scenes as they are
static void testNewIONodeIsNotBypassed()
{
    auto other = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4"><STATE>eq</STATE></FILTER></FILTERGRAPH>)");
    auto saved = parse (R"(<FILTERGRAPH sceneGroup="g">
  <FILTER uid="2" x="0.5" y="0.4"><STATE>eq</STATE></FILTER>
  <FILTER uid="7" x="0.1" y="0.1"><PLUGIN name="Meter" format="Internal" file="Meter"/></FILTER>
  <FILTER uid="8" x="0.9" y="0.9"><PLUGIN name="Audio Output" format="Internal" file="Audio Output"/></FILTER>
  <FILTER uid="9" x="0.9" y="0.1"><PLUGIN name="Crossfeed" format="Internal" file="Crossfeed"/></FILTER>
</FILTERGRAPH>)");

    auto updated = createOtherScene (*saved, *other);
    CHECK (! bypassed (*updated, 7));
    CHECK (! bypassed (*updated, 8));
    CHECK (bypassed (*updated, 9));

    const auto changes = describeChanges (*saved, *other);
    CHECK (changes.addedIONodes.size() == 2);
    CHECK (changes.addedNodes.size() == 1);
}

// MIDI mappings are shared, so a change to them is described
static void testMidiMappingChangeIsDescribed()
{
    auto other = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4"><STATE>eq</STATE></FILTER></FILTERGRAPH>)");
    auto saved = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4"><STATE>eq</STATE></FILTER>
  <MIDIMAPPINGS><MAPPING type="cc" channel="1" number="7"/></MIDIMAPPINGS></FILTERGRAPH>)");

    CHECK (describeChanges (*saved, *other).midiMappingsChanged);
    CHECK (! describeChanges (*saved, *createOtherScene (*saved, *other)).midiMappingsChanged);
    CHECK (! describeChanges (*saved, *other).changesSound());
}

// Mute is each scene's own, like bypass, and a node added to another scene isn't muted there
static void testMuteIsEachScenes()
{
    auto early = parse (R"(<FILTERGRAPH sceneGroup="g">
  <FILTER uid="2" x="0.5" y="0.4" muted="1"><STATE>eq</STATE></FILTER>
  <FILTER uid="5" x="0.2" y="0.4" muted="1"><STATE>new</STATE></FILTER>
</FILTERGRAPH>)");
    auto late = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4"><STATE>eq</STATE></FILTER></FILTERGRAPH>)");

    auto lateMuted = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4" muted="1"><STATE>eq</STATE></FILTER></FILTERGRAPH>)");
    CHECK (shareGraph (*late, *lateMuted));
    CHECK (! describeChanges (*lateMuted, *late).changesSound());

    auto updated = createOtherScene (*early, *late);
    CHECK (! node (*updated, 2)->getBoolAttribute ("muted"));
    CHECK (! node (*updated, 5)->getBoolAttribute ("muted"));
    CHECK (bypassed (*updated, 5));

    CHECK (node (*createOtherScene (*late, *lateMuted), 2)->getBoolAttribute ("muted"));
}

// The nodes whose settings change are named by uid, to offer Vary by Scene for them
static void testChangedStateIsNamedByUID()
{
    auto other = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4"><STATE>eq-A</STATE></FILTER>
  <FILTER uid="3" x="0.2" y="0.4"><STATE>same</STATE></FILTER></FILTERGRAPH>)");
    auto saved = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4"><STATE>eq-B</STATE></FILTER>
  <FILTER uid="3" x="0.2" y="0.4"><STATE>same</STATE></FILTER></FILTERGRAPH>)");

    const auto changes = describeChanges (*saved, *other);
    CHECK (changes.changedStateUIDs.size() == 1 && changes.changedStateUIDs[0] == 2);

    // Once it varies, saving doesn't change it in the other scene
    const_cast<XmlElement*> (node (*saved, 2))->setAttribute ("varyByScene", true);
    CHECK (describeChanges (*saved, *other).changedStateUIDs.isEmpty());
}

// Which windows a scene's layout opens is its own, and a node added to another scene doesn't open
// there. Older scenes open those of nodes that were set to open with them
static void testOpenWithPresetIsEachScenes()
{
    auto early = parse (R"(<FILTERGRAPH sceneGroup="g">
  <FILTER uid="2" x="0.5" y="0.4" openWithPreset="1"><STATE>piano</STATE></FILTER>
  <FILTER uid="5" x="0.2" y="0.4" openWithPreset="1"><STATE>organ</STATE></FILTER>
</FILTERGRAPH>)");
    auto late = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4"><STATE>piano</STATE></FILTER></FILTERGRAPH>)");

    auto lateOpening = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4" openWithPreset="1"><STATE>piano</STATE></FILTER></FILTERGRAPH>)");
    CHECK (shareGraph (*late, *lateOpening));

    auto updated = createOtherScene (*early, *late);
    CHECK (! node (*updated, 2)->getBoolAttribute ("uiopen_Normal"));
    CHECK (! node (*updated, 5)->getBoolAttribute ("uiopen_Normal"));
    CHECK (node (*createOtherScene (*late, *lateOpening), 2)->getBoolAttribute ("uiopen_Normal"));
    CHECK (! node (*createOtherScene (*late, *lateOpening), 2)->hasAttribute ("openWithPreset"));
}

// Tempo is each scene's own
static void testTempoIsEachScenes()
{
    auto fast = parse (R"(<FILTERGRAPH sceneGroup="g" tempo="140"><FILTER uid="2" x="0.5" y="0.4"><STATE>eq</STATE></FILTER></FILTERGRAPH>)");
    auto slow = parse (R"(<FILTERGRAPH sceneGroup="g" tempo="90"><FILTER uid="2" x="0.5" y="0.4"><STATE>eq</STATE></FILTER></FILTERGRAPH>)");
    auto none = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4"><STATE>eq</STATE></FILTER></FILTERGRAPH>)");

    CHECK (shareGraph (*fast, *slow));
    CHECK (createOtherScene (*fast, *slow)->getStringAttribute ("tempo") == "90");
    CHECK (! createOtherScene (*fast, *none)->hasAttribute ("tempo"));
    CHECK (! hasSharedChangesForTest (describeChanges (*fast, *slow)));
}

// The editor's size goes with where the nodes are: saving a scene writes it to the others, but
// scenes that differ in it still share their graph and their structure
static void testEditorSizeIsShownNotShared()
{
    auto wide = parse (R"(<FILTERGRAPH sceneGroup="g" editorWidth="1200" editorHeight="700"><FILTER uid="2" x="0.5" y="0.4"><STATE>eq</STATE></FILTER></FILTERGRAPH>)");
    auto small = parse (R"(<FILTERGRAPH sceneGroup="g" editorWidth="600" editorHeight="450"><FILTER uid="2" x="0.5" y="0.4"><STATE>eq</STATE></FILTER></FILTERGRAPH>)");
    auto none = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4"><STATE>eq</STATE></FILTER></FILTERGRAPH>)");

    CHECK (shareGraph (*wide, *small));
    CHECK (shareGraph (*wide, *none));
    CHECK (shareStructure (*wide, *small));
    CHECK (! hasSharedChangesForTest (describeChanges (*wide, *small)));
    CHECK (createOtherScene (*wide, *small)->getIntAttribute ("editorWidth") == 1200);
    CHECK (createOtherScene (*wide, *none)->getIntAttribute ("editorHeight") == 700);
}

// A preset from before window layouts opens the windows of nodes set to open with it, and not
// those that were only open when it was saved
static void testOldPresetUpgradesToItsWindowLayout()
{
    auto old = parse (R"(<FILTERGRAPH><FILTER uid="2" openWithPreset="1" uiLastX_Normal="40"><STATE>eq</STATE></FILTER>
  <FILTER uid="3" uiopen_Normal="1" uiopen_IO="1"><STATE>comp</STATE></FILTER></FILTERGRAPH>)");
    auto upgraded = std::make_unique<juce::XmlElement> (*old);
    upgradeWindowLayout (*upgraded);

    CHECK (upgraded->getBoolAttribute (windowLayoutAttribute));
    CHECK (node (*upgraded, 2)->getBoolAttribute ("uiopen_Normal"));
    CHECK (! node (*upgraded, 2)->hasAttribute ("openWithPreset"));
    CHECK (node (*upgraded, 2)->getIntAttribute ("uiLastX_Normal") == 40);
    CHECK (! node (*upgraded, 3)->hasAttribute ("uiopen_Normal"));
    CHECK (! node (*upgraded, 3)->hasAttribute ("uiopen_IO"));
    CHECK (shareGraph (*old, *upgraded));

    // Once it has a layout, it's left as it is
    auto again = std::make_unique<juce::XmlElement> (*upgraded);
    const_cast<juce::XmlElement*> (node (*again, 3))->setAttribute ("uiopen_Normal", 1);
    upgradeWindowLayout (*again);
    CHECK (node (*again, 3)->getBoolAttribute ("uiopen_Normal"));
}

// Saving a scene keeps an older scene's windows as the layout it opened with
static void testOtherSceneFromBeforeLayoutsKeepsItsWindows()
{
    auto saved = parse (R"(<FILTERGRAPH sceneGroup="g" windowLayout="1"><FILTER uid="2" uiopen_Normal="1"><STATE>eq</STATE></FILTER></FILTERGRAPH>)");
    auto old = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" uiopen_Normal="1"><STATE>eq</STATE></FILTER>
  <FILTER uid="3" openWithPreset="1"><STATE>comp</STATE></FILTER></FILTERGRAPH>)");
    auto savedWithBoth = parse (R"(<FILTERGRAPH sceneGroup="g" windowLayout="1"><FILTER uid="2" uiopen_Normal="1"><STATE>eq</STATE></FILTER>
  <FILTER uid="3"><STATE>comp</STATE></FILTER></FILTERGRAPH>)");

    auto result = createOtherScene (*savedWithBoth, *old);
    CHECK (result->getBoolAttribute (windowLayoutAttribute));
    CHECK (! node (*result, 2)->hasAttribute ("uiopen_Normal"));
    CHECK (node (*result, 3)->getBoolAttribute ("uiopen_Normal"));
    CHECK (! node (*result, 3)->hasAttribute ("openWithPreset"));
    CHECK (shareGraph (*saved, *createOtherScene (*saved, *saved)));
}

// A plug-in window's crop is part of its layout, which each scene has its own of: not a change
// to what's shared, and kept by each scene when another's saved
static void testWindowCropIsEachScenes()
{
    auto cropped = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4" uiCropL_Normal="40" uiCropT_Normal="10" uiCropR_Normal="0" uiCropB_Normal="0"><STATE>eq</STATE></FILTER></FILTERGRAPH>)");
    auto whole = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4"><STATE>eq</STATE></FILTER></FILTERGRAPH>)");

    CHECK (shareGraph (*cropped, *whole));
    CHECK (! hasSharedChangesForTest (describeChanges (*cropped, *whole)));
    CHECK (! node (*createOtherScene (*cropped, *whole), 2)->hasAttribute ("uiCropL_Normal"));
    CHECK (node (*createOtherScene (*whole, *cropped), 2)->getIntAttribute ("uiCropL_Normal") == 40);
}

// So are its zoom, its Custom Controls and its view
static void testWindowViewIsEachScenes()
{
    auto set = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4" uiZoomW_Normal="400" uiZoomH_Normal="300" uiCompact_Normal="1" uiCompactW_Normal="200" uiCompactH_Normal="100" uiCompactCtl_Normal="a" uiCompactPrg_Normal="1" uiView_Normal="2" uiSpectrum_Normal="1"><STATE>eq</STATE></FILTER></FILTERGRAPH>)");
    auto plain = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4"><STATE>eq</STATE></FILTER></FILTERGRAPH>)");

    CHECK (shareGraph (*set, *plain));
    CHECK (shareStructure (*set, *plain));
    CHECK (! node (*createOtherScene (*set, *plain), 2)->hasAttribute ("uiCompact_Normal"));
    CHECK (node (*createOtherScene (*plain, *set), 2)->getIntAttribute ("uiView_Normal") == 2);
}

// Every property a window's arrangement is kept in, as PluginWindow.h names them, is each scene's own
static void testEveryWindowPropertyIsEachScenes()
{
    const auto source = juce::File (__FILE__).getParentDirectory().getChildFile ("../../Source/UI/PluginWindow.h").loadFileAsString();
    int found = 0;

    for (int at = source.indexOf ("\"ui"); at >= 0; at = source.indexOf (at + 1, "\"ui"))
    {
        const auto name = source.substring (at + 1, source.indexOf (at + 1, "\""));

        if (! name.endsWithChar ('_'))
            continue;

        ++found;

        if (! isWindowAttribute (name + "Normal"))
            std::printf ("Not taken as a window's: %s\n", name.toRawUTF8());

        CHECK (isWindowAttribute (name + "Normal"));
    }

    CHECK (found >= 20);
}

// The time signature is each scene's own too, and none is 4/4
static void testTimeSignatureIsEachScenes()
{
    auto waltz = parse (R"(<FILTERGRAPH sceneGroup="g" timeSignature="3/4"><FILTER uid="2" x="0.5" y="0.4"><STATE>eq</STATE></FILTER></FILTERGRAPH>)");
    auto jig = parse (R"(<FILTERGRAPH sceneGroup="g" timeSignature="6/8"><FILTER uid="2" x="0.5" y="0.4"><STATE>eq</STATE></FILTER></FILTERGRAPH>)");
    auto none = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4"><STATE>eq</STATE></FILTER></FILTERGRAPH>)");

    CHECK (shareGraph (*waltz, *jig));
    CHECK (shareGraph (*waltz, *none));
    CHECK (createOtherScene (*waltz, *jig)->getStringAttribute ("timeSignature") == "6/8");
    CHECK (! createOtherScene (*waltz, *none)->hasAttribute ("timeSignature"));
    CHECK (! hasSharedChangesForTest (describeChanges (*waltz, *jig)));
}

// The same structure, whatever the plug-ins' state, but not with a node, connection or layout changed
static void testShareStructureIgnoresState()
{
    auto a = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4"><STATE>piano-A</STATE><LAYOUT>2</LAYOUT></FILTER>
  <CONNECTION srcFilter="2" srcChannel="0" dstFilter="9" dstChannel="0"/></FILTERGRAPH>)");
    auto b = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4"><STATE>piano-B</STATE><LAYOUT>2</LAYOUT></FILTER>
  <CONNECTION srcFilter="2" srcChannel="0" dstFilter="9" dstChannel="0"/></FILTERGRAPH>)");
    auto otherConnection = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4"><STATE>piano-A</STATE><LAYOUT>2</LAYOUT></FILTER>
  <CONNECTION srcFilter="2" srcChannel="1" dstFilter="9" dstChannel="0"/></FILTERGRAPH>)");
    auto otherLayout = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4"><STATE>piano-A</STATE><LAYOUT>4</LAYOUT></FILTER>
  <CONNECTION srcFilter="2" srcChannel="0" dstFilter="9" dstChannel="0"/></FILTERGRAPH>)");

    CHECK (! shareGraph (*a, *b));
    CHECK (shareStructure (*a, *b));
    CHECK (! shareStructure (*a, *otherConnection));
    CHECK (! shareStructure (*a, *otherLayout));

    // Moved or renamed, which a switch sets as the scene has it
    auto moved = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.9" y="0.1" customNodeName="Keys"><STATE>piano-A</STATE><LAYOUT>2</LAYOUT></FILTER>
  <CONNECTION srcFilter="2" srcChannel="0" dstFilter="9" dstChannel="0"/></FILTERGRAPH>)");
    CHECK (shareStructure (*a, *moved));
    CHECK (! shareGraph (*a, *moved));

    // Hidden from the menu bar panel, which a switch sets as the scene has it too
    auto hidden = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4" hiddenFromPanel="1"><STATE>piano-A</STATE><LAYOUT>2</LAYOUT></FILTER>
  <CONNECTION srcFilter="2" srcChannel="0" dstFilter="9" dstChannel="0"/></FILTERGRAPH>)");
    CHECK (shareStructure (*a, *hidden));
}

// A plug-in updated since the scene was saved is the same plug-in
static void testPluginVersionIsIgnored()
{
    auto saved = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4"><PLUGIN name="Some Instrument" format="AudioUnit" version="9.3.0"/><STATE>p</STATE></FILTER></FILTERGRAPH>)");
    auto live = parse (R"(<FILTERGRAPH sceneGroup="g"><FILTER uid="2" x="0.5" y="0.4"><PLUGIN name="Some Instrument" format="AudioUnit" version="9.3.1"/><STATE>p</STATE></FILTER></FILTERGRAPH>)");

    CHECK (shareGraph (*live, *saved));
    CHECK (shareStructure (*live, *saved));
    CHECK (describeChanges (*live, *saved).changedNodes.isEmpty());
}

static void testSaveThatWouldLosePlugins()
{
    using Curve::Scenes::SaveCheck;
    using Curve::Scenes::checkSave;

    CHECK (checkSave (false, false, true) == SaveCheck::complete); // everything loaded: saves over the preset
    CHECK (checkSave (false, true, true) == SaveCheck::removesPlugins); // a plug-in missing: saving over the preset would lose it
    CHECK (checkSave (false, true, false) == SaveCheck::complete); // a plug-in missing: a new preset loses nothing
    CHECK (checkSave (true, false, true) == SaveCheck::stillLoading); // still loading: not over the preset
    CHECK (checkSave (true, true, false) == SaveCheck::stillLoading); // still loading: nor as a new one
}

// A mapping reaches as far as it did when it was saved, where its parameter's range has grown since
static void testOldMidiMappingsKeepTheirRange()
{
    const juce::String graph (R"(<FILTERGRAPH><FILTER uid="2"><PLUGIN format="Internal" file="IR Loader"/></FILTER>
  <FILTER uid="3"><PLUGIN format="Internal" file="Compressor"/></FILTER><FILTER uid="4"><PLUGIN format="VST3" file="IR Loader"/></FILTER>
  <MIDIMAPPINGS><MAPPING target="parameter" node="2" paramID="level"/><MAPPING target="parameter" node="2" paramID="level" min="0.5" max="0.75"/>
  <MAPPING target="parameter" node="2" paramID="mix"/><MAPPING target="parameter" node="3" paramID="model"/>
  <MAPPING target="parameter" node="4" paramID="level"/><MAPPING target="bypass" node="2"/></MIDIMAPPINGS></FILTERGRAPH>)");
    const auto old = parse (graph.toRawUTF8());
    auto upgraded = std::make_unique<juce::XmlElement> (*old);
    upgradeMidiMappings (*upgraded);
    const auto* mappings = upgraded->getChildByName ("MIDIMAPPINGS");
    const auto range = [&mappings] (int i)
    {
        const auto* m = mappings->getChildElement (i);
        return juce::String (m->getDoubleAttribute ("min", 0.0), 3) + " " + juce::String (m->getDoubleAttribute ("max", 1.0), 3);
    };

    CHECK (range (0) == "0.250 0.750");     // -24 to 24 dB, of -48 to 48
    CHECK (range (1) == "0.500 0.625");     // 0 to 12 dB
    CHECK (range (2) == "0.000 1.000");
    CHECK (range (3) == "0.000 0.500");     // the first four models, of seven
    CHECK (range (4) == "0.000 1.000");     // someone else's plug-in
    CHECK (! mappings->getChildElement (5)->hasAttribute ("min"));

    // Only once, and a scene from before still shares its graph with one from after
    auto again = std::make_unique<juce::XmlElement> (*upgraded);
    upgradeMidiMappings (*again);
    CHECK (again->isEquivalentTo (upgraded.get(), true));
    CHECK (shareGraph (*old, *upgraded));
    CHECK (shareStructure (*old, *upgraded));
    CHECK (! describeChanges (*upgraded, *old).midiMappingsChanged);

    // From between two changes, only what changed after it
    const auto between = parse (R"(<FILTERGRAPH><FILTER uid="2"><PLUGIN format="Internal" file="IR Loader"/></FILTER>
  <FILTER uid="3"><PLUGIN format="Internal" file="Guitar Amp"/></FILTER>
  <MIDIMAPPINGS ranges="1"><MAPPING target="parameter" node="2" paramID="level"/><MAPPING target="parameter" node="3" paramID="model"/></MIDIMAPPINGS></FILTERGRAPH>)");
    upgradeMidiMappings (*between);
    mappings = between->getChildByName ("MIDIMAPPINGS");
    CHECK (range (0) == "0.000 1.000");
    CHECK (range (1) == "0.000 0.750");     // the first four models, of five
    CHECK (mappings->getIntAttribute (mappingRangesAttribute) == mappingRangesVersion);
}

// A node's state, as AudioProcessor::copyXmlToBinary() makes it
static juce::String toState (const juce::String& xml)
{
    juce::MemoryBlock block;
    {
        juce::MemoryOutputStream out (block, false);
        out.writeInt (0x21324356);
        out.writeInt ((int) xml.getNumBytesAsUTF8());
        out.write (xml.toRawUTF8(), xml.getNumBytesAsUTF8() + 1);
    }
    return block.toBase64Encoding();
}

static juce::String fromState (const juce::XmlElement& graph, int uid)
{
    juce::MemoryBlock block;
    CHECK (block.fromBase64Encoding (node (graph, uid)->getChildByName ("STATE")->getAllSubText()));
    return juce::String::fromUTF8 (static_cast<const char*> (block.getData()) + 8, (int) block.getSize() - 8);
}

// Files in the home folder lose the user's name as a preset's read, without it counting as a change
static void testOldFilePathsLoseTheHomeFolder()
{
    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName();
    const auto graph = [] (const juce::String& ir, const juce::String& player, const juce::String& theirs)
    {
        return parse (("<FILTERGRAPH sceneGroup=\"g\"><FILTER uid=\"2\"><PLUGIN format=\"Internal\" file=\"IR Loader\"/><STATE>" + toState (ir)
                       + "</STATE></FILTER><FILTER uid=\"3\" varyByScene=\"1\"><PLUGIN format=\"Internal\" file=\"Player\"/><STATE>" + toState (player)
                       + "</STATE></FILTER><FILTER uid=\"4\"><PLUGIN format=\"VST3\" file=\"IR Loader\"/><STATE>" + toState (theirs) + "</STATE></FILTER></FILTERGRAPH>").toRawUTF8());
    };
    const auto ir = [] (const juce::String& file) { return "<IR_LOADER_SETTINGS file=\"" + file + "\" mix=\"40.0\"/>"; };
    const auto player = [] (const juce::String& a) { return "<PLAYER track=\"1\"><FILE path=\"" + a + "\"/><FILE path=\"/Volumes/Disk/b.wav\"/></PLAYER>"; };

    const auto old = graph (ir (home + "/IRs/caf\xc3\xa9 &amp; bar.wav"), player (home + "/a.wav"), ir (home + "/x.wav"));
    auto upgraded = std::make_unique<juce::XmlElement> (*old);
    upgradeFilePaths (*upgraded);

    CHECK (fromState (*upgraded, 2).contains ("file=\"~/IRs/caf") && fromState (*upgraded, 2).contains ("mix=\"40.0\"") && ! fromState (*upgraded, 2).contains (home));
    CHECK (fromState (*upgraded, 3).contains ("path=\"~/a.wav\"") && fromState (*upgraded, 3).contains ("path=\"/Volumes/Disk/b.wav\""));
    CHECK (fromState (*upgraded, 4) == fromState (*old, 4));     // someone else's plug-in

    auto again = std::make_unique<juce::XmlElement> (*upgraded);
    upgradeFilePaths (*again);
    CHECK (again->isEquivalentTo (upgraded.get(), true));

    CHECK (shareGraph (*old, *upgraded));
    CHECK (! describeChanges (*upgraded, *old).changesSound());
    CHECK (describeChanges (*upgraded, *old).changedNodes.isEmpty());
    CHECK (! fromState (*createOtherScene (*upgraded, *old), 3).contains (home));     // its own state too

    // The home folder itself, as a Loop Player's browser can have, but not one that starts the same
    const auto folder = [&] (const juce::String& root)
    {
        auto g = parse (("<FILTERGRAPH><FILTER uid=\"2\"><PLUGIN format=\"Internal\" file=\"LoopPlayer\"/><STATE>"
                         + toState ("<LOOPPLAYER><BROWSER root=\"" + root + "\"/></LOOPPLAYER>") + "</STATE></FILTER></FILTERGRAPH>").toRawUTF8());
        upgradeFilePaths (*g);
        return fromState (*g, 2);
    };
    CHECK (folder (home).contains ("root=\"~\""));
    CHECK (folder (home + "2").contains ("root=\"" + home + "2\""));

    // Another file is still a change
    CHECK (! shareGraph (*graph (ir (home + "/other.wav"), player (home + "/a.wav"), ir (home + "/x.wav")), *upgraded));

    // Not a state of ours, or damaged: left alone
    auto damaged = parse ("<FILTERGRAPH><FILTER uid=\"2\"><PLUGIN format=\"Internal\" file=\"Player\"/><STATE>4.abcd</STATE></FILTER></FILTERGRAPH>");
    upgradeFilePaths (*damaged);
    CHECK (node (*damaged, 2)->getChildByName ("STATE")->getAllSubText() == "4.abcd");
}

int main()
{
    testOldFilePathsLoseTheHomeFolder();
    testVaryingNodeWithoutStateKeepsNone();
    testVaryingNodeGetsOwnStateWhenSavedHasNone();
    testPluginDescriptionTimesAreIgnored();
    testBypassOnlyChangesNothingShared();
    testVaryingStateIsNotAChange();
    testSharedSettingChangeIsNamed();
    testAddedRemovedAndConnectionsAreDescribed();
    testMovingANodeIsNotAChange();
    testScenesShareGraph();
    testDifferentSharedStateDoesNotShare();
    testDifferentConnectionsDoNotShare();
    testSharedChangeReachesOtherScene();
    testNewNodeIsBypassedInOtherScenes();
    testRemovedNodeIsRemovedEverywhere();
    testNewlyVaryingNodeKeepsEachScenesState();
    testNoLongerVaryingNodeTakesSavedState();
    testRoundTripThroughFileText();
    testAudioDeviceChannelsAreEachScenes();
    testConnectionToAudioDeviceIsStillAChange();
    testPluginWindowsAreEachScenes();
    testNewIONodeIsNotBypassed();
    testMidiMappingChangeIsDescribed();
    testMuteIsEachScenes();
    testChangedStateIsNamedByUID();
    testOpenWithPresetIsEachScenes();
    testTempoIsEachScenes();
    testEditorSizeIsShownNotShared();
    testOldPresetUpgradesToItsWindowLayout();
    testOtherSceneFromBeforeLayoutsKeepsItsWindows();
    testTimeSignatureIsEachScenes();
    testWindowCropIsEachScenes();
    testWindowViewIsEachScenes();
    testEveryWindowPropertyIsEachScenes();
    testShareStructureIgnoresState();
    testPluginVersionIsIgnored();
    testSaveThatWouldLosePlugins();
    testOldMidiMappingsKeepTheirRange();

    if (failures == 0)
        std::printf ("All preset scene tests passed\n");

    return failures == 0 ? 0 : 1;
}
