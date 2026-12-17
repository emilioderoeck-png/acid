#pragma once
#include <deque>
#include <map>
#include "Monsters.h"

// ACIDsquared only. ASSISTANT: the character of the chosen theme walks to the exit hatch in the floor of its stage, the hatch slides
// open, and it goes out and wanders over the synth, turning knobs, stomping on buttons, switching pages and dancing to the music.
// When the mode is switched off it puts every knob back, walks home through the hatch and the hatch closes.
//
// It is one transparent layer over the whole editor that never takes a click. It finds the controls through two hooks that the editor
// provides, and moves them through the same parameters your mouse does (with host gestures, so they follow the automation rules of the
// host). Anything that changes the pitch (octave, semitone, fine, tuning, pitch envelope, a matrix or macro that routes into pitch,
// the pitch LFO), the output level, the chord switch, the sequencer and the generator are never touched.
namespace Assistant
{
    enum Kind { kKnob = 0, kToggle, kBar };

    struct Target
    {
        juce::Rectangle<int> b;        // the whole widget, in editor coordinates
        juce::Point<int> aim;          // where the hand goes
        int param = -1;
        int kind = kKnob;
    };

    // ------------------------------------------------------------------------------------------ what it may touch
    inline bool pitchLike (int p)
    {
        switch (p)
        {
            case O1_OCT: case O1_SEMI: case O1_FINE: case O2_OCT: case O2_SEMI: case O2_FINE: case O3_OCT: case O3_SEMI: case O3_FINE:
            case SMP_ROOT: case SMP_SEMI: case SMP_FINE: case TUNING: case PENV_AMT: case PENV_TIME:
                return true;
            default:
                return false;
        }
    }

    // never: pitch, level, the chord switch, the sequencer, the generator and the randomiser
    inline bool neverTouch (int p)
    {
        return pitchLike (p) || p == VOLUME || p == POLY || p == RAND_AMT || (p >= SEQ_ON && p <= GEN_RANGE);
    }

    // may it be touched right now? (depends on what the modulation matrix and the LFOs are routed to)
    inline bool mayTouch (int p, const std::function<float (int)>& real)
    {
        if (neverTouch (p)) return false;
        if (p == L1_DEPTH && juce::roundToInt (real (L1_DEST)) == 2) return false;          // the LFO is on pitch: vibrato depth
        if (p == L2_DEPTH && juce::roundToInt (real (L2_DEST)) == 2) return false;
        for (int s = 0; s < kNumMatrixSlots; ++s)
        {
            const int src = juce::roundToInt (real (MX1_SRC + 3 * s));
            const int dst = juce::roundToInt (real (MX1_DST + 3 * s));
            if (src <= 0 || dst <= 0 || dst > kMappableCount) continue;
            if (! neverTouch (kMappable[dst - 1])) continue;                                // only the routes into pitch or level matter
            if (p == MX1_AMT + 3 * s) return false;                                         // the amount of that route
            if (src >= 1 && src <= kNumMacros && p == MACRO1 + (src - 1)) return false;    // a macro that drives it
            if (src >= 1 + kNumMacros && src - 1 - kNumMacros < kMappableCount && kMappable[src - 1 - kNumMacros] == p) return false;
        }
        return true;
    }

    // ------------------------------------------------------------------------------------------ the layer
    class Layer : public juce::Component
    {
    public:
        // ---- hooks (set by the editor)
        std::function<std::vector<Target>()> findTargets;
        std::function<float (int)> getNorm, getReal;
        std::function<void (int, float)> setNorm;
        std::function<void (int, bool)> gesture;                    // begin (true) / end (false) a gesture on a parameter
        std::function<juce::String (int, float)> textOf;            // "CUTOFF  3.2 kHz"
        std::function<void (int)> clickTab;
        std::function<void (bool)> onAway;                          // the stage hides or shows its own character
        std::function<void (float, int)> onPlace;                   // put the stage's character back at this x (stage coordinates) and facing
        std::function<float()> monsterX;
        std::function<int()> monsterFacing;

        Layer()
        {
            setInterceptsMouseClicks (false, false);
            setOpaque (false);
        }

