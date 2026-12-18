#pragma once
#include <deque>
#include <map>
#include "Monsters.h"

// ACIDsquared only. "PLEASE LET ME OUT": the character of the chosen theme punches through the glass of its stage and runs loose
// over the synth as a little gremlin: it sprints and zigzags about, yanks knobs to the extremes, stomps on buttons (twice, for fun),
// switches pages, goes after whatever you just touched and laughs about it. You can pick it up with the mouse and drop it back in its
// room ("YOU LIL' FUCKER"), which puts every knob back and grows the glass again.
//
// It is one transparent layer over the whole editor that only takes a click on the character itself. It finds the controls through two hooks that the editor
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
        std::function<void()> onHome;                               // he was dropped back in his room: the mode is off now

        Layer()
        {
            setInterceptsMouseClicks (true, false);                 // (hitTest below lets everything but the character through)
            setOpaque (false);
            buildRays();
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
            cancelAction();
            queue.clear();
            if (w)
            {
                if (instant)                                                  // the window was reopened with the mode already on
                {
                    glass = 0.0f; teeth = 1.0f; crack = 0.0f; shards.clear();
                    mode = Out;
                    if (onAway) onAway (true);
                    C = {};
                    C.out = true;
                    C.x = (float) stageRect.getCentreX(); C.y = (float) floorY() + 44.0f; C.size = 1.0f;
                    return;
                }
                mode = Intro;
                C = {};
                push (Step::make (Step::GlassFade, 1.0f, 0.5f));
                push (Step::make (Step::Wait, 1.4f));
                push (Step::make (Step::TakeOver));
                push (Step::make (Step::Wait, 0.25f));
                push (Step::make (Step::Punch, 0.34f, 0.0f, 0.0f, 0.0f, 0));
                push (Step::make (Step::Wait, 0.1f));
                push (Step::make (Step::Punch, 0.67f, 0.0f, 0.0f, 0.0f, 1));
                push (Step::make (Step::Wait, 0.1f));
                push (Step::make (Step::Punch, 1.0f, 0.0f, 0.0f, 0.0f, 2));
                push (Step::make (Step::Break));
                push (Step::make (Step::Wait, 0.4f));
                auto h = Step::make (Step::Hop, (float) stageRect.getCentreX() + 20.0f, (float) stageRect.getBottom() + 52.0f, 0.7f, 58.0f);
                h.i = 1;
                push (h);
                push (say ("FREEDOM!", 1.5f));
                push (Step::make (Step::SetMode, (float) Out));
            }
            else if (! C.out)                                                 // still behind the glass: it just fades again
            {
                mode = Outro;
                push (Step::make (Step::GlassFade, 0.0f, 0.4f));
                push (Step::make (Step::SetMode, (float) Off));
            }
            else
            {
                mode = Outro;
                push (Step::make (Step::Restore));
                push (say ("AWW.", 1.2f));
                push (Step::make (Step::Walk, (float) stageRect.getCentreX(), (float) stageRect.getBottom() + 52.0f, 130.0f));
                auto h = Step::make (Step::Hop, (float) stageRect.getCentreX(), (float) floorY(), 0.65f, 46.0f);
                h.i = 2;
                push (h);
                push (Step::make (Step::GiveBack));
                push (Step::make (Step::Heal, 1.1f));
                push (Step::make (Step::GlassFade, 0.0f, 0.5f));
                push (Step::make (Step::SetMode, (float) Off));
            }
        }

        // he was dropped into his room: knobs back, a hop in, the glass grows again
        void sendHome()
        {
            if (mode != Out) return;
            cancelAction();
            queue.clear();
            held = false;
            mode = Outro;
            if (onHome) onHome();
            push (Step::make (Step::Restore));
            push (say ("I'LL BE BACK.", 1.6f));
            push (Step::make (Step::DropIn));
            push (Step::make (Step::GiveBack));
            push (Step::make (Step::Heal, 1.1f));
            push (Step::make (Step::GlassFade, 0.0f, 0.5f));
            push (Step::make (Step::SetMode, (float) Off));
        }

        // ---- picking him up
        bool hitTest (int x, int y) override
        {
            return mode == Out && C.out && (held || bodyRect().contains (x, y));
        }

        juce::MouseCursor getMouseCursor() override { return held ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::PointingHandCursor; }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (mode != Out || ! C.out || e.mods.isPopupMenu()) return;
            cancelAction();
            queue.clear();
            held = true;
            heldSince = time;
            C.size = 1.0f; C.z = 0.0f; C.sq = 0.0f;
            bubbleT = 0.0f;
            say2 ("HEY!", 1.0f);
            grabbed = e.getPosition();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (held) grabbed = e.getEventRelativeTo (this).getPosition();
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! held) return;
            const auto p = e.getEventRelativeTo (this).getPosition();
            held = false;
            C.rot = 0.0f;
            if (stageRect.contains (p)) { C.x = juce::jlimit ((float) stageRect.getX() + 30.0f, (float) stageRect.getRight() - 30.0f, C.x); sendHome(); return; }
            C.z = 18.0f;                                                    // let go: he drops
            push (Step::make (Step::Land));
            pause = 0.7f;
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

            auto ms = juce::Desktop::getInstance().getMainMouseSource();
            const auto mouseP = getLocalPoint (nullptr, ms.getScreenPosition()).toInt();
            const bool inside = getLocalBounds().contains (mouseP);

            if (held)
            {
                // dangling from the cursor by his head, kicking
                const float tx = (float) grabbed.x, ty = (float) grabbed.y + 50.0f;
                const float vx = tx - C.x;
                C.x += vx * 0.5f; C.y += (ty - C.y) * 0.5f;
                C.x = juce::jlimit (16.0f, (float) getWidth() - 16.0f, C.x);
                C.y = juce::jlimit (60.0f, (float) getHeight() - 2.0f, C.y);
                C.rot = juce::jlimit (-0.5f, 0.5f, vx * 0.012f) + std::sin (time * 19.0f) * 0.14f;
                C.ph += dt * 16.0f;
                C.walking = true;
                C.z = 0.0f;
                if ((int) ((time - heldSince) / 1.3f) != (int) ((time - heldSince - dt) / 1.3f))
                {
                    static const char* cries[] = { "LET GO!", "PUT ME DOWN!", "HEY!", "NOOO!", "BITE!", "HELP!" };
                    say2 (cries[rnd.nextInt (6)], 1.1f);
                }
            }
            else if (mode == Out)
            {
                // someone is dragging a control: keep out of the way, and remember where, to go and mess with it afterwards
                const bool dragging = ms.isDragging() && inside;
                if (dragging)
                {
                    if (! userWasDragging) dragStart = mouseP;
                    userWasDragging = true;
                    cancelAction();
                    queue.clear();
                    pause = 1.2f;
                }
                else if (userWasDragging)
                {
                    userWasDragging = false;
                    if (rnd.nextFloat() < 0.75f) sabotageAt (dragStart);
                }
                else
                {
                    // hovering over a control for a while is asking for it
                    grudgeCool = juce::jmax (0.0f, grudgeCool - dt);
                    if (inside && grudgeCool <= 0.0f && ++hoverTick % 6 == 0 && findTargets && (queue.empty() || queue.front().type == Step::Wait))
                    {
                        int hp = -1;
                        for (const auto& t : findTargets())
                            if (t.param >= 0 && t.b.contains (mouseP) && mayTouch (t.param, getReal)) { hp = t.param; break; }
                        hoverT = (hp >= 0 && hp == hoverParam) ? hoverT + 6.0f * dt : 0.0f;
                        hoverParam = hp;
                        if (hoverT > 1.1f) { hoverT = 0.0f; grudgeCool = 5.0f; sabotageAt (mouseP); }
                    }
                }
            }

            for (auto& s : shards)
            {
                s.vy += 560.0f * dt; s.x += s.vx * dt; s.y += s.vy * dt;
            }
            shards.erase (std::remove_if (shards.begin(), shards.end(), [this] (const Shard& s) { return s.y > (float) getHeight() + 30.0f; }), shards.end());
            flash = juce::jmax (0.0f, flash - dt * 4.5f);
            burst = juce::jmax (0.0f, burst - dt * 2.6f);
            shake = juce::jmax (0.0f, shake - dt * 4.0f);
            bubbleT = juce::jmax (0.0f, bubbleT - dt);
            if (shake > 0.0f) { shakeX = juce::roundToInt ((rnd.nextFloat() - 0.5f) * 10.0f * shake); shakeY = juce::roundToInt ((rnd.nextFloat() - 0.5f) * 6.0f * shake); }
            else shakeX = shakeY = 0;
            runTweens (dt);

            if (! held)
            {
                if (! queue.empty())
                {
                    if (run (queue.front(), dt)) queue.pop_front();
                }
                else if (mode == Out)
                {
                    if (pause > 0.0f) pause -= dt;
                    else brain();
                }
            }

            // blinking, and the second picture while walking
            pose = C.walking ? ((int) (C.ph / 3.14159f) % 2 == 0) : (std::fmod (time, 3.7f) < 0.16f);
            C.walking = false;
            repaintDirty();
        }

        void paint (juce::Graphics& g) override
        {
            if (mode == Off && ! shownAnything()) return;
            drawGlass (g);
            drawShards (g);
            if (held && stageRect.contains (grabbed)) drawDropZone (g);
            if (C.out)
            {
                drawFocus (g);
                drawChar (g);
                drawBubble (g);
            }
        }

    private:
        static constexpr int kScale = 2;
        static constexpr int kImg = Monsters::N * kScale + 2 * Monsters::kPad;       // the sprite image is square
        enum Mode { Off = 0, Intro, Out, Outro };

        struct Step
        {
            enum T { Wait, GlassFade, TakeOver, Punch, Break, Hop, Walk, Turn, PressParam, PressTab, Dance, SetMode, Heal, Restore, GiveBack, Say, Land, DropIn };
            T type = Wait;
            float a = 0, b = 0, c = 0, d = 0;
            int i = 0, face = 1;
            juce::Point<int> aim;
            juce::String text;
            float t = 0, from = 0, fx = 0, fy = 0;
            bool started = false, fired = false;
            static Step make (T ty, float a = 0, float b = 0, float c = 0, float d = 0, int i = 0) { Step s; s.type = ty; s.a = a; s.b = b; s.c = c; s.d = d; s.i = i; return s; }
        };
        struct Shard { float x, y, vx, vy; int s; bool lit; };
        struct Touched { float orig, last; };
        struct Tween { int param; float from, to; };
        struct Char
        {
            float x = 0, y = 0, z = 0, rot = 0, sq = 0, ph = 0, size = 1;
            int face = 1;
            bool out = false, walking = false;
        };

        void push (Step s) { queue.push_back (std::move (s)); }
        static Step say (const juce::String& t, float secs) { auto s = Step::make (Step::Say, secs); s.text = t; return s; }
        void say2 (const juce::String& t, float secs) { bubble = t; bubbleT = secs; }
        juce::Rectangle<int> bodyRect() const
        {
            return juce::Rectangle<int> ((int) (C.x - 26.0f * C.size), (int) (C.y - C.z - 62.0f * C.size), (int) (52.0f * C.size), (int) (66.0f * C.size));
        }
        int floorY() const { return stageRect.getBottom() - 8; }
        bool shownAnything() const { return glass > 0.0f || teeth > 0.0f || crack > 0.0f || flash > 0.0f || burst > 0.0f || bubbleT > 0.0f || ! shards.empty() || C.out; }

        // ---------------------------------------------------------------------------- what to do next
        // run there like a lunatic (sprints, stops, zigzags)
        void scamper (float x, float y) { push (Step::make (Step::Walk, x, y, 170.0f, 1.0f + rnd.nextFloat() * 5.0f)); }

        void taunt (float chance = 0.5f)
        {
            if (rnd.nextFloat() > chance) return;
            static const char* lines[] = { "HEHEHE", "OOPS.", "MINE NOW", "NOPE", "BETTER?", "YOU'RE WELCOME", "WHOOPS", "TOO LOUD?", "FIX IT", "BYE KNOB", "HEH.", "WHAT'S THIS?" };
            push (say (lines[rnd.nextInt (12)], 1.3f));
        }

        // yank a knob somewhere else; far = all the way to the other end
        void twist (const Target& t, bool far)
        {
            const float cur = getNorm (t.param);
            const float lo = (t.param == AE_S) ? 0.35f : 0.04f, hi = 0.96f;
            float to;
            if (far) to = cur < 0.5f ? hi - rnd.nextFloat() * 0.1f : lo + rnd.nextFloat() * 0.1f;
            else
            {
                to = cur + (0.3f + 0.4f * rnd.nextFloat()) * (rnd.nextBool() ? 1.0f : -1.0f);
                if (to < lo || to > hi) to = cur + (cur - to);                            // bounce off the ends
                to = juce::jlimit (lo, hi, to);
                if (std::abs (to - cur) < 0.2f) to = cur < 0.5f ? cur + 0.4f : cur - 0.4f;
            }
            to = juce::jlimit (lo, hi, to);
            const bool left = t.aim.x > 90;
            scamper ((float) (left ? t.aim.x - 40 : t.aim.x + 40), (float) juce::jmax (80, t.aim.y + 24));
            auto s = Step::make (Step::Turn, to, 0.0f, 0.0f, 1.0f);
            s.i = t.param; s.aim = t.aim; s.face = left ? 1 : -1;
            push (s);
            lastParam = t.param;
        }

        void stomp (const Target& t)
        {
            scamper ((float) t.aim.x, (float) (t.aim.y + 38));
            auto s = Step::make (Step::PressParam, 0.0f, 0.0f, 0.0f, 1.0f);
            s.i = t.param; s.aim = t.aim;
            push (s);
            lastParam = t.param;
        }

        // go and ruin whatever is at that spot (what you were just using, or hovering over)
        void sabotageAt (juce::Point<int> p)
        {
            if (! findTargets) return;
            Target best;
            float bd = 1.0e9f;
            for (const auto& t : findTargets())
            {
                if (t.param < 0 || ! mayTouch (t.param, getReal)) continue;
                const float d = t.b.contains (p) ? 0.0f : (float) t.aim.getDistanceFrom (p);
                if (d < bd) { bd = d; best = t; }
            }
            if (best.param < 0 || bd > 90.0f) return;
            queue.clear();
            push (Step::make (Step::Wait, 0.3f + rnd.nextFloat() * 0.6f));
            if (best.kind == kToggle) { stomp (best); if (rnd.nextFloat() < 0.4f) stomp (best); }
            else twist (best, true);
            taunt (0.9f);
            pause = 0.3f;
        }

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
            push (Step::make (Step::Wait, 0.1f + rnd.nextFloat() * 0.7f));

            if (r < 0.34f && ! knobs.empty())                                              // a twisting spree
            {
                const int n = 2 + rnd.nextInt (3);
                for (int k = 0; k < n && ! knobs.empty(); ++k)
                {
                    const int ix = rnd.nextInt ((int) knobs.size());
                    twist (knobs[(size_t) ix], rnd.nextFloat() < 0.4f);
                    knobs.erase (knobs.begin() + ix);
                }
                taunt (0.7f);
            }
            else if (r < 0.58f && ! toggles.empty())                                        // stomping on every button he can find
            {
                const int n = 2 + rnd.nextInt (3);
                for (int k = 0; k < n && ! toggles.empty(); ++k)
                {
                    const int ix = rnd.nextInt ((int) toggles.size());
                    stomp (toggles[(size_t) ix]);
                    if (rnd.nextFloat() < 0.3f) stomp (toggles[(size_t) ix]);              // and back, just to be annoying
                    toggles.erase (toggles.begin() + ix);
                }
                taunt (0.7f);
            }
            else if (r < 0.70f && ! tabRects.empty())                                       // change the page under your nose
            {
                const int k = rnd.nextInt ((int) tabRects.size());
                const auto tb = tabRects[(size_t) k];
                scamper ((float) tb.getCentreX(), (float) (tb.getBottom() + 40));
                auto s = Step::make (Step::PressTab, 0.0f, 0.0f, 0.0f, 1.0f);
                s.i = k; s.aim = tb.getCentre();
                push (s);
                taunt (0.5f);
            }
            else if (r < 0.80f)                                                              // zoomies
            {
                const int n = 3 + rnd.nextInt (3);
                for (int k = 0; k < n; ++k)
                    scamper (40.0f + rnd.nextFloat() * (float) (getWidth() - 80), 200.0f + rnd.nextFloat() * (float) (getHeight() - 230));
            }
            else if (r < 0.90f)                                                              // runs to your cursor and dances on it
            {
                auto ms = juce::Desktop::getInstance().getMainMouseSource();
                const auto p = getLocalPoint (nullptr, ms.getScreenPosition()).toInt();
                if (getLocalBounds().contains (p)) scamper ((float) p.x + 30.0f, (float) p.y + 36.0f);
                auto d = Step::make (Step::Dance, 1.6f + rnd.nextFloat(), 0.0f, 0.0f, 1.0f);
                push (d);
                taunt (0.8f);
            }
            else
            {
                push (Step::make (Step::Dance, 1.6f + rnd.nextFloat() * 1.4f, 0.0f, 0.0f, 1.0f));
                taunt (0.5f);
            }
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

                case Step::GlassFade:
                {
                    if (! s.started) { s.started = true; s.from = glass; }
                    const float u = juce::jmin (1.0f, s.t / s.b);
                    glass = s.from + (s.a - s.from) * u;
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

                case Step::Punch:
                {
                    if (! s.started)
                    {
                        s.started = true; s.from = crack;
                        C.face = 1;
                        crackX = C.x + 30.0f * C.size; crackY = C.y - 44.0f * C.size;
                    }
                    const float u = juce::jmin (1.0f, s.t / 0.34f);
                    C.z = std::sin (u * juce::MathConstants<float>::pi) * 14.0f;
                    C.sq = u < 0.15f ? 0.12f : 0.0f;
                    punchArm = (u > 0.35f && u < 0.85f) ? juce::jmin (1.0f, (u - 0.35f) / 0.15f) : 0.0f;
                    if (u >= 1.0f)
                    {
                        crack = s.a; flash = 1.0f; shake = 1.0f; burst = 1.0f; punchIdx = s.i;
                        punchArm = 0.0f; C.z = 0.0f;
                        return true;
                    }
                    return false;
                }

                case Step::Break:
                    spawnShards();
                    glass = 0.0f; crack = 0.0f; teeth = 1.0f; flash = 1.0f; shake = 1.4f; burst = 1.0f; punchIdx = 3;
                    return true;

                case Step::Hop:
                {
                    if (! s.started)
                    {
                        s.started = true; s.fx = C.x; s.fy = C.y;
                        if (s.a > C.x + 1.0f) C.face = 1; else if (s.a < C.x - 1.0f) C.face = -1;
                        s.from = C.size;
                    }
                    const float u = juce::jmin (1.0f, s.t / s.c);
                    C.x = s.fx + (s.a - s.fx) * u;
                    C.y = s.fy + (s.b - s.fy) * u;
                    C.z = std::sin (u * juce::MathConstants<float>::pi) * s.d;
                    if (s.i == 1) C.size = 1.5f + (1.0f - 1.5f) * u;                     // out of the stage: smaller
                    if (s.i == 2) C.size = 1.0f + (1.5f - 1.0f) * u;                     // back in: bigger
                    if (u >= 1.0f) { C.z = 0.0f; return true; }
                    return false;
                }

                case Step::Walk:
                {
                    const bool wild = s.d > 0.0f;
                    const float sp = s.c > 0.0f ? s.c : 120.0f;
                    const float dx = s.a - C.x, dy = s.b - C.y, d = std::hypot (dx, dy);
                    if (d < 2.0f || s.t > 9.0f) { C.rot = 0.0f; C.z = 0.0f; return true; }
                    float speed = sp, lx = 0.0f, ly = 0.0f;
                    if (wild)
                    {
                        const float burstK = 0.5f + 0.5f * std::sin (s.t * 4.3f + s.d * 3.0f);          // sprint, nearly stop, sprint
                        speed = sp * (0.35f + 1.4f * burstK);
                        const float lat = std::cos (s.t * 8.0f + s.d) * 140.0f * juce::jmin (1.0f, d / 70.0f);    // zigzag
                        lx = -dy / d * lat; ly = dx / d * lat;
                    }
                    const float st = juce::jmin (d, speed * dt);
                    C.x += dx / d * st + lx * dt; C.y += dy / d * st + ly * dt;
                    C.x = juce::jlimit (16.0f, (float) getWidth() - 16.0f, C.x);
                    C.y = juce::jlimit (60.0f, (float) getHeight() - 2.0f, C.y);
                    if (std::abs (dx) > 3.0f) C.face = dx > 0.0f ? 1 : -1;
                    C.ph += dt * (wild ? 17.0f : 13.0f);
                    C.rot = std::sin (C.ph) * (wild ? 0.17f : 0.09f);
                    C.z = std::abs (std::sin (C.ph)) * (wild ? 6.0f : 3.0f);
                    if (wild)                                                                         // now and then a big leap
                    {
                        const float ph = std::fmod (s.t + s.d, 1.15f);
                        if (ph < 0.3f) C.z += std::sin (ph / 0.3f * juce::MathConstants<float>::pi) * 15.0f;
                    }
                    C.walking = true;
                    return false;
                }

                case Step::Turn:
                {
                    const bool wild = s.d > 0.0f;
                    const float t = s.t * (wild ? 2.0f : 1.0f);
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
                        const float u = (t - 0.3f) / 1.5f;
                        const float e = wild ? 1.0f + 2.7f * (u - 1.0f) * (u - 1.0f) * (u - 1.0f) + 1.7f * (u - 1.0f) * (u - 1.0f)       // yanked past it and back
                                             : u * u * (3.0f - 2.0f * u);
                        const float v = juce::jlimit (0.0f, 1.0f, s.from + (s.a - s.from) * e);
                        setNorm (s.i, v);
                        touched[s.i].last = v;
                        armA = 1.0f;
                        armTy = (float) s.aim.y + std::sin (t * 9.0f) * (wild ? 7.0f : 3.0f);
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
                    const float tt = s.t * (s.d > 0.0f ? 1.7f : 1.0f);
                    const float landX = (float) s.aim.x, landY = (float) s.aim.y + 6.0f;
                    if (tt < 0.28f)                                                   // up onto it
                    {
                        const float u = tt / 0.28f;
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
                    if (tt < 0.5f) return false;
                    C.sq = 0.0f;
                    if (tt < 0.75f)                                                    // back down
                    {
                        const float u = (tt - 0.5f) / 0.25f;
                        C.y = landY + (s.fy - landY) * u;
                        C.z = std::sin (u * juce::MathConstants<float>::pi) * 10.0f;
                        return false;
                    }
                    C.y = s.fy; C.z = 0.0f;
                    return true;
                }

                case Step::Dance:
                {
                    const float rate = s.d > 0.0f ? 17.0f : 11.0f;
                    const float k = std::sin (s.t * rate);
                    C.z = std::abs (k) * (s.d > 0.0f ? 11.0f : 7.0f) + juce::jlimit (0.0f, 1.0f, hitE) * 6.0f;
                    C.rot = k * (s.d > 0.0f ? 0.13f : 0.07f);
                    if (s.d > 0.0f) C.face = std::sin (s.t * 5.0f) > 0.0f ? 1 : -1;
                    C.ph += dt * rate;
                    C.walking = true;
                    if (s.t >= s.a) { C.z = 0.0f; C.rot = 0.0f; return true; }
                    return false;
                }

                case Step::Say:
                    say2 (s.text, s.a);
                    return true;

                case Step::Land:                                                          // dropped on the floor of the synth
                {
                    const float u = juce::jmin (1.0f, s.t / 0.55f);
                    if (u < 0.4f) { const float k = u / 0.4f; C.z = 18.0f * (1.0f - k * k); C.rot = (1.0f - k) * 0.2f; }
                    else          { const float k = (u - 0.4f) / 0.6f; C.z = std::sin (k * juce::MathConstants<float>::pi) * 5.0f * (1.0f - k); C.rot = 0.0f; }
                    C.sq = (u > 0.38f && u < 0.6f) ? 0.14f * (1.0f - (u - 0.38f) / 0.22f) : 0.0f;
                    if (u >= 1.0f)
                    {
                        C.z = 0.0f; C.sq = 0.0f; C.rot = 0.0f;
                        static const char* grumbles[] = { "RUDE.", "OW.", "WOW.", "REALLY?", "OKAY, OKAY." };
                        say2 (grumbles[rnd.nextInt (5)], 1.3f);
                        return true;
                    }
                    return false;
                }

                case Step::DropIn:                                                         // back into the room, onto the floor of the stage
                {
                    if (! s.started) { s.started = true; s.fx = C.x; s.fy = C.y; s.from = C.size; C.face = 1; }
                    const float u = juce::jmin (1.0f, s.t / 0.5f);
                    const float tx = juce::jlimit ((float) stageRect.getX() + 40.0f, (float) stageRect.getRight() - 40.0f, s.fx);
                    C.x = s.fx + (tx - s.fx) * u;
                    C.y = s.fy + ((float) floorY() - s.fy) * u;
                    C.size = s.from + (1.5f - s.from) * u;
                    C.z = std::sin (u * juce::MathConstants<float>::pi) * 12.0f;
                    C.rot = (1.0f - u) * 0.3f;
                    if (u >= 1.0f) { C.z = 0.0f; C.rot = 0.0f; return true; }
                    return false;
                }

                case Step::SetMode:
                    mode = (Mode) juce::roundToInt (s.a);
                    if (mode == Off) { C.out = false; teeth = 0.0f; }
                    return true;

                case Step::Heal:
                {
                    const float u = juce::jmin (1.0f, s.t / s.a);
                    if (! s.started) { s.started = true; shards.clear(); }
                    glass = u; crack = 0.0f; teeth = 1.0f - u;
                    return u >= 1.0f;
                }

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

        // ---------------------------------------------------------------------------- the glass
        // A pixel-art pane in the colours of the character: a chunky frame with bolts in the corners, a neon edge and a sheen that
        // sweeps over it. It cracks in blocky 4 px steps, bursts with a "POW!", and breaks into square pixel shards.
        static constexpr int kCell = 4;

        static float hash2 (int i, int j)
        {
            auto h = (juce::uint32) (i * 73856093) ^ (juce::uint32) (j * 19349663);
            h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
            return (float) (h & 0xffffu) / 65535.0f;
        }

        void buildRays()
        {
            juce::Random r (7);
            for (int i = 0; i < 12; ++i)
            {
                std::vector<juce::Point<int>> p;
                float a = (float) i / 12.0f * juce::MathConstants<float>::twoPi + r.nextFloat() * 0.35f;
                float x = 0.0f, y = 0.0f;
                juce::Point<int> last (0, 0);
                const int len = 14 + r.nextInt (30);
                for (int j = 0; j < len * 2; ++j)
                {
                    a += (r.nextFloat() - 0.5f) * 0.5f;
                    x += std::cos (a) * 0.7f; y += std::sin (a) * 0.7f;
                    const juce::Point<int> c (juce::roundToInt (x), juce::roundToInt (y));
                    if (c != last) { p.push_back (c); last = c; }
                }
                rays.push_back (std::move (p));
            }
            for (int i = 0; i < 20; ++i)
                teethList.push_back ({ i % 4, r.nextFloat(), 3 + r.nextInt (7), 2 + r.nextInt (3) });
        }

        void spawnShards()
        {
            shards.clear();
            const auto r = stageRect.toFloat();
            const float cx = crackX, cy = r.getCentreY();
            const int nx = 24, ny = 6;
            static const int sizes[] = { 4, 8, 8, 12, 4, 8 };
            for (int i = 0; i < nx; ++i)
                for (int j = 0; j < ny; ++j)
                {
                    const float px = r.getX() + ((float) i + 0.5f) * r.getWidth() / (float) nx;
                    const float py = r.getY() + ((float) j + 0.5f) * r.getHeight() / (float) ny;
                    const float a = std::atan2 (py - cy, px - cx), d = std::hypot (px - cx, py - cy);
                    shards.push_back ({ px, py, std::cos (a) * (60.0f + d * 0.9f) + (rnd.nextFloat() - 0.5f) * 70.0f,
                                        std::sin (a) * (30.0f + d * 0.4f) - 90.0f - rnd.nextFloat() * 80.0f,
                                        sizes[rnd.nextInt (6)], rnd.nextInt (5) == 0 });
                }
        }

        void drawStairs (juce::Graphics& g, int edge, juce::Rectangle<int> r, float pos, int len, int wid, juce::Colour col, int grow) const
        {
            // a pixel tooth: rows that get narrower towards the tip, pointing into the stage
            const int c = kCell;
            g.setColour (col);
            for (int k = 0; k < len; ++k)
            {
                const int rowW = juce::jmax (1, wid * (len - k) / len);
                if (edge < 2)
                {
                    const int x0 = r.getX() + (int) (pos * (float) (r.getWidth() - wid * c)) / c * c;
                    const int cxm = x0 + wid * c / 2;
                    const int y = edge == 0 ? r.getY() + k * c : r.getBottom() - (k + 1) * c;
                    g.fillRect (cxm - rowW * c / 2 - grow, y - grow, rowW * c + 2 * grow, c + 2 * grow);
                }
                else
                {
                    const int y0 = r.getY() + (int) (pos * (float) (r.getHeight() - wid * c)) / c * c;
                    const int cym = y0 + wid * c / 2;
                    const int x = edge == 2 ? r.getX() + k * c : r.getRight() - (k + 1) * c;
                    g.fillRect (x - grow, cym - rowW * c / 2 - grow, c + 2 * grow, rowW * c + 2 * grow);
                }
            }
        }

        void drawGlass (juce::Graphics& g) const
        {
            if (stageRect.isEmpty()) return;
            const auto& th = Monsters::kThemes[(size_t) juce::jlimit (0, Monsters::kCount - 1, theme < 0 ? 0 : theme)];
            const juce::Colour neon (th.neon), ink (0xff0e0d10), white (0xfff4f7ff), tint = neon.interpolatedWith (white, 0.55f);
            const auto r = stageRect.translated (shakeX, shakeY);
            const int c = kCell;

            if (glass > 0.0f)
            {
                g.saveState();
                g.reduceClipRegion (r.expanded (6));
                if (glass < 0.999f)
                {
                    // grows (or melts away) in blocks
                    const int cs = 8;
                    for (int j = 0; j * cs < r.getHeight(); ++j)
                        for (int i = 0; i * cs < r.getWidth(); ++i)
                            if (hash2 (i, j) < glass)
                            {
                                const auto cell = juce::Rectangle<int> (r.getX() + i * cs, r.getY() + j * cs, cs, cs).getIntersection (r);
                                g.setColour (tint.withAlpha (0.16f));
                                g.fillRect (cell);
                                const bool edge = i == 0 || j == 0 || (i + 1) * cs >= r.getWidth() || (j + 1) * cs >= r.getHeight();
                                if (edge) { g.setColour (white.withAlpha (0.9f)); g.fillRect (cell.reduced (cs / 4)); }
                            }
                }
                else
                {
                    g.setColour (tint.withAlpha (0.13f));
                    g.fillRect (r);
                    // the sheen: two fixed stripes and one that sweeps over, all in 4 px steps
                    const float sweep = std::fmod (time * 0.22f, 1.0f);
                    const int bands[3] = { r.getX() + (int) (r.getWidth() * 0.12f), r.getX() + (int) (r.getWidth() * 0.2f),
                                           r.getX() + (int) ((float) r.getWidth() * (sweep * 1.4f - 0.2f)) };
                    const int bw[3] = { 16, 6, 10 };
                    const float ba[3] = { 0.22f, 0.22f, 0.3f };
                    for (int b = 0; b < 3; ++b)
                    {
                        g.setColour (white.withAlpha (ba[b]));
                        for (int y = r.getY(); y < r.getBottom(); y += c)
                            g.fillRect (bands[b] - ((y - r.getY()) / 2) / c * c, y, bw[b], c);
                    }
                    g.setColour (white.withAlpha (0.95f));                          // the frame, and a neon line inside it
                    g.drawRect (r, 3);
                    g.setColour (neon.withAlpha (0.8f));
                    g.drawRect (r.reduced (3), 1);
                    const int corners[4][2] = { { r.getX(), r.getY() }, { r.getRight() - 8, r.getY() }, { r.getX(), r.getBottom() - 8 }, { r.getRight() - 8, r.getBottom() - 8 } };
                    for (const auto& k : corners)                                    // bolts
                    {
                        g.setColour (ink); g.fillRect (k[0], k[1], 8, 8);
                        g.setColour (white); g.fillRect (k[0] + 1, k[1] + 1, 6, 6);
                        g.setColour (ink); g.fillRect (k[0] + 3, k[1] + 3, 2, 2);
                    }
                }
                g.restoreState();
            }

            if (crack > 0.0f && glass > 0.0f)
            {
                g.saveState();
                g.reduceClipRegion (r);
                const int ox = (int) crackX - ((int) crackX - r.getX()) % c + shakeX, oy = (int) crackY - ((int) crackY - r.getY()) % c + shakeY;
                for (int pass = 0; pass < 2; ++pass)
                    for (const auto& p : rays)
                    {
                        const int n = juce::jmin ((int) p.size(), (int) std::lround (crack * (float) p.size()));
                        for (int j = 0; j < n; ++j)
                        {
                            const int x = ox + p[(size_t) j].x * c, y = oy + p[(size_t) j].y * c;
                            if (pass == 0) { g.setColour (ink); g.fillRect (x - 1, y - 1, c + 2, c + 2); }
                            else           { g.setColour (j % 6 == 5 ? neon : white); g.fillRect (x, y, c, c); }
                        }
                    }
                g.restoreState();
            }

            if (teeth > 0.0f)                                                       // what is left of the pane in the frame
            {
                g.saveState();
                g.reduceClipRegion (stageRect.expanded (2));
                for (int pass = 0; pass < 2; ++pass)
                    for (size_t i = 0; i < teethList.size(); ++i)
                    {
                        if ((float) i / (float) teethList.size() >= teeth) continue;
                        const auto& t = teethList[i];
                        drawStairs (g, t.edge, stageRect, t.pos, t.len, t.w, pass == 0 ? ink : (i % 4 == 0 ? tint : white), pass == 0 ? 2 : 0);
                    }
                g.restoreState();
            }

            if (flash > 0.0f)                                                       // an arcade hit flash: bands of neon
            {
                g.saveState();
                g.reduceClipRegion (stageRect);
                for (int y = stageRect.getY(); y < stageRect.getBottom(); y += c * 2)
                {
                    g.setColour (neon.withAlpha (0.38f * flash));
                    g.fillRect (stageRect.getX(), y, stageRect.getWidth(), c);
                    g.setColour (white.withAlpha (0.2f * flash));
                    g.fillRect (stageRect.getX(), y + c, stageRect.getWidth(), c);
                }
                g.restoreState();
            }

            if (burst > 0.0f && punchIdx >= 0)                                      // the impact: a pixel star and a comic word
            {
                const char* words[] = { "POW!", "WHAM!", "BAM!", "CRASH!" };
                const juce::String w (words[juce::jlimit (0, 3, punchIdx)]);
                const int sc = punchIdx == 3 ? 5 : 4;
                const int cx = ((int) crackX) / c * c + shakeX, cy = ((int) crackY) / c * c + shakeY;
                const int len = 2 + (int) ((1.0f - burst) * 9.0f) + 3;
                g.saveState();
                g.reduceClipRegion (stageRect.expanded (0, 0));
                static const int dirs[8][2] = { { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 }, { -1, 0 }, { -1, -1 }, { 0, -1 }, { 1, -1 } };
                for (int pass = 0; pass < 2; ++pass)
                    for (const auto& d : dirs)
                        for (int k = 2; k < len; ++k)
                        {
                            if (k > 4 && (k % 2 == 1)) continue;                       // the spokes break up towards the tips
                            const int x = cx + d[0] * k * c, y = cy + d[1] * k * c;
                            if (pass == 0) { g.setColour (ink); g.fillRect (x - 1, y - 1, c + 2, c + 2); }
                            else           { g.setColour (k < 4 ? white : neon); g.fillRect (x, y, c, c); }
                        }
                g.restoreState();
                const int tw = Monsters::Font::width (w, sc), tx = juce::jlimit (stageRect.getX() + 6, stageRect.getRight() - tw - 8, cx - tw / 2 + 12 + shakeX);
                const int ty = juce::jmax (stageRect.getY() + 4, cy - 7 * sc - 18);
                if (burst > 0.25f)
                {
                    Monsters::Font::draw (g, w, tx + sc, ty + sc, sc, ink);
                    Monsters::Font::draw (g, w, tx, ty, sc, burst > 0.6f ? white : neon);
                }
            }
        }

        void drawShards (juce::Graphics& g) const
        {
            if (shards.empty()) return;
            const auto& th = Monsters::kThemes[(size_t) juce::jlimit (0, Monsters::kCount - 1, theme < 0 ? 0 : theme)];
            const juce::Colour ink (0xff0e0d10), white (0xfff4f7ff), tint = juce::Colour (th.neon).interpolatedWith (white, 0.55f);
            for (const auto& s : shards)
            {
                const int x = ((int) s.x) / 4 * 4, y = ((int) s.y) / 4 * 4;
                g.setColour (ink);
                g.fillRect (x - 2, y - 2, s.s + 4, s.s + 4);
                g.setColour (s.lit ? juce::Colour (th.neon) : tint);
                g.fillRect (x, y, s.s, s.s);
                g.setColour (white);
                g.fillRect (x, y, juce::jmin (4, s.s), juce::jmin (4, s.s));
            }
        }

        // while he dangles over his room: it lights up, "drop here"
        void drawDropZone (juce::Graphics& g) const
        {
            const auto& th = Monsters::kThemes[(size_t) juce::jlimit (0, Monsters::kCount - 1, theme < 0 ? 0 : theme)];
            const float pulse = 0.5f + 0.5f * std::sin (time * 9.0f);
            g.setColour (juce::Colour (th.neon).withAlpha (0.10f + 0.10f * pulse));
            g.fillRect (stageRect);
            g.setColour (juce::Colour (th.neon).withAlpha (0.6f + 0.4f * pulse));
            for (int x = stageRect.getX(); x < stageRect.getRight(); x += 16)                  // marching dashes
            {
                const int xx = x + ((int) (time * 30.0f) % 16);
                if (xx + 8 < stageRect.getRight()) { g.fillRect (xx, stageRect.getY(), 8, 3); g.fillRect (xx, stageRect.getBottom() - 3, 8, 3); }
            }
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
            if (! held)
            {
                g.setColour (juce::Colours::black.withAlpha (0.22f));
                g.fillEllipse (C.x - 20.0f * C.size * (1.0f - juce::jmin (0.5f, C.z / 80.0f)), C.y - 2.0f, 40.0f * C.size * (1.0f - juce::jmin (0.5f, C.z / 80.0f)), 6.0f);
            }
            auto tf = juce::AffineTransform::translation (-px, -py)
                          .scaled ((float) C.face * C.size * (1.0f + C.sq * 0.6f), C.size * (1.0f - C.sq))
                          .rotated (C.rot)
                          .translated (x, y);
            g.setColour (juce::Colours::black);                              // (an image is drawn with the alpha of the current colour)
            g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
            g.drawImageTransformed (im, tf, false);

            if (focusOn && armA > 0.0f)
                drawArm (g, (float) focusPt.x - (float) C.face * 14.0f, armTy, armA);
            if (punchArm > 0.0f)
                drawArm (g, crackX - 4.0f, crackY, punchArm);
        }

        // the arm and the hand
        void drawArm (juce::Graphics& g, float tx, float ty, float a) const
        {
            const auto& th = Monsters::kThemes[(size_t) juce::jlimit (0, Monsters::kCount - 1, theme)];
            const float sx = C.x + (float) C.face * 12.0f * C.size, sy = C.y - C.z - 22.0f * C.size;
            const float ex = sx + (tx - sx) * a, ey = sy + (ty - sy) * a;
            g.setColour (juce::Colour (0xff0e0d10));
            g.drawLine (sx, sy, ex, ey, 6.0f);
            g.setColour (juce::Colour (th.ink));
            g.drawLine (sx, sy, ex, ey, 3.0f);
            g.setColour (juce::Colour (0xff0e0d10));
            g.fillRect (ex - 5.0f, ey - 5.0f, 10.0f, 10.0f);
            g.setColour (juce::Colour (th.accent));
            g.fillRect (ex - 3.0f, ey - 3.0f, 6.0f, 6.0f);
        }

        juce::Rectangle<int> bubbleRect() const
        {
            const int w = Monsters::Font::width (bubble, 2) + 16, h = 7 * 2 + 12;
            const int top = (int) (C.y - C.z) - (int) (62.0f * C.size) - h - 10;
            return juce::Rectangle<int> ((int) C.x - w / 2, top, w, h).constrainedWithin (getLocalBounds().reduced (2));
        }

        // a pixel speech bubble
        void drawBubble (juce::Graphics& g) const
        {
            if (bubbleT <= 0.0f || bubble.isEmpty()) return;
            const auto& th = Monsters::kThemes[(size_t) juce::jlimit (0, Monsters::kCount - 1, theme)];
            const auto r = bubbleRect();
            const int tx = juce::jlimit (r.getX() + 8, r.getRight() - 16, (int) C.x) / 2 * 2;
            g.setColour (juce::Colour (0xff0e0d10));
            g.fillRect (r);
            g.fillRect (tx, r.getBottom(), 8, 4);
            g.fillRect (tx + 2, r.getBottom() + 4, 4, 4);
            g.setColour (juce::Colour (th.neon));
            g.drawRect (r, 2);
            g.fillRect (tx + 2, r.getBottom() - 2, 4, 2);
            Monsters::Font::draw (g, bubble, r.getX() + 8, r.getY() + 6, 2, juce::Colour (0xfff1ece0));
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
            if (C.out) now = charBounds().getUnion (juce::Rectangle<int> (focusPt.x - 90, focusPt.y - 70, 180, 140).getIntersection (focusOn ? getLocalBounds() : juce::Rectangle<int>()));
            if (C.out && punchArm > 0.0f) now = now.getUnion (juce::Rectangle<int> ((int) crackX - 20, (int) crackY - 20, 60, 60));
            if (C.out && bubbleT > 0.0f) now = now.getUnion (bubbleRect().expanded (2, 10));
            if (glass > 0.0f || teeth > 0.0f || crack > 0.0f || flash > 0.0f || burst > 0.0f || shake > 0.0f || mode == Intro || mode == Outro || (held && stageRect.contains (grabbed)))
                now = now.getUnion (stageRect.expanded (14));
            if (! shards.empty()) now = getLocalBounds();
            if (focusOn) now = now.getUnion (juce::Rectangle<int> (focusPt.x - 120, focusPt.y - 80, 240, 160));
            const auto all = now.getUnion (prevDirty);
            prevDirty = now;
            if (! all.isEmpty()) repaint (all.getIntersection (getLocalBounds()));
        }

        // ---------------------------------------------------------------------------- state
        struct Teeth { int edge; float pos; int len, w; };

        Mode mode = Off;
        int theme = -1, glowStep = 0, lastParam = -1, focusParam = -1;
        bool pose = false, focusOn = false, ignorePage = false, held = false, userWasDragging = false;
        float time = 0.0f, lvl = 0.0f, hitE = 0.0f, glass = 0.0f, crack = 0.0f, teeth = 0.0f, flash = 0.0f, pause = 0.0f, restoreT = 0.0f;
        float armA = 0.0f, armTy = 0.0f, focusValue = 0.0f;
        float burst = 0.0f, shake = 0.0f, punchArm = 0.0f, crackX = 0.0f, crackY = 0.0f, heldSince = 0.0f, hoverT = 0.0f, grudgeCool = 0.0f, bubbleT = 0.0f;
        int shakeX = 0, shakeY = 0, punchIdx = -1, hoverParam = -1, hoverTick = 0;
        juce::Point<int> grabbed, dragStart;
        juce::String bubble;
        juce::Point<int> focusPt;
        Char C;
        juce::Rectangle<int> stageRect, prevDirty;
        std::vector<juce::Rectangle<int>> tabRects;
        std::deque<Step> queue;
        std::vector<Shard> shards;
        std::vector<Tween> tweens;
        std::vector<std::vector<juce::Point<float>>> rays;
        std::vector<Teeth> teethList;
        std::map<int, Touched> touched;
        std::array<std::array<juce::Image, 5>, 2> imgs;
        juce::Random rnd { 2024 };
    };
}
