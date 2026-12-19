// Tests SessionRecoveryCore: what Curve does at launch with unsaved changes it kept.

#include "SessionRecoveryCore.h"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

static int failures = 0;

static void expect (bool ok, const char* what)
{
    if (! ok)
    {
        std::printf ("FAILED: %s\n", what);
        ++failures;
    }
}

int main()
{
    using namespace SessionRecoveryCore;

    // Kept on quit, nothing else going on: restored without asking
    Launch quit;
    quit.keepOnQuit = true;
    quit.hasKeptChanges = true;
    quit.keptForPresetToOpen = true;
    quit.onSameInterface = true;
    expect (decide (quit).action == Action::restore, "restored after a clean quit");

    // Both settings off: as before, even with changes kept from when they were on, or a crash
    for (bool clean : { true, false })
    {
        auto off = quit;
        off.keepOnQuit = false;
        off.lastShutdownClean = clean;
        off.isOpeningRequestedFile = true;
        expect (decide (off).action == Action::openAsBefore, "both off opens as before");
    }

    // Nothing kept: as before
    {
        auto none = quit;
        none.hasKeptChanges = false;
        none.lastShutdownClean = false;
        expect (decide (none).action == Action::openAsBefore, "nothing kept opens as before");
    }

    // Only saving for crashes is enough
    {
        auto crashOnly = quit;
        crashOnly.keepOnQuit = false;
        crashOnly.saveForCrashes = true;
        crashOnly.lastShutdownClean = false;
        const auto d = decide (crashOnly);
        expect (d.action == Action::ask && d.reason == Reason::didntShutDownCleanly, "after a crash, asks");
    }

    // A crash, perhaps from a plug-in's state: asks, never restores without asking
    {
        auto crash = quit;
        crash.lastShutdownClean = false;
        expect (decide (crash).action == Action::ask, "unclean shutdown asks");

        // Said first, with its warning and its offer not to open a preset, whatever else is so
        crash.isOpeningRequestedFile = true;
        expect (decide (crash).reason == Reason::didntShutDownCleanly, "a crash is said before a requested file");

        crash.isOpeningRequestedFile = false;
        crash.isOpeningInterfaceDefault = true;
        expect (decide (crash).reason == Reason::didntShutDownCleanly, "a crash is said before another interface's default");
    }

    // Asked to open another preset
    {
        auto requested = quit;
        requested.isOpeningRequestedFile = true;
        requested.keptForPresetToOpen = false;
        expect (decide (requested).reason == Reason::requestedFile, "requested file asks");

        requested.keptForPresetToOpen = true;
        expect (decide (requested).action == Action::restore, "requested file that they're for restores");
    }

    // The interface's default preset at launch
    {
        auto def = quit;
        def.isOpeningInterfaceDefault = true;
        def.keptForPresetToOpen = false;

        def.onSameInterface = true;
        expect (decide (def).action == Action::restore, "same interface: moved off its default, so restored");

        def.onSameInterface = false;
        expect (decide (def).reason == Reason::interfaceDefault, "another interface's default asks");

        def.keptForPresetToOpen = true;
        expect (decide (def).action == Action::restore, "kept for the default itself restores");
    }

    // Preset changed since: asks rather than restoring over it
    {
        auto changed = quit;
        changed.presetChangedSince = true;
        expect (decide (changed).reason == Reason::presetChanged, "preset changed since asks");
    }

    // Changes kept to the master: decided on their own
    {
        auto master = quit;
        master.hasKeptMasterChanges = true;
        expect (decide (master).masterAction == Action::restore, "master restored after a clean quit");

        // Nothing kept to the preset: the master's are still restored, the preset opened as before
        master.hasKeptChanges = false;
        expect (decide (master).action == Action::openAsBefore && decide (master).masterAction == Action::restore,
                "master alone restored, preset opened as before");

        // Another preset asked for doesn't concern the master
        master.hasKeptChanges = true;
        master.isOpeningRequestedFile = true;
        master.keptForPresetToOpen = false;
        expect (decide (master).reason == Reason::requestedFile && decide (master).masterAction == Action::restore,
                "requested file asks about the preset only");

        master.isOpeningRequestedFile = false;
        master.keptForPresetToOpen = true;
        master.masterPresetChangedSince = true;
        expect (decide (master).action == Action::restore
                    && decide (master).masterAction == Action::ask && decide (master).masterReason == Reason::masterPresetChanged,
                "master preset changed since asks about the master only");

        master.lastShutdownClean = false;
        expect (decide (master).masterReason == Reason::didntShutDownCleanly, "after a crash, asks about the master");

        master.hasKeptMasterChanges = false;
        expect (decide (master).masterAction == Action::openAsBefore, "no master changes kept");

        master.hasKeptMasterChanges = true;
        master.keepOnQuit = false;
        expect (decide (master).masterAction == Action::openAsBefore, "both off leaves the master as before");
    }

    if (failures == 0)
        std::printf ("All session recovery tests passed\n");

    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