        void setTheme (int i)
        {
            theme = i;
            for (auto& row : imgs) for (auto& im : row) im = juce::Image();
            if (i >= 0 && i < Monsters::kFirstGiant)
                for (int pose = 0; pose < 2; ++pose)
                    for (int gl = 0; gl < 5; ++gl)
                        imgs[(size_t) pose][(size_t) gl] = Monsters::render (i, false, 1u, kScale, pose != 0, false, (float) gl * 0.25f);
        }

        void setStageRect (juce::Rectangle<int> r) { stageRect = r; }
        void setTabRects (std::vector<juce::Rectangle<int>> r) { tabRects = std::move (r); }
        bool isOut() const { return mode == Out; }
        bool isBusy() const { return mode != Off; }

        // switch the mode on or off (the editor calls this whenever the setting or the character changes)
        void setWanted (bool w, bool instant = false)
        {
            w = w && theme >= 0 && theme < Monsters::kFirstGiant;
            const bool on = mode == Intro || mode == Out;
            if (w == on) return;
            doorMoving = false;
            cancelAction();
            queue.clear();
            if (w)
            {
                if (instant)                                                  // the window was reopened with the mode already on
                {
                    hatch = 1.0f; door = 0.0f;
                    mode = Out;
                    if (onAway) onAway (true);
                    C = {};
                    C.out = true;
                    C.x = (float) hatchX(); C.y = (float) floorY() + 52.0f; C.size = 1.0f;
                    return;
                }
                mode = Intro;
                C = {};
                push (Step::make (Step::HatchFade, 1.0f, 0.4f));
                push (Step::make (Step::Wait, 1.3f));
                push (Step::make (Step::TakeOver));
                push (Step::make (Step::Walk, (float) hatchX(), (float) floorY(), 55.0f));
                push (Step::make (Step::Wait, 0.25f));
                push (Step::make (Step::DoorMove, 1.0f, 0.5f));
                auto o = Step::make (Step::Stroll, (float) hatchX(), (float) floorY() + 52.0f, 0.9f);
                o.i = 1;
                push (o);
                push (Step::make (Step::DoorMove, 0.0f, 0.5f));
                push (Step::make (Step::SetMode, (float) Out));
            }
            else if (! C.out)                                                 // still inside: the hatch just goes away again
            {
                mode = Outro;
                push (Step::make (Step::HatchFade, 0.0f, 0.4f));
                push (Step::make (Step::SetMode, (float) Off));
            }
            else
            {
                mode = Outro;
                push (Step::make (Step::Restore));
                push (Step::make (Step::Walk, (float) hatchX(), (float) floorY() + 52.0f, 130.0f));
                push (Step::make (Step::Wait, 0.15f));
                push (Step::make (Step::DoorMove, 1.0f, 0.5f));
                auto i = Step::make (Step::Stroll, (float) hatchX(), (float) floorY(), 0.9f);
                i.i = 2;
                push (i);
                push (Step::make (Step::GiveBack));
                push (Step::make (Step::DoorMove, 0.0f, 0.5f));
                push (Step::make (Step::HatchFade, 0.0f, 0.4f));
                push (Step::make (Step::SetMode, (float) Off));
            }
        }

        // a page switch or a resize moves the controls: stop whatever was aimed at one
        void pageChanged()
        {
            if (mode != Out || ignorePage) return;
            cancelAction();
            queue.clear();
            pause = 0.3f;
        }

        // the window is closing: put the knobs back at once
        void restoreNow()
        {
            cancelAction();
            for (auto& kv : touched)
                if (std::abs (getNorm (kv.first) - kv.second.last) < 0.003f)
                {
                    gesture (kv.first, true);
                    setNorm (kv.first, kv.second.orig);
                    gesture (kv.first, false);
                }
            touched.clear();
            tweens.clear();
        }

        // ~30 times a second, from the editor
        void update (float level, float hit)
        {
            if (mode == Off && ! shownAnything()) return;
            constexpr float dt = 1.0f / 30.0f;
            time += dt;
            lvl = level; hitE = hit;
            const int gs = (int) std::lround (juce::jlimit (0.0f, 1.0f, juce::jmax (level, hit)) * 4.0f);
            glowStep = gs;

            // someone is dragging a control: keep out of the way
            auto ms = juce::Desktop::getInstance().getMainMouseSource();
            const bool userBusy = ms.isDragging() && getScreenBounds().contains (ms.getScreenPosition().toInt());
            if (userBusy && mode == Out)
            {
                cancelAction();
                queue.clear();
                pause = 2.0f;
            }

            runTweens (dt);

            if (! queue.empty())
            {
                if (run (queue.front(), dt)) queue.pop_front();
            }
            else if (mode == Out)
            {
                if (pause > 0.0f) pause -= dt;
                else brain();
            }

            // blinking, and the second picture while walking
            pose = C.walking ? ((int) (C.ph / 3.14159f) % 2 == 0) : (std::fmod (time, 3.7f) < 0.16f);
            C.walking = false;
            repaintDirty();
        }

