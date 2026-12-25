// Renders one HeatField frame to raw RGBA.  usage: fluid_dump loud|silent|soft time w h out.rgba
#include "../Source/UI/HeatField.h"
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <cstring>
int main (int argc, char** argv)
{
    if (argc < 6) return 1;
    const double t = atof (argv[2]); const int w = atoi (argv[3]), h = atoi (argv[4]);
    float band[32] = {};
    const bool silent = ! std::strcmp (argv[1], "silent");
    const float gain = ! std::strcmp (argv[1], "soft") ? 0.40f : ! std::strcmp (argv[1], "mid") ? 0.62f : 1.f;
    if (! silent)
        for (int i = 0; i < 32; ++i)      // an open "ah": pitch, F1 700, F2 1150, F3 2700
        {
            const float f = 110.f * std::pow (9500.f / 110.f, i / 31.f), o = std::log2 (f);
            auto pk = [o] (float fc, float wd, float a) { const float d = (o - std::log2 (fc)) / wd; return a * std::exp (-d * d); };
            float v = 0.20f * (1.f - i / 40.f) + pk (220, .40f, .62f) + pk (700, .34f, .95f) + pk (1150, .26f, .80f) + pk (2700, .30f, .72f) + pk (6500, .6f, .22f);
            band[i] = std::min (1.f, v) * gain;
        }
    HeatField hf; std::vector<uint8_t> px ((size_t) w * h * 4);
    for (int i = 0; i < 30; ++i) hf.render (px.data(), w, h, w * 4, band, t - (29 - i) / 30.0);
    auto now = [] { timespec ts; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &ts); return ts.tv_sec * 1e3 + ts.tv_nsec * 1e-6; };
    const double a = now();
    for (int i = 0; i < 200; ++i) hf.render (px.data(), w, h, w * 4, band, t);
    std::printf ("%s: %.2f ms CPU/frame at %dx%d\n", argv[1], (now() - a) / 200.0, w, h);
    FILE* f = std::fopen (argv[5], "wb"); std::fwrite (px.data(), 1, px.size(), f); std::fclose (f);
}
