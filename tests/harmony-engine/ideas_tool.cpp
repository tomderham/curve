// Prints the ideas for requests on stdin, one a line: genre|near|richness|beats a bar|tonic|mode|root,quality,beats;...
// For comparing the engine with the prototype it was made from.
#include "../../Source/Plugins/HarmonyEngine.h"
#include <fstream>
#include <iostream>
#include <sstream>

using namespace Harmony;

int main (int argc, char** argv)
{
    std::ifstream in (argc > 1 ? argv[1] : "");
    std::stringstream text;
    text << in.rdbuf();
    Data data;
    if (! data.read (text.str())) { std::cerr << "can't read the data\n"; return 1; }
    Engine engine (data);

    for (std::string line; std::getline (std::cin, line);)
    {
        const auto f = splitText (line, '|');
        Request r;
        r.genre = f[0];
        r.near = f[1] == "familiar" ? Near::familiar : f[1] == "surprising" ? Near::surprising : Near::mixed;
        r.richness = std::atof (f[2].c_str());
        r.beatsPerBar = std::atof (f[3].c_str());
        r.home.tonic = std::atoi (f[4].c_str());
        for (int m = 0; m < 8; ++m) if (f[5] == nameOf ((Mode) m)) r.home.mode = (Mode) m;
        for (const auto& c : splitText (f[6], ';')) { const auto p = splitText (c, ','); r.loop.push_back ({ std::atoi (p[0].c_str()), qualityFrom (p[1]), std::atof (p[2].c_str()) }); }
        r.wanted = { 3, 3, 3 };
        if (f.size() > 7) { const auto w = splitText (f[7], ','); for (size_t i = 0; i < 3; ++i) r.wanted[i] = std::atoi (w[i].c_str()); }
        std::printf ("# %s\n", line.c_str());
        for (const auto& i : engine.ideas (r))
        {
            std::printf ("%s|%s|%s|%s|", i.kind == Kind::color ? "Color" : i.kind == Kind::swap ? "Swap" : "Go", i.family.c_str(), i.title.c_str(), i.why.c_str());
            for (size_t k = 0; k < i.prog.size(); ++k)
                std::printf ("%s(%g%s)%d,%d,%d,%d ", nameOf (i.prog[k], i.home).c_str(), i.prog[k].beats, i.prog[k].isNew ? "*" : "", i.shapes[k][0], i.shapes[k][1], i.shapes[k][2], i.shapes[k][3]);
            std::printf ("|");
            for (const auto& c : i.lead) std::printf ("%s ", nameOf (c, i.home).c_str());
            std::printf ("|%.2f|%.6f\n", i.far, i.score);
        }
    }
    return 0;
}