        void paint (juce::Graphics& g) override
        {
            if (mode == Off && ! shownAnything()) return;
            drawHatch (g);
            if (C.out)
            {
                drawFocus (g);
                drawChar (g);
            }
        }

    private:
        static constexpr int kScale = 2;
        static constexpr int kHatchW = 112;
        static constexpr int kImg = Monsters::N * kScale + 2 * Monsters::kPad;       // the sprite image is square
        enum Mode { Off = 0, Intro, Out, Outro };

        struct Step
        {
            enum T { Wait, HatchFade, DoorMove, TakeOver, Stroll, Walk, Turn, PressParam, PressTab, Dance, SetMode, Restore, GiveBack };
            T type = Wait;
            float a = 0, b = 0, c = 0, d = 0;
            int i = 0, face = 1;
            juce::Point<int> aim;
            float t = 0, from = 0, fx = 0, fy = 0;
            bool started = false, fired = false;
            static Step make (T ty, float a = 0, float b = 0, float c = 0, float d = 0) { Step s; s.type = ty; s.a = a; s.b = b; s.c = c; s.d = d; return s; }
        };
                struct Touched { float orig, last; };
        struct Tween { int param; float from, to; };
        struct Char
        {
            float x = 0, y = 0, z = 0, rot = 0, sq = 0, ph = 0, size = 1;
            int face = 1;
            bool out = false, walking = false;
        };

        void push (Step s) { queue.push_back (std::move (s)); }
        int floorY() const { return stageRect.getBottom() - 8; }
        int hatchX() const { return stageRect.getCentreX(); }
        juce::Rectangle<int> hatchRect() const { return juce::Rectangle<int> (hatchX() - kHatchW / 2, stageRect.getBottom() - 15, kHatchW, 15); }
        bool shownAnything() const { return hatch > 0.0f || C.out; }

        // ---------------------------------------------------------------------------- what to do next
        void brain()
        {
            if (! findTargets) return;
            const auto all = findTargets();
            std::vector<Target> knobs, toggles;
            for (const auto& t : all)
            {
                if (t.param < 0 || t.param == lastParam || ! mayTouch (t.param, getReal)) continue;
                (t.kind == kToggle ? toggles : knobs).push_back (t);
            }
            const float r = rnd.nextFloat();
            push (Step::make (Step::Wait, 1.0f + rnd.nextFloat() * 2.5f));

            if (r < 0.52f && ! knobs.empty())
            {
                const auto& t = knobs[(size_t) rnd.nextInt ((int) knobs.size())];
                float cur = getNorm (t.param);
                const float lo = (t.param == AE_S) ? 0.35f : 0.12f, hi = 0.88f;
                float to = cur + (0.22f + 0.28f * rnd.nextFloat()) * (rnd.nextBool() ? 1.0f : -1.0f);
                if (to < lo || to > hi) to = cur + (cur - to);                            // bounce off the ends
                to = juce::jlimit (lo, hi, to);
                if (std::abs (to - cur) < 0.1f) to = cur < 0.5f ? cur + 0.3f : cur - 0.3f;
                const bool left = t.aim.x > 90;
                auto w = Step::make (Step::Walk, (float) (left ? t.aim.x - 40 : t.aim.x + 40), (float) juce::jmax (80, t.aim.y + 24), 125.0f);
                push (w);
                auto s = Step::make (Step::Turn, to);
                s.i = t.param; s.aim = t.aim; s.face = left ? 1 : -1;
                push (s);
                lastParam = t.param;
            }
            else if (r < 0.74f && ! toggles.empty())
            {
                const auto& t = toggles[(size_t) rnd.nextInt ((int) toggles.size())];
                push (Step::make (Step::Walk, (float) t.aim.x, (float) (t.aim.y + 38), 125.0f));
                auto s = Step::make (Step::PressParam);
                s.i = t.param; s.aim = t.aim;
                push (s);
                lastParam = t.param;
            }
            else if (r < 0.84f && ! tabRects.empty())
            {
                int k = rnd.nextInt ((int) tabRects.size());
                const auto tb = tabRects[(size_t) k];
                push (Step::make (Step::Walk, (float) tb.getCentreX(), (float) (tb.getBottom() + 40), 125.0f));
                auto s = Step::make (Step::PressTab);
                s.i = k; s.aim = tb.getCentre();
                push (s);
            }
            else if (r < 0.93f)
                push (Step::make (Step::Dance, 2.2f + rnd.nextFloat() * 1.5f));
            else
                push (Step::make (Step::Walk, 60.0f + rnd.nextFloat() * (float) (getWidth() - 120), 230.0f + rnd.nextFloat() * (float) (getHeight() - 260), 100.0f));
        }

