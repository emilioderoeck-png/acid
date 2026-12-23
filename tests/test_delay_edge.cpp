// A delay read that lands a hair before position 0 is wrapped by adding the length of the line. In single precision that
// sum can round up to the length itself, one past the end. Built with -fsanitize=address, any such read stops the test.
#include "DspUtil.h"
#include "Fx.h"
#include "Filters.h"
#include <cstdio>
#include <cmath>

int main()
{
    int bad = 0; float sum = 0.0f;
    // the ping-pong delay, held at delays that end just above a whole number of samples
    for (float frac : { 0.0005f, 0.002f, 0.005f, 0.0075f })
        for (int n : { 11, 900, 1500 })
        {
            dsp::PingPongDelay d; d.prepare (48000.0); d.setParams ((float) n + frac, 0.5f, 8000.0f, 0.5f); d.snap();
            for (int i = 0; i < 200000; ++i) { float l = i == 0 ? 1.0f : 0.0f, r = l; d.process (l, r); if (! std::isfinite (l + r)) ++bad; sum += l; }
        }
    // the effects' delay line, over many lengths
    for (int size : { 9, 1000, 3208, 48000, 96001 })
    {
        dsp::fx::DelayLine line; line.init (size);
        for (int i = 0; i < 2 * line.size; ++i)
        {
            line.write (0.25f);
            for (float eps : { 1.0e-7f, 1.0e-5f, 1.0e-4f, 1.0e-3f, 4.0e-3f }) { const float v = line.read ((float) line.pos + eps); if (! std::isfinite (v)) ++bad; sum += v; }
        }
    }
    std::printf ("delay edges: %d bad values (%g)\n", bad, (double) sum);
    return bad ? 1 : 0;
}
