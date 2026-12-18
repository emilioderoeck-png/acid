#pragma once
#include <deque>
#include <map>
#include <set>
#include <vector>
#include "Monsters.h"

// ACIDsquared only. "PLEASE LET ME OUT": the character of the chosen theme punches through the glass of its stage and runs loose
// over the synth as a little gremlin: it sprints and zigzags about, yanks knobs to the extremes, stomps on buttons (twice, for fun),
// switches pages, goes after whatever you just touched and laughs about it. Every character has its own ways:
//   SKRIM  summons two helpers who mess with the knobs too         STATIC  merges with the logo and is "connected": it moves everything at once
//   MAW    speaks nonsense, makes noises and throws up green goo   RAZOR   teleports from place to place, and is French
//   AGENT  takes everything very seriously (straight lines, formal) LUNA   rides her motorbike round the synth, smoking You can pick it up with the mouse and drop it back in its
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
        std::function<juce::Rectangle<int>()> logoBounds;           // the neon logo (STATIC merges with it)
        std::function<void (bool)> batch;                           // begin / end one undo step for many changes at once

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
                        imgs[(size_t) pose][(size_t) gl] = Monsters::render (i, false, 1u, kScale, pose != 0, i == 5, (float) gl * 0.25f);       // (LUNA comes on her motorbike)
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
            dismissMinions();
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
                push (say (line (kFree), 1.5f));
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
                push (say (line (kHome), 1.2f));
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
            dismissMinions();
            held = false;
            mode = Outro;
            if (onHome) onHome();
            push (Step::make (Step::Restore));
            push (say (line (kHome), 1.6f));
            push (Step::make (Step::DropIn));
            push (Step::make (Step::GiveBack));
            push (Step::make (Step::Heal, 1.1f));
            push (Step::make (Step::GlassFade, 0.0f, 0.5f));
            push (Step::make (Step::SetMode, (float) Off));
        }

        // ---- picking him up
        bool hitTest (int x, int y) override
        {
            return mode == Out && C.out && ! C.hidden && ! inLogo && (held || bodyRect().contains (x, y));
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
            say2 (line (kGrab), 1.0f);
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
            dismissMinions();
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
                    say2 (line (kGrab), 1.1f);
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

            logoTarget = 0.0f;
            if (! held)
                stepActor (dt);
            updateMinions (dt);
            updateEffects (dt);
            logoFx += (logoTarget - logoFx) * juce::jmin (1.0f, dt * 6.0f);
            if (logoFx < 0.01f) logoFx = 0.0f;
            repaintDirty();
        }

        // one character's turn: its queue, or a new idea when the queue is empty; chatter; the walking picture
        void stepActor (float dt)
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

            if (mode == Out && bubbleT <= 0.0f && ! C.hidden && ! held)
            {
                nextChat -= dt;
                if (nextChat <= 0.0f) { say2 (line (kIdle), 1.7f); nextChat = 4.0f + rnd.nextFloat() * 7.0f; }
            }

            // blinking, and the second picture while walking
            pose = C.walking ? ((int) (C.ph / 3.14159f) % 2 == 0) : (std::fmod (time, 3.7f) < 0.16f);
            if (! helper) wasWalking = C.walking;
            C.walking = false;
        }

        // ---------------------------------------------------------------------------- SKRIM's helpers
        void updateMinions (float dt)
        {
            for (auto& m : minions)
            {
                swapBody (m.b);
                if (m.vanish > 0.0f)
                {
                    m.vanish -= dt;
                    C.size = 0.85f * juce::jmax (0.0f, m.vanish / 0.35f);
                    if (m.vanish <= 0.0f) { cancelAction(); queue.clear(); }
                }
                else if (m.spawn < 1.0f)
                {
                    m.spawn = juce::jmin (1.0f, m.spawn + dt * 2.2f);
                    const float u = m.spawn - 1.0f;
                    C.size = 0.85f * (1.0f + 2.7f * u * u * u + 1.7f * u * u);
                    C.z = std::sin (m.spawn * juce::MathConstants<float>::pi) * 10.0f;
                    if (m.spawn >= 1.0f) { C.size = 0.85f; C.z = 0.0f; }
                }
                else
                {
                    auto ms = juce::Desktop::getInstance().getMainMouseSource();
                    if (ms.isDragging() && getScreenBounds().contains (ms.getScreenPosition().toInt())) { cancelAction(); queue.clear(); pause = 1.2f; }
                    m.life -= dt;
                    if (m.life <= 0.0f)
                    {
                        cancelAction(); queue.clear();
                        m.vanish = 0.35f;
                        rings.push_back ({ C.x, C.y, 0.0f, 1 });
                        bubbleT = 0.0f;
                    }
                    else
                    {
                        helper = true;
                        stepActor (dt);
                        helper = false;
                    }
                }
                bubbleT = juce::jmax (0.0f, bubbleT - dt);
                swapBody (m.b);
            }
            minions.erase (std::remove_if (minions.begin(), minions.end(), [] (const Minion& m) { return m.life <= 0.0f && m.vanish <= 0.0f; }), minions.end());
        }

        void dismissMinions()
        {
            for (auto& m : minions)
            {
                swapBody (m.b);
                cancelAction();
                queue.clear();
                rings.push_back ({ C.x, C.y, 0.0f, 1 });
                swapBody (m.b);
            }
            minions.clear();
            endLinks();
        }

        void summonMinions()
        {
            minions.clear();
            for (int k = 0; k < 2; ++k)
            {
                Minion m;
                m.b.C = C;
                m.b.C.x = juce::jlimit (30.0f, (float) getWidth() - 30.0f, C.x + (k == 0 ? -1.0f : 1.0f) * (70.0f + rnd.nextFloat() * 40.0f));
                m.b.C.size = 0.0f; m.b.C.z = 0.0f; m.b.C.face = k == 0 ? 1 : -1;
                m.life = 22.0f + rnd.nextFloat() * 8.0f;
                m.b.nextChat = 2.0f + rnd.nextFloat() * 3.0f;
                m.b.pause = 0.2f * (float) k;
                rings.push_back ({ m.b.C.x, m.b.C.y, 0.0f, 1 });
                minions.push_back (std::move (m));
            }
        }

        // ---------------------------------------------------------------------------- particles, goo, rings
        void emit (float x, float y, float vx, float vy, float life, float size, juce::uint32 col, int kind)
        {
            if (parts.size() < 160) parts.push_back ({ x, y, vx, vy, 0.0f, life, size, col, kind });
        }

        void updateEffects (float dt)
        {
            // LUNA: the cigarette and the exhaust
            if (theme == 5 && C.out && ! C.hidden && mode == Out)
            {
                smokeT -= dt;
                if (smokeT <= 0.0f)
                {
                    smokeT = 0.16f;
                    const auto tip = cigaretteTip();
                    emit (tip.x, tip.y, (rnd.nextFloat() - 0.4f) * 8.0f * (float) C.face, -16.0f - rnd.nextFloat() * 10.0f, 1.8f, 4.0f, 0xffd8d8e0, 0);
                }
                if (wasWalking && ((int) (time * 30.0f)) % 3 == 0)
                    emit (C.x - (float) C.face * 26.0f * C.size, C.y - 5.0f, -(float) C.face * (20.0f + rnd.nextFloat() * 20.0f), -6.0f - rnd.nextFloat() * 8.0f, 0.7f, 5.0f, 0xff8c8c96, 0);
            }
            for (auto& p : parts)
            {
                p.age += dt; p.x += p.vx * dt; p.y += p.vy * dt;
                if (p.kind == 1) p.vy += 300.0f * dt;
            }
            parts.erase (std::remove_if (parts.begin(), parts.end(), [] (const Part& p) { return p.age >= p.life; }), parts.end());

            for (auto& r : rings) r.age += dt;
            rings.erase (std::remove_if (rings.begin(), rings.end(), [] (const Ring& r) { return r.age > 0.5f; }), rings.end());

            // goo: it flies, then it splats and slowly dries
            for (auto& gx : goos)
            {
                gx.age += dt; gx.vy += 900.0f * dt; gx.x += gx.vx * dt; gx.y += gx.vy * dt;
            }
            for (auto it = goos.begin(); it != goos.end();)
                if (it->age >= it->life) { splats.push_back ({ it->tx, it->ty, 0.0f, (unsigned) rnd.nextInt (100000) }); it = goos.erase (it); }
                else ++it;
            for (auto& sp : splats) sp.age += dt;
            splats.erase (std::remove_if (splats.begin(), splats.end(), [] (const Splat& sp) { return sp.age > 8.0f; }), splats.end());
        }

        juce::Point<float> mouthPoint() const
        {
            // MAW's mouth is at cell (14, 17.5)
            return { C.x + (float) C.face * 4.0f * C.size, C.y - C.z - (28.0f - 17.5f) * C.size * (float) kScale };
        }

        juce::Point<float> cigaretteTip() const
        {
            // LUNA's mouth is at cell (16.5, 11.5) of her 28 x 28 picture, which looks to the right
            const float f = (float) C.face, sz = C.size * (float) kScale;
            return { C.x + f * (2.5f * sz + 8.0f * C.size), C.y - C.z - (28.0f - 11.5f) * sz };
        }

        void paint (juce::Graphics& g) override
        {
            if (mode == Off && ! shownAnything()) return;
            drawGlass (g);
            drawShards (g);
            if (held && stageRect.contains (grabbed)) drawDropZone (g);
            drawSplats (g);
            drawLogoFx (g);
            drawLinks (g);
            helperDrawing = true;
            for (auto& m : minions)
            {
                swapBody (m.b);
                if (C.out) { drawFocus (g); drawChar (g); drawBubble (g); }
                swapBody (m.b);
            }
            helperDrawing = false;
            if (C.out)
            {
                drawFocus (g);
                drawChar (g);
                drawBubble (g);
            }
            drawParts (g);
            drawGoos (g);
            drawRings (g);
        }

    private:
        static constexpr int kScale = 2;
        static constexpr int kImg = Monsters::N * kScale + 2 * Monsters::kPad;       // the sprite image is square
        enum Mode { Off = 0, Intro, Out, Outro };

        struct Step
        {
            enum T { Wait, GlassFade, TakeOver, Punch, Break, Hop, Walk, Turn, PressParam, PressTab, Dance, SetMode, Heal, Restore, GiveBack, Say, Land, DropIn,
                     Teleport, Vomit, Summon, Merge, Connected, Unmerge };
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
            bool out = false, walking = false, hidden = false;
            float tele = 0.0f;
        };

        // one character's own state: the main one lives in the members of the layer, helpers (SKRIM's) are swapped in and out of them
        struct Body
        {
            Char C;
            std::deque<Step> q;
            bool pose = false, focusOn = false;
            juce::Point<int> focusPt;
            int focusParam = -1, lastParam = -1;
            float focusValue = 0.0f, armA = 0.0f, armTy = 0.0f, pause = 0.0f, bubbleT = 0.0f, nextChat = 3.0f;
            juce::String bubble;
        };
        struct Minion { Body b; float spawn = 0.0f, life = 24.0f, vanish = 0.0f; };
        struct Part  { float x, y, vx, vy, age, life, size; juce::uint32 col; int kind; };      // smoke (0), sparks (1), dust (2)
        struct Goo   { float x, y, vx, vy, age, life, tx, ty; };
        struct Splat { float x, y, age; unsigned seed; };
        struct Ring  { float x, y, age; int kind; };                                              // a teleport flash (0), a portal (1)
        struct Link  { int param; bool toggle; float base, off, amp, f, ph, flipAt; bool flipped; juce::Point<int> aim; };

        void swapBody (Body& b)
        {
            std::swap (C, b.C); queue.swap (b.q);
            std::swap (pose, b.pose); std::swap (focusOn, b.focusOn); std::swap (focusPt, b.focusPt);
            std::swap (focusParam, b.focusParam); std::swap (lastParam, b.lastParam);
            std::swap (focusValue, b.focusValue); std::swap (armA, b.armA); std::swap (armTy, b.armTy);
            std::swap (pause, b.pause); std::swap (bubbleT, b.bubbleT); std::swap (nextChat, b.nextChat);
            std::swap (bubble, b.bubble);
        }

        void push (Step s) { queue.push_back (std::move (s)); }
        static Step say (const juce::String& t, float secs) { auto s = Step::make (Step::Say, secs); s.text = t; return s; }
        void say2 (const juce::String& t, float secs) { bubble = t; bubbleT = secs; }
        juce::Rectangle<int> bodyRect() const
        {
            const float w = theme == 5 ? 36.0f : 26.0f;                                         // (LUNA is wide: she is on a motorbike)
            return juce::Rectangle<int> ((int) (C.x - w * C.size), (int) (C.y - C.z - 62.0f * C.size), (int) (2.0f * w * C.size), (int) (66.0f * C.size));
        }

        // ---------------------------------------------------------------------------- what they say
        enum Line { kTwist = 0, kPress, kTab, kFree, kGrab, kLand, kHome, kIdle, kSummon, kTele, kVomit, kConnect, kBye, kLines };

        juce::String gibberish()
        {
            static const char* syl[] = { "GL", "BL", "NY", "ARG", "ORP", "BLO", "MWA", "SKL", "UUU", "GNA", "HR", "FLO", "ZOR", "BRR", "AP", "UB", "ORB", "EEP", "NOM", "GRR" };
            juce::String out;
            const int words = 1 + rnd.nextInt (3);
            for (int w = 0; w < words; ++w)
            {
                if (w > 0) out << " ";
                const int n = 2 + rnd.nextInt (2);
                for (int k = 0; k < n; ++k) out << syl[rnd.nextInt (20)];
            }
            out << (rnd.nextInt (3) == 0 ? "!" : (rnd.nextInt (4) == 0 ? "?" : ""));
            return out;
        }

        juce::String line (int kind)
        {
            // '|' separates the lines of one kind. MAW's twist, press, tab and idle lines are made up on the spot.
            static const char* const L[6][kLines] = {
                // SKRIM: a punk gremlin
                { "HEHEHE|OOPS.|MINE NOW|NOPE|BETTER?|WHOOPS|TOO LOUD?|FIX IT|BYE KNOB|HEH.",
                  "CLICK!|STOMP!|HEH.|OFF!|ON! OFF! ON!",
                  "SURPRISE!|LOOK OVER HERE!|NEW PAGE WHO DIS",
                  "FREEDOM!|SMASH!|I'M OUT!",
                  "LET GO!|PUT ME DOWN!|HEY!|NOOO!|BITE!|HELP!",
                  "RUDE.|OW.|WOW.|REALLY?|OKAY OKAY.",
                  "I'LL BE BACK.|FINE.|BORING.",
                  "HEH HEH|*SNIFF*|SO MUCH TO BREAK",
                  "GET 'EM BOYS!|ASSEMBLE!|TO ME!",
                  "POOF!", "BLEH", "", "BYE!" },
                // STATIC: a TV
                { "TUNING IN.|NO SIGNAL.|STAND BY.|CHANGING CHANNEL|BZZT|INTERFERENCE.|STATIC IS LOVE.",
                  "CHANNEL 3!|BZZZT|CLICK|ZAP!",
                  "NEXT CHANNEL!|FLIPPING.",
                  "BREAKING NEWS!|WE ARE LIVE!",
                  "SIGNAL LOST!|BZZT NO!|STOP!|VERTICAL HOLD!",
                  "BZZT.|CONNECTION LOST.|REBOOTING.",
                  "STAY TUNED.|WE'LL BE RIGHT BACK.",
                  "BZZT.|KSSSH|TEST PATTERN.|NOTHING ON.",
                  "", "", "", "CONNECTING...|I AM THE SIGNAL.|I AM THE SYNTH.|IN THE WIRES.", "DISCONNECTED." },
                // MAW: noises
                { "", "", "", "NYAAARGH!|GRAAAH!", "GLORP!|NYARGH!|MWAAAH!|BLUBBB", "BLEH.|SPLORT.|BLORP.", "GLORB.|NOM NOM.", "",
                  "", "", "BLEARGH!|BLORP!|HURRRK|GLUUURP|BWAAARF!", "", "NOM." },
                // RAZOR: French
                { "VOILA!|OH LA LA|ZUT ALORS!|MAIS NON!|PARFAIT.|QUEL HORREUR!|SACRE BLEU!|ET VOILA!",
                  "HOP LA!|OUI OUI|VOILA|ALLEZ!",
                  "BONJOUR!|ALLONS-Y!|PAR ICI!",
                  "LIBERTE!|ENFIN LIBRE!|BONJOUR PARIS!",
                  "MON DIEU!|LACHE MOI!|PARDON?!|SCANDALEUX!",
                  "MERDE.|QUELLE HONTE.|AIE!|C'EST LA VIE.",
                  "AU REVOIR!|A BIENTOT!|ADIEU.",
                  "BONJOUR.|OH LA LA.|C'EST LA VIE.|J'ADORE.|UN CROISSANT?",
                  "", "POUF!|HOP!|VOILA!|ZUT!", "", "", "ADIEU." },
                // AGENT: very serious
                { "AFFIRMATIVE.|ADJUSTING.|UNDER CONTROL.|NOTED.|FOR YOUR OWN GOOD.|PROCEEDING AS PLANNED.|THIS IS A SECURITY MATTER.",
                  "CONFIRMED.|ACTIVATING.|SWITCH SECURED.|AS PER PROTOCOL.",
                  "RELOCATING.|MOVING TO THE NEXT SECTOR.",
                  "I AM IN.|OPERATION STARTED.|MISSION BEGINS.",
                  "UNHAND ME.|THIS IS UNACCEPTABLE.|RELEASE ME IMMEDIATELY.|I WILL FILE A REPORT.",
                  "NOTED.|A MINOR SETBACK.|CONTINUING.",
                  "MISSION ABORTED.|RETURNING TO BASE.",
                  "ALL QUIET.|STAYING VIGILANT.|REPORTING IN.|COPY THAT.|SECTOR CLEAR.",
                  "", "", "", "", "OVER AND OUT." },
                // LUNA: bored and cool
                { "VROOM.|WHATEVER.|TOO SLOW.|KEEP UP.|BORED.|HOW'S THAT?|OOPS. NOT.",
                  "BRRM.|CLICK.|WHATEVER.",
                  "NEXT STOP.|SCENIC ROUTE.",
                  "FINALLY.|HIT THE ROAD.|ROAD TRIP.",
                  "WATCH THE LEATHER.|HANDS OFF.|I WILL RUN YOU OVER.|HEY.",
                  "SMOOTH.|WHATEVER.|NOT COOL.",
                  "SEE YA.|BACK TO THE GARAGE.",
                  "*PUFF*|VROOM VROOM.|NICE NIGHT.|LIVE FAST.|*SIGH*",
                  "", "", "", "", "LATER." } };
            const int th = juce::jlimit (0, 5, theme);
            if (th == 2 && (kind == kTwist || kind == kPress || kind == kTab || kind == kIdle)) return gibberish();
            const auto sa = juce::StringArray::fromTokens (juce::String (L[th][juce::jlimit (0, (int) kLines - 1, kind)]), "|", "");
            return sa.isEmpty() ? juce::String() : sa[rnd.nextInt (sa.size())];
        }
        int floorY() const { return stageRect.getBottom() - 8; }
        bool shownAnything() const { return ! minions.empty() || ! parts.empty() || ! goos.empty() || ! splats.empty() || ! rings.empty() || logoFx > 0.0f || ! links.empty() || glass > 0.0f || teeth > 0.0f || crack > 0.0f || flash > 0.0f || burst > 0.0f || bubbleT > 0.0f || ! shards.empty() || C.out; }

        // ---------------------------------------------------------------------------- what to do next
        // get to a place the way this character does it
        void go (float x, float y)
        {
            switch (theme)
            {
                case 3:                                                                   // RAZOR teleports (mostly)
                    if (rnd.nextFloat() < 0.88f) { push (Step::make (Step::Teleport, x, y)); return; }
                    push (Step::make (Step::Walk, x, y, 170.0f, 1.0f + rnd.nextFloat() * 5.0f));
                    return;
                case 4:                                                                   // AGENT: straight legs, at right angles, at a steady pace
                    push (Step::make (Step::Walk, x, y, 150.0f, -1.0f));
                    return;
                case 5:                                                                   // LUNA rides: fast, in wide curves
                    push (Step::make (Step::Walk, x, y, 300.0f, 100.0f + rnd.nextFloat() * 20.0f));
                    return;
                case 2:                                                                   // MAW waddles about
                    push (Step::make (Step::Walk, x, y, 105.0f, 50.0f + rnd.nextFloat() * 20.0f));
                    return;
                default:                                                                  // SKRIM, STATIC: sprints, stops, zigzags
                    push (Step::make (Step::Walk, x, y, 170.0f, 1.0f + rnd.nextFloat() * 5.0f));
                    return;
            }
        }

        void taunt (float chance = 0.5f, int kind = kTwist)
        {
            if (rnd.nextFloat() > chance) return;
            push (say (line (kind), kind == kTwist && theme == 4 ? 1.8f : 1.3f));
        }

        // yank a knob somewhere else; far = all the way to the other end (AGENT never yanks: he sets it carefully)
        void twist (const Target& t, bool far)
        {
            const bool careful = theme == 4;
            if (careful) far = false;
            const float cur = getNorm (t.param);
            const float lo = (t.param == AE_S) ? 0.35f : 0.04f, hi = 0.96f;
            float to;
            if (far) to = cur < 0.5f ? hi - rnd.nextFloat() * 0.1f : lo + rnd.nextFloat() * 0.1f;
            else
            {
                to = cur + (careful ? 0.18f + 0.2f * rnd.nextFloat() : 0.3f + 0.4f * rnd.nextFloat()) * (rnd.nextBool() ? 1.0f : -1.0f);
                if (to < lo || to > hi) to = cur + (cur - to);                            // bounce off the ends
                to = juce::jlimit (lo, hi, to);
                if (std::abs (to - cur) < 0.15f) to = cur < 0.5f ? cur + 0.3f : cur - 0.3f;
            }
            to = juce::jlimit (lo, hi, to);
            if (careful) to = std::round (to * 20.0f) / 20.0f;                           // a tidy value
            const bool left = t.aim.x > 90;
            const float sx = (float) (left ? t.aim.x - 40 : t.aim.x + 40), sy = (float) juce::jmax (80, t.aim.y + 24);
            go (sx, sy);
            if (theme == 2 && rnd.nextFloat() < 0.55f)                                   // MAW throws up on it first
            {
                auto v = Step::make (Step::Vomit);
                v.aim = t.aim; v.face = left ? 1 : -1;
                push (v);
            }
            auto s = Step::make (Step::Turn, to, 0.0f, 0.0f, careful ? 0.0f : 1.0f);
            s.i = t.param; s.aim = t.aim; s.face = left ? 1 : -1;
            push (s);
            lastParam = t.param;
        }

        void stomp (const Target& t)
        {
            go ((float) t.aim.x, (float) (t.aim.y + 38));
            auto s = Step::make (Step::PressParam, 0.0f, 0.0f, 0.0f, theme == 4 ? 0.0f : 1.0f);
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
                if (t.param < 0 || inUse.count (t.param) != 0 || ! mayTouch (t.param, getReal)) continue;
                const float d = t.b.contains (p) ? 0.0f : (float) t.aim.getDistanceFrom (p);
                if (d < bd) { bd = d; best = t; }
            }
            if (best.param < 0 || bd > 90.0f) return;
            queue.clear();
            push (Step::make (Step::Wait, 0.3f + rnd.nextFloat() * 0.6f));
            if (best.kind == kToggle) { stomp (best); if (theme != 4 && rnd.nextFloat() < 0.4f) stomp (best); taunt (0.9f, kPress); }
            else { twist (best, true); taunt (0.9f); }
            pause = 0.3f;
        }

        void brain()
        {
            if (! findTargets) return;
            const auto all = findTargets();
            std::vector<Target> knobs, toggles;
            for (const auto& t : all)
            {
                if (t.param < 0 || t.param == lastParam || inUse.count (t.param) != 0 || ! mayTouch (t.param, getReal)) continue;
                (t.kind == kToggle ? toggles : knobs).push_back (t);
            }
            const float r = rnd.nextFloat(), sp = rnd.nextFloat();
            push (Step::make (Step::Wait, theme == 4 ? 0.5f + rnd.nextFloat() * 0.9f : 0.1f + rnd.nextFloat() * 0.7f));

            // each character's own trick
            if (! helper)
            {
                if (theme == 0 && minions.empty() && sp < 0.11f) { push (Step::make (Step::Summon)); return; }
                if (theme == 1 && logoBounds && sp < 0.09f && time - lastConnect > 25.0f) { planConnect(); return; }
            }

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
                    if (theme != 4 && rnd.nextFloat() < 0.3f) stomp (toggles[(size_t) ix]);   // and back, just to be annoying
                    toggles.erase (toggles.begin() + ix);
                }
                taunt (0.7f, kPress);
            }
            else if (r < 0.70f && ! tabRects.empty())                                       // change the page under your nose
            {
                const int k = rnd.nextInt ((int) tabRects.size());
                const auto tb = tabRects[(size_t) k];
                go ((float) tb.getCentreX(), (float) (tb.getBottom() + 40));
                auto s = Step::make (Step::PressTab, 0.0f, 0.0f, 0.0f, theme == 4 ? 0.0f : 1.0f);
                s.i = k; s.aim = tb.getCentre();
                push (s);
                taunt (0.5f, kTab);
            }
            else if (r < 0.80f)                                                              // zoomies
            {
                const int n = 3 + rnd.nextInt (3);
                for (int k = 0; k < n; ++k)
                    go (40.0f + rnd.nextFloat() * (float) (getWidth() - 80), 200.0f + rnd.nextFloat() * (float) (getHeight() - 230));
            }
            else if (r < 0.90f)                                                              // runs to your cursor and dances on it
            {
                auto ms = juce::Desktop::getInstance().getMainMouseSource();
                const auto p = getLocalPoint (nullptr, ms.getScreenPosition()).toInt();
                if (getLocalBounds().contains (p)) go ((float) p.x + 30.0f, (float) p.y + 36.0f);
                push (Step::make (Step::Dance, 1.6f + rnd.nextFloat(), 0.0f, 0.0f, theme == 4 ? 0.0f : 1.0f));
                taunt (0.8f);
            }
            else
            {
                push (Step::make (Step::Dance, 1.6f + rnd.nextFloat() * 1.4f, 0.0f, 0.0f, theme == 4 ? 0.0f : 1.0f));
                taunt (0.5f);
            }
        }

        // STATIC: to the logo, into it, and then everything on the page moves at once
        void planConnect()
        {
            lastConnect = time;
            const auto lb = logoBounds();
            go ((float) lb.getCentreX(), (float) lb.getBottom() + 44.0f);
            push (Step::make (Step::Merge));
            push (Step::make (Step::Connected, 12.0f + rnd.nextFloat() * 3.0f));
            push (Step::make (Step::Unmerge));
            push (Step::make (Step::Hop, (float) lb.getCentreX() + 60.0f + rnd.nextFloat() * 160.0f, (float) lb.getBottom() + 130.0f + rnd.nextFloat() * 120.0f, 0.5f, 26.0f));
            push (say (line (kBye), 1.4f));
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
                    inLogo = merging = false;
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
                    // styles: -1 AGENT (one straight leg at a time), 0 plain, 1 gremlin, 2 LUNA's motorbike, 3 MAW's waddle
                    const int style = s.d < 0.0f ? -1 : (s.d >= 100.0f ? 2 : (s.d >= 50.0f ? 3 : (s.d > 0.0f ? 1 : 0)));
                    const float sp = s.c > 0.0f ? s.c : 120.0f;
                    const float fullDist = std::hypot (s.a - C.x, s.b - C.y);
                    if (fullDist < 2.0f || s.t > 9.0f) { C.rot = 0.0f; C.z = 0.0f; C.sq = 0.0f; return true; }
                    float dx = s.a - C.x, dy = s.b - C.y;
                    if (style == -1) { if (std::abs (dx) > 2.0f) dy = 0.0f; else dx = 0.0f; }
                    const float d = std::hypot (dx, dy);
                    if (d < 0.01f) return true;
                    float speed = sp, lx = 0.0f, ly = 0.0f;
                    if (style == 1)
                    {
                        const float burstK = 0.5f + 0.5f * std::sin (s.t * 4.3f + s.d * 3.0f);          // sprint, nearly stop, sprint
                        speed = sp * (0.35f + 1.4f * burstK);
                        const float lat = std::cos (s.t * 8.0f + s.d) * 140.0f * juce::jmin (1.0f, d / 70.0f);    // zigzag
                        lx = -dy / d * lat; ly = dx / d * lat;
                    }
                    else if (style == 2)
                    {
                        speed = sp * juce::jmin (1.0f, 0.22f + fullDist / 140.0f);                      // brakes into the stop
                        const float lat = std::sin (s.t * 2.4f + s.d) * 70.0f * juce::jmin (1.0f, d / 160.0f);   // wide curves
                        lx = -dy / d * lat; ly = dx / d * lat;
                    }
                    else if (style == 3)
                        speed = sp * (0.2f + 0.8f * juce::jmax (0.0f, 0.5f + 0.5f * std::sin (s.t * 2.3f + s.d)));   // lurches, stops, lurches
                    const float st = juce::jmin (d, speed * dt);
                    C.x += dx / d * st + lx * dt; C.y += dy / d * st + ly * dt;
                    C.x = juce::jlimit (16.0f, (float) getWidth() - 16.0f, C.x);
                    C.y = juce::jlimit (60.0f, (float) getHeight() - 2.0f, C.y);
                    if (std::abs (dx) > 3.0f) C.face = dx > 0.0f ? 1 : -1;
                    switch (style)
                    {
                        case 1:
                        {
                            C.ph += dt * 17.0f;
                            C.rot = std::sin (C.ph) * 0.17f;
                            C.z = std::abs (std::sin (C.ph)) * 6.0f;
                            const float ph = std::fmod (s.t + s.d, 1.15f);                              // now and then a big leap
                            if (ph < 0.3f) C.z += std::sin (ph / 0.3f * juce::MathConstants<float>::pi) * 15.0f;
                            break;
                        }
                        case 2:
                        {
                            C.ph += dt * 20.0f;
                            C.rot = lx != 0.0f || ly != 0.0f ? juce::jlimit (-0.12f, 0.12f, (lx * (float) C.face) * 0.0016f) : 0.0f;       // leans into the curve
                            C.z = 0.6f * std::sin (C.ph);                                               // the engine shakes it
                            if (fullDist > 150.0f && std::fmod (s.t + s.d * 0.1f, 3.0f) < 0.45f) C.rot = -0.2f * (float) C.face;      // a wheelie
                            if (fullDist < 70.0f && speed > 60.0f && ((int) (time * 30.0f)) % 2 == 0)                              // skidding to a stop
                                emit (C.x - (float) C.face * 24.0f, C.y - 2.0f, -(float) C.face * (30.0f + rnd.nextFloat() * 40.0f), -10.0f - rnd.nextFloat() * 14.0f, 0.5f, 6.0f, 0xffb4a58c, 2);
                            break;
                        }
                        case 3:
                            C.ph += dt * 7.0f;
                            C.rot = std::sin (C.ph) * 0.2f;
                            C.sq = 0.06f * std::sin (C.ph * 2.0f);
                            C.z = std::abs (std::sin (C.ph)) * 2.0f;
                            break;
                        default:
                            C.ph += dt * 13.0f;
                            C.rot = std::sin (C.ph) * (style == -1 ? 0.03f : 0.09f);                    // (AGENT hardly sways)
                            C.z = std::abs (std::sin (C.ph)) * (style == -1 ? 1.5f : 3.0f);
                            break;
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
                        if (inUse.count (s.i) != 0) return true;                       // somebody else has that knob
                        inUse.insert (s.i);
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
                        say2 (line (kLand), 1.3f);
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

                case Step::Teleport:                                                       // RAZOR: squeezed to a line, gone, and there again
                {
                    constexpr float t1 = 0.16f, gap = 0.07f, t2 = 0.18f;
                    const juce::uint32 neon = Monsters::kThemes[(size_t) juce::jlimit (0, Monsters::kCount - 1, theme)].neon;
                    if (! s.started)
                    {
                        s.started = true;
                        if (std::abs (s.a - C.x) > 3.0f) C.face = s.a > C.x ? 1 : -1;
                        rings.push_back ({ C.x, C.y, 0.0f, 0 });
                        for (int k = 0; k < 8; ++k)
                            emit (C.x + (rnd.nextFloat() - 0.5f) * 30.0f, C.y - 10.0f - rnd.nextFloat() * 40.0f, (rnd.nextFloat() - 0.5f) * 140.0f, -40.0f - rnd.nextFloat() * 80.0f, 0.5f, 4.0f, neon, 1);
                        if (rnd.nextFloat() < 0.3f) say2 (line (kTele), 0.9f);
                    }
                    if (s.t < t1) { C.tele = s.t / t1; return false; }
                    if (s.t < t1 + gap) { C.tele = 1.0f; C.hidden = true; return false; }
                    if (! s.fired)
                    {
                        s.fired = true;
                        C.x = juce::jlimit (16.0f, (float) getWidth() - 16.0f, s.a);
                        C.y = juce::jlimit (60.0f, (float) getHeight() - 2.0f, s.b);
                        rings.push_back ({ C.x, C.y, 0.0f, 0 });
                        for (int k = 0; k < 8; ++k)
                            emit (C.x + (rnd.nextFloat() - 0.5f) * 30.0f, C.y - 10.0f - rnd.nextFloat() * 40.0f, (rnd.nextFloat() - 0.5f) * 140.0f, -40.0f - rnd.nextFloat() * 80.0f, 0.5f, 4.0f, neon, 1);
                    }
                    C.hidden = false;
                    const float u = juce::jmin (1.0f, (s.t - t1 - gap) / t2);
                    C.tele = 1.0f - u;
                    if (u >= 1.0f) { C.tele = 0.0f; return true; }
                    return false;
                }

                case Step::Vomit:                                                          // MAW: a heave, and green goo on the knob
                {
                    const float heave = 0.8f;
                    if (! s.started) { s.started = true; C.face = s.face; say2 (line (kVomit), 1.3f); }
                    if (s.t < heave)
                    {
                        C.sq = 0.10f * std::abs (std::sin (s.t * 22.0f));
                        C.rot = std::sin (s.t * 30.0f) * 0.06f;
                        return false;
                    }
                    if (! s.fired)
                    {
                        s.fired = true;
                        const auto m = mouthPoint();
                        for (int k = 0; k < 9; ++k)
                        {
                            const float T = 0.45f + rnd.nextFloat() * 0.2f;
                            const float ex = (float) s.aim.x + (rnd.nextFloat() - 0.5f) * 26.0f, ey = (float) s.aim.y + (rnd.nextFloat() - 0.5f) * 18.0f;
                            goos.push_back ({ m.x, m.y, (ex - m.x) / T, (ey - m.y) / T - 450.0f * T, 0.0f, T, ex, ey });
                        }
                    }
                    C.sq = 0.06f; C.rot = 0.0f;
                    if (s.t < heave + 0.7f) return false;
                    C.sq = 0.0f;
                    return true;
                }

                case Step::Summon:                                                         // SKRIM: calls two helpers
                {
                    if (! s.started) { s.started = true; say2 (line (kSummon), 1.6f); }
                    const float k = std::sin (s.t * 16.0f);
                    C.z = std::abs (k) * 9.0f; C.rot = k * 0.12f; C.ph += dt * 16.0f; C.walking = true;
                    if (! s.fired && s.t > 0.5f) { s.fired = true; summonMinions(); }
                    if (s.t >= 1.6f) { C.z = 0.0f; C.rot = 0.0f; return true; }
                    return false;
                }

                case Step::Merge:                                                          // STATIC: into the logo
                {
                    const auto lb = logoBounds ? logoBounds() : juce::Rectangle<int> (10, 10, 100, 40);
                    if (! s.started) { s.started = true; merging = true; s.fx = C.x; s.fy = C.y; say2 (line (kConnect), 1.0f); }
                    logoTarget = 1.0f;
                    const float u = juce::jmin (1.0f, s.t / 0.8f);
                    C.x = s.fx + ((float) lb.getCentreX() - s.fx) * u;
                    C.y = s.fy + ((float) lb.getCentreY() + 20.0f - s.fy) * u;
                    C.size = 1.0f - 0.8f * u;
                    C.tele = u * 0.6f;
                    C.z = std::sin (u * juce::MathConstants<float>::pi) * 20.0f;
                    if (u >= 1.0f) { inLogo = true; C.tele = 0.0f; C.z = 0.0f; rings.push_back ({ (float) lb.getCentreX(), (float) lb.getCentreY() + 20.0f, 0.0f, 0 }); return true; }
                    return false;
                }

                case Step::Connected:
                {
                    logoTarget = 1.0f;
                    if (! s.started) { s.started = true; startLinks(); }
                    runLinks (s.t, s.a);
                    if (s.t >= s.a) { endLinks(); return true; }
                    return false;
                }

                case Step::Unmerge:
                {
                    const auto lb = logoBounds ? logoBounds() : juce::Rectangle<int> (10, 10, 100, 40);
                    if (! s.started)
                    {
                        s.started = true; inLogo = false;
                        C.x = (float) lb.getCentreX(); s.fy = (float) lb.getCentreY() + 20.0f; C.y = s.fy; C.size = 0.2f;
                        rings.push_back ({ C.x, C.y, 0.0f, 0 });
                    }
                    const float u = juce::jmin (1.0f, s.t / 0.6f);
                    logoTarget = 1.0f - u;
                    C.y = s.fy + ((float) lb.getBottom() + 60.0f - s.fy) * u;
                    C.size = 0.2f + 0.8f * u;
                    C.z = std::sin (u * juce::MathConstants<float>::pi) * 16.0f;
                    if (u >= 1.0f) { merging = false; C.size = 1.0f; C.z = 0.0f; return true; }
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
            inUse.erase (param);
            focusOn = false; armA = 0.0f;
        }

        void cancelAction()
        {
            if (! queue.empty() && queue.front().type == Step::Turn && queue.front().started)
                endFocus (queue.front().i);
            endLinks();
            unhide();
            focusOn = false; armA = 0.0f;
            C.sq = 0.0f; C.tele = 0.0f; C.hidden = false;
        }

        // STATIC, interrupted inside the logo: he pops out underneath it
        void unhide()
        {
            if (! merging) return;
            merging = false; inLogo = false;
            C.size = 1.0f;
            if (logoBounds) { const auto lb = logoBounds(); C.x = (float) lb.getCentreX(); C.y = (float) lb.getBottom() + 60.0f; }
        }

        // ---------------------------------------------------------------------------- STATIC is connected: everything on the page moves at once
        void startLinks()
        {
            links.clear();
            if (! findTargets) return;
            if (batch) batch (true);
            for (const auto& t : findTargets())
            {
                if (links.size() >= 44) break;
                if (t.param < 0 || inUse.count (t.param) != 0 || ! mayTouch (t.param, getReal)) continue;
                Link L;
                L.param = t.param; L.toggle = t.kind == kToggle; L.aim = t.aim;
                L.base = getNorm (t.param);
                const float lo = t.param == AE_S ? 0.35f : 0.04f, hi = 0.96f;
                L.off = juce::jlimit (lo - L.base, hi - L.base, (rnd.nextFloat() - 0.5f) * 0.5f);
                L.amp = 0.08f + rnd.nextFloat() * 0.17f;
                L.f = 0.25f + rnd.nextFloat() * 0.9f;
                L.ph = rnd.nextFloat() * 6.2831853f;
                L.flipAt = (L.toggle && rnd.nextFloat() < 0.3f) ? 1.5f + rnd.nextFloat() * 8.0f : -1.0f;
                L.flipped = false;
                if (touched.find (t.param) == touched.end()) touched[t.param] = { L.base, L.base };
                inUse.insert (t.param);
                if (gesture) gesture (t.param, true);
                links.push_back (L);
            }
        }

        void runLinks (float t, float total)
        {
            const float env = juce::jmin (1.0f, t) * juce::jmin (1.0f, juce::jmax (0.0f, total - t) / 1.5f);
            const float prog = juce::jmin (1.0f, t / (total * 0.6f));
            for (auto& L : links)
            {
                if (L.toggle)
                {
                    if (L.flipAt >= 0.0f && ! L.flipped && t >= L.flipAt)
                    {
                        L.flipped = true;
                        const float to = L.base > 0.5f ? 0.0f : 1.0f;
                        setNorm (L.param, to);
                        touched[L.param].last = to;
                    }
                    continue;
                }
                const float lo = L.param == AE_S ? 0.35f : 0.03f, hi = 0.97f;
                const float v = juce::jlimit (lo, hi, L.base + L.off * prog + L.amp * env * std::sin (6.2831853f * L.f * t + L.ph));
                setNorm (L.param, v);
                touched[L.param].last = v;
            }
        }

        void endLinks()
        {
            if (links.empty()) return;
            for (auto& L : links)
            {
                if (gesture) gesture (L.param, false);
                inUse.erase (L.param);
            }
            links.clear();
            if (batch) batch (false);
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
            if (! im.isValid() || C.hidden || inLogoNow()) return;
            const float px = (float) kImg * 0.5f, py = (float) Monsters::kPad + (float) Monsters::N * (float) kScale;       // the feet
            const float x = std::round (C.x), y = std::round (C.y - C.z);
            if (! held)
            {
                g.setColour (juce::Colours::black.withAlpha (0.22f));
                g.fillEllipse (C.x - 20.0f * C.size * (1.0f - juce::jmin (0.5f, C.z / 80.0f)), C.y - 2.0f, 40.0f * C.size * (1.0f - juce::jmin (0.5f, C.z / 80.0f)), 6.0f);
            }
            auto tf = juce::AffineTransform::translation (-px, -py)
                          .scaled ((float) C.face * C.size * (1.0f + C.sq * 0.6f) * (1.0f - 0.9f * C.tele), C.size * (1.0f - C.sq) * (1.0f + 0.5f * C.tele))
                          .rotated (C.rot)
                          .translated (x, y);
            g.setColour (juce::Colours::black);                              // (an image is drawn with the alpha of the current colour)
            g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
            g.drawImageTransformed (im, tf, false);

            if (theme == 1 && hash2 ((int) (time * 20.0f), 7) < 0.12f)                // STATIC: the picture tears now and then
            {
                const int bandY = (int) (y - 56.0f * C.size + hash2 ((int) (time * 20.0f), 8) * 50.0f * C.size);
                g.saveState();
                g.reduceClipRegion (juce::Rectangle<int> ((int) x - 60, bandY, 120, 8));
                g.drawImageTransformed (im, tf.translated ((hash2 ((int) (time * 20.0f), 9) - 0.5f) * 16.0f, 0.0f), false);
                g.restoreState();
            }

            if (theme == 5)                                                           // LUNA's cigarette
            {
                const auto tip = cigaretteTip();
                const float f = (float) C.face, len = 8.0f * C.size, x0 = tip.x - f * len;
                g.setColour (juce::Colour (0xfff1ece0));
                g.fillRect (juce::jmin (x0, tip.x), tip.y - 1.0f, len, 3.0f);
                g.setColour (juce::Colour (0xffff7a1c).withAlpha (0.7f + 0.3f * std::sin (time * 9.0f)));
                g.fillRect (f > 0.0f ? tip.x - 2.0f : tip.x, tip.y - 1.0f, 2.0f, 3.0f);
            }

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
            if (bubbleT <= 0.0f || bubble.isEmpty() || C.hidden || inLogoNow()) return;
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

        // the main character is inside the logo (helpers never are)
        bool inLogoNow() const { return inLogo && ! helperDrawing; }

        void drawSplats (juce::Graphics& g) const
        {
            for (const auto& sp : splats)
            {
                const float fade = sp.age > 6.0f ? 1.0f - (sp.age - 6.0f) / 2.0f : 1.0f;
                const juce::Colour dark (0xff1f3a08), lite (0xffa6ff2e), shine (0xfff0ffc0);
                for (int k = 0; k < 6; ++k)
                {
                    const int ox = (int) ((hash2 ((int) sp.seed, k) - 0.5f) * 30.0f) / 2 * 2, oy = (int) ((hash2 ((int) sp.seed, k + 9) - 0.5f) * 16.0f) / 2 * 2;
                    const int sz = 8 + (int) (hash2 ((int) sp.seed, k + 20) * 8.0f) / 2 * 2;
                    const int x = (int) sp.x + ox - sz / 2, y = (int) sp.y + oy - sz / 2;
                    g.setColour (dark.withAlpha (fade)); g.fillRect (x - 2, y - 2, sz + 4, sz + 4);
                    g.setColour (lite.withAlpha (fade)); g.fillRect (x, y, sz, sz);
                    g.setColour (shine.withAlpha (0.8f * fade)); g.fillRect (x + 2, y + 2, 2, 2);
                }
                for (int k = 0; k < 3; ++k)                                           // drips
                {
                    const int x = (int) sp.x - 10 + k * 10 + (int) (hash2 ((int) sp.seed, k + 40) * 4.0f);
                    const int len = (int) juce::jmin (6.0f + 22.0f * hash2 ((int) sp.seed, k + 50), 4.0f + sp.age * 6.0f) / 2 * 2;
                    g.setColour (dark.withAlpha (fade)); g.fillRect (x - 1, (int) sp.y + 4, 6, len + 2);
                    g.setColour (lite.withAlpha (fade)); g.fillRect (x, (int) sp.y + 4, 4, len);
                }
            }
        }

        void drawGoos (juce::Graphics& g) const
        {
            for (const auto& gx : goos)
            {
                const int x = (int) gx.x / 2 * 2, y = (int) gx.y / 2 * 2;
                g.setColour (juce::Colour (0xff1f3a08)); g.fillRect (x - 5, y - 5, 10, 10);
                g.setColour (juce::Colour (0xffa6ff2e)); g.fillRect (x - 3, y - 3, 6, 6);
            }
        }

        void drawParts (juce::Graphics& g) const
        {
            for (const auto& p : parts)
            {
                const float u = p.age / p.life;
                const int sz = (int) (p.size * (p.kind == 0 ? 1.0f + 1.8f * u : 1.0f)) / 2 * 2 + 2;
                const float a = p.kind == 1 ? 1.0f - u : 0.55f * (1.0f - u);
                g.setColour (juce::Colour (p.col).withAlpha (a));
                g.fillRect ((int) p.x / 2 * 2 - sz / 2, (int) p.y / 2 * 2 - sz / 2, sz, sz);
            }
        }

        void drawRings (juce::Graphics& g) const
        {
            const auto& th = Monsters::kThemes[(size_t) juce::jlimit (0, Monsters::kCount - 1, theme)];
            for (const auto& r : rings)
            {
                const float u = r.age / 0.5f;
                const int rad = (int) (6.0f + u * (r.kind == 0 ? 60.0f : 36.0f)) / 4 * 4;
                g.setColour (juce::Colour (r.kind == 0 ? th.neon : th.accent).withAlpha (juce::jmax (0.0f, 1.0f - u)));
                if (r.kind == 0) g.drawRect ((int) r.x - rad / 2, (int) r.y - rad - 10, rad, rad * 2, 4);          // a tall pixel flash
                else             g.drawRect ((int) r.x - rad, (int) r.y - rad / 2, rad * 2, rad, 4);                // a flat portal ring on the floor
            }
        }

        // STATIC inside the logo: the sign breaks up and glows
        void drawLogoFx (juce::Graphics& g) const
        {
            if (logoFx <= 0.0f || ! logoBounds) return;
            const auto& th = Monsters::kThemes[(size_t) juce::jlimit (0, Monsters::kCount - 1, theme)];
            const auto lb = logoBounds();
            const juce::Colour neon (th.neon), accent (th.accent);
            g.setColour (neon.withAlpha ((0.45f + 0.35f * std::sin (time * 14.0f)) * logoFx));
            g.drawRect (lb.expanded (4), 3);
            const int tick = (int) (time * 24.0f);
            for (int k = 0; k < 7; ++k)                                                // bands of static
            {
                const int y = lb.getY() + (int) (hash2 (tick, k) * (float) lb.getHeight()) / 2 * 2;
                const int w = 10 + (int) (hash2 (tick, k + 20) * (float) lb.getWidth());
                const int x = lb.getX() + (int) (hash2 (tick, k + 40) * (float) (lb.getWidth() - w + 1));
                g.setColour ((k % 2 ? neon : accent).withAlpha (0.6f * logoFx));
                g.fillRect (x, y, w, 2 + (k % 3) * 2);
            }
            if (! links.empty())
            {
                const juce::String t = "CONNECTED";
                const int w = Monsters::Font::width (t, 2);
                g.setColour (juce::Colour (0xff0e0d10)); g.fillRect (lb.getCentreX() - w / 2 - 6, lb.getBottom() + 6, w + 12, 22);
                g.setColour (neon); g.drawRect (lb.getCentreX() - w / 2 - 6, lb.getBottom() + 6, w + 12, 22, 2);
                Monsters::Font::draw (g, t, lb.getCentreX() - w / 2, lb.getBottom() + 13, 2, juce::Colour (0xfff1ece0));
            }
        }

        // ...and the lightning from it to everything it controls
        void drawLinks (juce::Graphics& g) const
        {
            if (links.empty() || ! logoBounds) return;
            const auto& th = Monsters::kThemes[(size_t) juce::jlimit (0, Monsters::kCount - 1, theme)];
            const auto lb = logoBounds();
            const float ox = (float) lb.getCentreX(), oy = (float) lb.getCentreY();
            const int tick = (int) (time * 12.0f);
            const float pulse = 0.35f + 0.25f * std::sin (time * 11.0f);
            int idx = 0;
            for (const auto& L : links)
            {
                const float tx = (float) L.aim.x, ty = (float) L.aim.y;
                const float dist = std::hypot (tx - ox, ty - oy);
                const int n = juce::jmax (2, (int) (dist / 18.0f));
                juce::Path path;
                path.startNewSubPath (ox, oy);
                for (int k = 1; k < n; ++k)
                {
                    const float f = (float) k / (float) n;
                    const float jit = (hash2 (tick + idx * 7, k) - 0.5f) * 16.0f;
                    path.lineTo (std::floor ((ox + (tx - ox) * f - (ty - oy) / dist * jit) / 2.0f) * 2.0f, std::floor ((oy + (ty - oy) * f + (tx - ox) / dist * jit) / 2.0f) * 2.0f);
                }
                path.lineTo (tx, ty);
                g.setColour (juce::Colour (th.neon).withAlpha (pulse));
                g.strokePath (path, juce::PathStrokeType (3.0f));
                g.setColour (juce::Colour (0xfff1ece0).withAlpha (pulse + 0.15f));
                g.strokePath (path, juce::PathStrokeType (1.0f));
                g.setColour (juce::Colour (th.neon).withAlpha (0.8f));
                g.drawRect ((int) tx - 14, (int) ty - 14, 28, 28, 2);
                ++idx;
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

        // what the character that is swapped in covers
        juce::Rectangle<int> bodyDirty() const
        {
            juce::Rectangle<int> now;
            if (C.out) now = charBounds().getUnion (juce::Rectangle<int> (focusPt.x - 90, focusPt.y - 70, 180, 140).getIntersection (focusOn ? getLocalBounds() : juce::Rectangle<int>()));
            if (C.out && punchArm > 0.0f) now = now.getUnion (juce::Rectangle<int> ((int) crackX - 20, (int) crackY - 20, 60, 60));
            if (C.out && bubbleT > 0.0f) now = now.getUnion (bubbleRect().expanded (2, 10));
            if (focusOn) now = now.getUnion (juce::Rectangle<int> (focusPt.x - 120, focusPt.y - 80, 240, 160));
            return now;
        }

        void repaintDirty()
        {
            auto now = bodyDirty();
            for (auto& m : minions) { swapBody (m.b); now = now.getUnion (bodyDirty()); swapBody (m.b); }
            if (glass > 0.0f || teeth > 0.0f || crack > 0.0f || flash > 0.0f || burst > 0.0f || shake > 0.0f || mode == Intro || mode == Outro || (held && stageRect.contains (grabbed)))
                now = now.getUnion (stageRect.expanded (14));
            if (! shards.empty()) now = getLocalBounds();

            // particles, goo, flashes
            juce::Rectangle<int> fx;
            auto add = [&] (float x, float y, int r) { fx = fx.getUnion (juce::Rectangle<int> ((int) x - r, (int) y - r, 2 * r, 2 * r)); };
            for (const auto& p : parts)  add (p.x, p.y, 16);
            for (const auto& gx : goos)  add (gx.x, gx.y, 12);
            for (const auto& sp : splats) add (sp.x, sp.y, 44);
            for (const auto& r : rings)  add (r.x, r.y, 90);
            now = now.getUnion (fx);

            // STATIC and the logo
            if ((logoFx > 0.0f || ! links.empty()) && logoBounds)
            {
                auto lr = logoBounds().expanded (16, 40);
                for (const auto& L : links) lr = lr.getUnion (juce::Rectangle<int> (L.aim.x - 20, L.aim.y - 20, 40, 40));
                now = now.getUnion (lr);
            }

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
        float nextChat = 3.0f, logoFx = 0.0f, logoTarget = 0.0f, smokeT = 0.0f, lastConnect = -100.0f;
        bool helper = false, helperDrawing = false, merging = false, inLogo = false, wasWalking = false;
        juce::Point<int> focusPt;
        Char C;
        juce::Rectangle<int> stageRect, prevDirty;
        std::vector<juce::Rectangle<int>> tabRects;
        std::deque<Step> queue;
        std::vector<Shard> shards;
        std::vector<Minion> minions;
        std::vector<Part> parts;
        std::vector<Goo> goos;
        std::vector<Splat> splats;
        std::vector<Ring> rings;
        std::vector<Link> links;
        std::set<int> inUse;                                   // parameters that a character is working on right now
        std::vector<Tween> tweens;
        std::vector<std::vector<juce::Point<int>>> rays;
        std::vector<Teeth> teethList;
        std::map<int, Touched> touched;
        std::array<std::array<juce::Image, 5>, 2> imgs;
        juce::Random rnd { 2024 };
    };
}