        // ---------------------------------------------------------------------------- the steps
        bool run (Step& s, float dt)
        {
            s.t += dt;
            switch (s.type)
            {
                case Step::Wait:
                    if (mode == Out) C.z = juce::jlimit (0.0f, 1.0f, hitE) * 6.0f;          // a little bounce with the music
                    return s.t >= s.a;

                case Step::HatchFade:
                {
                    if (! s.started) { s.started = true; s.from = hatch; }
                    const float u = juce::jmin (1.0f, s.t / s.b);
                    hatch = s.from + (s.a - s.from) * u;
                    return u >= 1.0f;
                }

                case Step::DoorMove:
                {
                    if (! s.started) { s.started = true; s.from = door; }
                    const float u = juce::jmin (1.0f, s.t / s.b);
                    door = s.from + (s.a - s.from) * u;
                    doorMoving = u < 1.0f;
                    return u >= 1.0f;
                }

                case Step::TakeOver:
                    C = {};
                    C.out = true;
                    C.x = (float) stageRect.getX() + (monsterX ? monsterX() : (float) stageRect.getWidth() * 0.5f);
                    C.y = (float) floorY();
                    C.face = monsterFacing ? monsterFacing() : 1;
                    C.size = 1.5f;
                    if (onAway) onAway (true);
                    return true;

                case Step::Stroll:                                                         // walks on, in a fixed time (through the hatch)
                {
                    if (! s.started)
                    {
                        s.started = true; s.fx = C.x; s.fy = C.y;
                        if (s.a > C.x + 1.0f) C.face = 1; else if (s.a < C.x - 1.0f) C.face = -1;
                    }
                    const float u = juce::jmin (1.0f, s.t / s.c);
                    C.x = s.fx + (s.a - s.fx) * u;
                    C.y = s.fy + (s.b - s.fy) * u;
                    C.ph += dt * 11.0f;
                    C.rot = std::sin (C.ph) * 0.07f;
                    C.z = std::abs (std::sin (C.ph)) * 2.0f;
                    C.walking = true;
                    if (s.i == 1) C.size = 1.5f + (1.0f - 1.5f) * u;                     // out of the stage: smaller
                    if (s.i == 2) C.size = 1.0f + (1.5f - 1.0f) * u;                     // back in: bigger
                    if (u >= 1.0f) { C.z = 0.0f; C.rot = 0.0f; return true; }
                    return false;
                }

                case Step::Walk:
                {
                    const float sp = s.c > 0.0f ? s.c : 120.0f;
                    const float dx = s.a - C.x, dy = s.b - C.y, d = std::hypot (dx, dy);
                    if (d < 2.0f) { C.rot = 0.0f; C.z = 0.0f; return true; }
                    const float st = juce::jmin (d, sp * dt);
                    C.x += dx / d * st; C.y += dy / d * st;
                    if (std::abs (dx) > 3.0f) C.face = dx > 0.0f ? 1 : -1;
                    C.ph += dt * 13.0f;
                    C.rot = std::sin (C.ph) * 0.09f;
                    C.z = std::abs (std::sin (C.ph)) * 3.0f;
                    C.walking = true;
                    return false;
                }

                case Step::Turn:
                {
                    const float t = s.t;
                    if (! s.started)
                    {
                        s.started = true;
                        s.from = getNorm (s.i);
                        C.face = s.face;
                        focusOn = true; focusPt = s.aim; focusParam = s.i;
                        armA = 0.0f; armTy = (float) s.aim.y;
                        if (gesture) gesture (s.i, true);
                        if (touched.find (s.i) == touched.end()) touched[s.i] = { s.from, s.from };
                    }
                    if (t < 0.3f) armA = t / 0.3f;
                    else if (t < 1.8f)
                    {
                        const float u = (t - 0.3f) / 1.5f, e = u * u * (3.0f - 2.0f * u);
                        const float v = s.from + (s.a - s.from) * e;
                        setNorm (s.i, v);
                        touched[s.i].last = v;
                        armA = 1.0f;
                        armTy = (float) s.aim.y + std::sin (t * 9.0f) * 3.0f;
                        focusValue = v;
                    }
                    else if (t < 2.15f)
                    {
                        setNorm (s.i, s.a);
                        touched[s.i].last = s.a;
                        focusValue = s.a;
                    }
                    else if (t < 2.4f)
                        armA = 1.0f - (t - 2.15f) / 0.25f;
                    else
                    {
                        endFocus (s.i);
                        return true;
                    }
                    return false;
                }

                case Step::PressParam:
                case Step::PressTab:
                {
                    if (! s.started) { s.started = true; s.fx = C.x; s.fy = C.y; }
                    const float landX = (float) s.aim.x, landY = (float) s.aim.y + 6.0f;
                    if (s.t < 0.28f)                                                   // up onto it
                    {
                        const float u = s.t / 0.28f;
                        C.x = s.fx + (landX - s.fx) * u; C.y = s.fy + (landY - s.fy) * u;
                        C.z = std::sin (u * juce::MathConstants<float>::pi) * 14.0f;
                        return false;
                    }
                    if (! s.fired)                                                      // and stomp
                    {
                        s.fired = true;
                        C.x = landX; C.y = landY; C.z = 0.0f; C.sq = 0.16f;
                        if (s.type == Step::PressParam)
                        {
                            const float cur = getNorm (s.i), to = cur > 0.5f ? 0.0f : 1.0f;
                            if (touched.find (s.i) == touched.end()) touched[s.i] = { cur, cur };
                            if (gesture) gesture (s.i, true);
                            setNorm (s.i, to);
                            if (gesture) gesture (s.i, false);
                            touched[s.i].last = to;
                        }
                        else if (clickTab) { ignorePage = true; clickTab (s.i); ignorePage = false; }
                    }
                    if (s.t < 0.5f) return false;
                    C.sq = 0.0f;
                    if (s.t < 0.75f)                                                    // back down
                    {
                        const float u = (s.t - 0.5f) / 0.25f;
                        C.y = landY + (s.fy - landY) * u;
                        C.z = std::sin (u * juce::MathConstants<float>::pi) * 10.0f;
                        return false;
                    }
                    C.y = s.fy; C.z = 0.0f;
                    return true;
                }

                case Step::Dance:
                {
                    const float k = std::sin (s.t * 11.0f);
                    C.z = std::abs (k) * 7.0f + juce::jlimit (0.0f, 1.0f, hitE) * 6.0f;
                    C.rot = k * 0.07f;
                    C.ph += dt * 11.0f;
                    C.walking = true;
                    if (s.t >= s.a) { C.z = 0.0f; C.rot = 0.0f; return true; }
                    return false;
                }

                case Step::SetMode:
                    mode = (Mode) juce::roundToInt (s.a);
                    if (mode == Off) { C.out = false; hatch = 0.0f; door = 0.0f; }
                    return true;

                case Step::Restore:
                    startRestore();
                    return true;

                case Step::GiveBack:
                    if (onPlace) onPlace (C.x - (float) stageRect.getX(), C.face);
                    if (onAway) onAway (false);
                    C.out = false;
                    return true;
            }
            return true;
        }

