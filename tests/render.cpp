// Renders demo files (speech then singing):  render [outdir] [presetNumber... (1-based)] [--chords]
#include "common.h"
#include <cstring>

int main(int argc, char** argv) {
  std::string dir = argc > 1 ? argv[1] : "art";
  std::vector<int> which; int mode = 0;
  for (int i = 2; i < argc; ++i) { if (!std::strcmp(argv[i], "--chords")) mode = 1; else which.push_back(std::atoi(argv[i])); }
  if (which.empty()) which = {1, 2, 3, 8};
  tv::Buf in = tv::speech(48000); tv::Buf s = tv::singing(5.5); in.insert(in.end(), s.begin(), s.end());
  in.resize(in.size() + 48000, 0.f);
  tv::writeWav(dir + "/demo_input.wav", in, in, 48000);
  for (int k : which) {
    if (k < 1 || k > numVisorPresets) continue;
    VisorParams p = visorPresets[k - 1].p;
    p.noteMode = mode >= 0 ? mode : 0;
    // demos: the chord presets play the default pads, the others follow the voice
    if (std::string(visorPresets[k - 1].group) == "Chords") p.noteMode = 1;
    Out o = run(p, in);
    std::string name = visorPresets[k - 1].name; for (char& c : name) if (c == ' ') c = '_';
    tv::writeWav(dir + "/demo_" + name + ".wav", o.l, o.r, 48000);
    std::printf("%s\n", (dir + "/demo_" + name + ".wav").c_str());
  }
}
