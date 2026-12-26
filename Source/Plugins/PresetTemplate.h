#pragma once

namespace Curve
{

/** What a new preset starts with (see PluginGraph::newDocument()). */
enum class PresetTemplate
{
    blank,          // Audio Input, Interface Loopback (In) and Audio Output, not connected
    withMaster,     // the same, with Master in Audio Output's place
    systemSoundEQ   // Interface Loopback (In) through Apple's Parametric EQ to Audio Output
};

} // namespace Curve