        void endFocus (int param)
        {
            if (focusOn && gesture) gesture (param, false);
            focusOn = false; armA = 0.0f;
        }

        void cancelAction()
        {
            if (! queue.empty() && queue.front().type == Step::Turn && queue.front().started)
                endFocus (queue.front().i);
            focusOn = false; armA = 0.0f;
            C.sq = 0.0f;
        }

        // ---------------------------------------------------------------------------- putting the knobs back
        void startRestore()
        {
            tweens.clear();
            for (auto& kv : touched)
                if (std::abs (getNorm (kv.first) - kv.second.last) < 0.003f)           // (not if you or a preset changed it since)
                {
                    tweens.push_back ({ kv.first, getNorm (kv.first), kv.second.orig });
                    if (gesture) gesture (kv.first, true);
                }
            touched.clear();
            restoreT = 0.0f;
        }

        void runTweens (float dt)
        {
            if (tweens.empty()) return;
            restoreT += dt;
            const float u = juce::jmin (1.0f, restoreT / 1.0f), e = u * u * (3.0f - 2.0f * u);
            for (auto& t : tweens) setNorm (t.param, t.from + (t.to - t.from) * e);
            if (u >= 1.0f)
            {
                for (auto& t : tweens) if (gesture) gesture (t.param, false);
                tweens.clear();
            }
        }

