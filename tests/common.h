#pragma once
#include "../Source/DSP/VisorEngine.h"
#include "../Source/DSP/VisorPresets.h"
#include "voice.h"
#include <memory>

struct Out { tv::Buf l, r; };
// Renders mono input through a fresh engine while the song plays at 120 bpm.
inline Out run(const VisorParams& p, const tv::Buf& in, double fs = 48000, int block = 256, bool playing = true) {
  auto e = std::make_unique<VisorEngine>();
  e->prepare(fs, block);
  Out o; o.l.resize(in.size()); o.r.resize(in.size());
  double ppq = 0;
  for (size_t i = 0; i < in.size(); i += (size_t)block) {
    const int n = (int)std::min<size_t>((size_t)block, in.size() - i);
    e->setParams(p); e->setTransport(playing, ppq, 120, 4);
    e->process(in.data() + i, in.data() + i, o.l.data() + i, o.r.data() + i, n);
    ppq += n * 2.0 / fs;
  }
  return o;
}