        // ---------------------------------------------------------------------------- the exit hatch in the floor of the stage
        // two hazard-striped doors that slide apart in whole pixel steps, like a sprite animation
        void drawHatch (juce::Graphics& g) const
        {
            if (hatch <= 0.0f || stageRect.isEmpty()) return;
            const auto& th = Monsters::kThemes[(size_t) juce::jlimit (0, Monsters::kCount - 1, theme)];
            const auto r = hatchRect();
            const juce::Colour ink (0xff0e0d10), accent (th.accent), neon (th.neon);
            auto a = [this] (juce::Colour c) { return c.withMultipliedAlpha (hatch); };

            g.setColour (a (ink));
            g.fillRect (r);
            const int half = r.getWidth() / 2 - 3;
            const int slide = (int) std::lround (juce::jlimit (0.0f, 1.0f, door) * 8.0f) * half / 8;       // 8 steps
            auto panel = [&] (juce::Rectangle<int> pr)
            {
                if (pr.getWidth() <= 0) return;
                g.setColour (a (accent));
                g.fillRect (pr);
                g.saveState();
                g.reduceClipRegion (pr);
                g.setColour (a (ink));
                for (int sx = pr.getX() - pr.getHeight(); sx < pr.getRight(); sx += 10)
                {
                    juce::Path p;
                    p.addQuadrilateral ((float) sx, (float) pr.getBottom(), (float) sx + 5.0f, (float) pr.getBottom(),
                                        (float) (sx + 5 + pr.getHeight()), (float) pr.getY(), (float) (sx + pr.getHeight()), (float) pr.getY());
                    g.fillPath (p);
                }
                g.restoreState();
                g.setColour (a (ink));
                g.drawRect (pr, 1);
            };
            const auto inner = r.reduced (3, 2);
            panel (juce::Rectangle<int> (inner.getX(), inner.getY(), half - slide, inner.getHeight()));                      // the left door
            panel (juce::Rectangle<int> (inner.getRight() - (half - slide), inner.getY(), half - slide, inner.getHeight())); // the right door
            g.setColour (a (juce::Colour (0xfff1ece0)));
            g.drawRect (r, 2);
            const bool lit = doorMoving ? ((int) (time * 12.0f) % 2 == 0) : door > 0.5f;                                      // the lamps blink while it moves
            g.setColour (a (lit ? neon : neon.withAlpha (0.35f)));
            g.fillRect (r.getX() - 6, r.getY() + 4, 4, 7);
            g.fillRect (r.getRight() + 2, r.getY() + 4, 4, 7);
        }

        // ---------------------------------------------------------------------------- the character
        juce::Rectangle<int> charBounds() const
        {
            const int s = (int) (kImg * C.size) + 24;
            return juce::Rectangle<int> ((int) C.x - s / 2, (int) (C.y - C.z) - s, s, s + 14);
        }

        void drawChar (juce::Graphics& g) const
        {
            const auto& im = imgs[(size_t) pose][(size_t) juce::jlimit (0, 4, glowStep)];
            if (! im.isValid()) return;
            const float px = (float) kImg * 0.5f, py = (float) Monsters::kPad + (float) Monsters::N * (float) kScale;       // the feet
            const float x = std::round (C.x), y = std::round (C.y - C.z);
            g.setColour (juce::Colours::black.withAlpha (0.22f));
            g.fillEllipse (C.x - 20.0f * C.size * (1.0f - juce::jmin (0.5f, C.z / 80.0f)), C.y - 2.0f, 40.0f * C.size * (1.0f - juce::jmin (0.5f, C.z / 80.0f)), 6.0f);
            auto tf = juce::AffineTransform::translation (-px, -py)
                          .scaled ((float) C.face * C.size * (1.0f + C.sq * 0.6f), C.size * (1.0f - C.sq))
                          .rotated (C.rot)
                          .translated (x, y);
            g.setColour (juce::Colours::black);                              // (an image is drawn with the alpha of the current colour)
            g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
            g.drawImageTransformed (im, tf, false);

            if (focusOn && armA > 0.0f)                                                   // the arm and the hand
            {
                const auto& th = Monsters::kThemes[(size_t) juce::jlimit (0, Monsters::kCount - 1, theme)];
                const float sx = C.x + (float) C.face * 12.0f * C.size, sy = C.y - C.z - 22.0f * C.size;
                const float tx = (float) focusPt.x - (float) C.face * 14.0f, ty = armTy;
                const float ex = sx + (tx - sx) * armA, ey = sy + (ty - sy) * armA;
                g.setColour (juce::Colour (0xff0e0d10));
                g.drawLine (sx, sy, ex, ey, 6.0f);
                g.setColour (juce::Colour (th.ink));
                g.drawLine (sx, sy, ex, ey, 3.0f);
                g.setColour (juce::Colour (0xff0e0d10));
                g.fillRect (ex - 5.0f, ey - 5.0f, 10.0f, 10.0f);
                g.setColour (juce::Colour (th.accent));
                g.fillRect (ex - 3.0f, ey - 3.0f, 6.0f, 6.0f);
            }
        }

        void drawFocus (juce::Graphics& g) const
        {
            if (! focusOn) return;
            const auto& th = Monsters::kThemes[(size_t) juce::jlimit (0, Monsters::kCount - 1, theme)];
            g.setColour (juce::Colour (th.neon).withAlpha (0.9f));
            g.drawEllipse ((float) focusPt.x - 28.0f, (float) focusPt.y - 28.0f, 56.0f, 56.0f, 2.0f);
            if (textOf)
            {
                const auto t = textOf (focusParam, focusValue);
                g.setFont (TE::mono (10.0f, true));
                const int w = juce::GlyphArrangement::getStringWidthInt (TE::mono (10.0f, true), t) + 14;
                auto r = juce::Rectangle<int> (focusPt.x - w / 2, focusPt.y - 52, w, 17).constrainedWithin (getLocalBounds().reduced (4));
                g.setColour (juce::Colour (0xff0e0d10));
                g.fillRect (r);
                g.setColour (juce::Colour (th.neon));
                g.drawRect (r, 1);
                g.setColour (juce::Colour (0xfff1ece0));
                g.drawText (t, r, juce::Justification::centred, false);
            }
        }

        void repaintDirty()
        {
            juce::Rectangle<int> now;
            if (C.out) now = charBounds();
            if (hatch > 0.0f) now = now.getUnion (hatchRect().expanded (10, 6));
            if (focusOn) now = now.getUnion (juce::Rectangle<int> (focusPt.x - 120, focusPt.y - 80, 240, 160));
            const auto all = now.getUnion (prevDirty);
            prevDirty = now;
            if (! all.isEmpty()) repaint (all.getIntersection (getLocalBounds()));
        }

        // ---------------------------------------------------------------------------- state
        Mode mode = Off;
        int theme = -1, glowStep = 0, lastParam = -1, focusParam = -1;
        bool pose = false, focusOn = false, ignorePage = false, doorMoving = false;
        float time = 0.0f, lvl = 0.0f, hitE = 0.0f, hatch = 0.0f, door = 0.0f, pause = 0.0f, restoreT = 0.0f;
        float armA = 0.0f, armTy = 0.0f, focusValue = 0.0f;
        juce::Point<int> focusPt;
        Char C;
        juce::Rectangle<int> stageRect, prevDirty;
        std::vector<juce::Rectangle<int>> tabRects;
        std::deque<Step> queue;
        std::vector<Tween> tweens;
        std::map<int, Touched> touched;
        std::array<std::array<juce::Image, 5>, 2> imgs;
        juce::Random rnd { 2024 };
    };
}
