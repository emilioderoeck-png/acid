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
                    else if (! ctl)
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
            clearDecos();
            ghost.clear(); unplugT = 0.0f; scanTargets.clear();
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

        // ---------------------------------------------------------------------------- the lasting things
        // things that stay on the screen for a while: tags, stamps, tire marks, goo, a test of patience
        enum DecoKind { dTag = 0, dStamp, dTire, dCover, dReticle, dLaser, dRoll, dSnow, dBox, dSlime, dGhost, dRadio, dButt, dRamp };
        struct Deco  { int kind = 0; float x = 0, y = 0, vx = 0, vy = 0, a = 0, b = 0, age = 0, life = 1; int param = -1; juce::String text; juce::uint32 col = 0xffffffff; };

        juce::uint32 neonOf() const { return Monsters::kThemes[(size_t) juce::jlimit (0, Monsters::kCount - 1, theme)].neon; }

        Deco& addDeco (int kind, float x, float y, float life, const juce::String& text = {}, juce::uint32 col = 0xffffffff)
        {
            if (decos.size() > 200) decos.erase (decos.begin());
            Deco d;
            d.kind = kind; d.x = x; d.y = y; d.life = life; d.text = text; d.col = col;
            decos.push_back (std::move (d));
            return decos.back();
        }

        Deco* findDeco (int kind, int param)
        {
            for (auto& d : decos) if (d.kind == kind && (param < 0 || d.param == param)) return &d;
            return nullptr;
        }

        void clearDecos()
        {
            for (auto& d : decos) if (d.kind == dButt) inUse.erase (d.param);
            decos.clear();
        }

        // one instant change of a parameter, as one gesture
        void setInstant (int param, float to)
        {
            const float cur = getNorm (param);
            if (touched.find (param) == touched.end()) touched[param] = { cur, cur };
            if (gesture) gesture (param, true);
            setNorm (param, to);
            if (gesture) gesture (param, false);
            touched[param].last = to;
        }

        void updateDecos (float dt)
        {
            for (auto& d : decos)
            {
                d.age += dt;
                if (d.kind == dButt)
                {
                    d.vy += 700.0f * dt; d.x += d.vx * dt; d.y += d.vy * dt;
                    if (((int) (d.age * 40.0f)) % 2 == 0) emit (d.x, d.y, 0.0f, -10.0f, 0.5f, 3.0f, 0xffd8d8e0, 0);
                    if (d.age >= d.life)                                                // it lands: the button flips
                    {
                        inUse.erase (d.param);
                        if (d.param >= 0 && mayTouch (d.param, getReal)) setInstant (d.param, getNorm (d.param) > 0.5f ? 0.0f : 1.0f);
                        rings.push_back ({ d.a, d.b, 0.0f, 1 });
                        for (int k = 0; k < 10; ++k) emit (d.a, d.b, (rnd.nextFloat() - 0.5f) * 200.0f, -30.0f - rnd.nextFloat() * 140.0f, 0.6f, 4.0f, k % 2 ? 0xffff7a1c : 0xffffd27a, 1);
                    }
                }
            }
            decos.erase (std::remove_if (decos.begin(), decos.end(), [] (const Deco& d) { return d.age >= d.life; }), decos.end());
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
                if (smokeT <= 0.0f && ! C.nocig)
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

            updateDecos (dt);
            if (unplugT > 0.0f) { unplugT -= dt; if (unplugT <= 0.0f) ghost.clear(); }
            if (theme == 2 && C.out && ! C.hidden && mode == Out && wasWalking)               // MAW leaves slime behind him
            {
                slimeT -= dt;
                if (slimeT <= 0.0f) { slimeT = 0.14f; addDeco (dSlime, C.x - (float) C.face * 8.0f + (rnd.nextFloat() - 0.5f) * 6.0f, C.y - 2.0f, 5.0f); }
            }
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
            drawDecos (g, false);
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
            drawDecos (g, true);
        }

    private:
        static constexpr int kScale = 2;
        static constexpr int kImg = Monsters::N * kScale + 2 * Monsters::kPad;       // the sprite image is square
        enum Mode { Off = 0, Intro, Out, Outro };

        struct Step
        {
            enum T { Wait, GlassFade, TakeOver, Punch, Break, Hop, Walk, Turn, PressParam, PressTab, Dance, SetMode, Heal, Restore, GiveBack, Say, Land, DropIn,
                     Teleport, Vomit, Summon, Merge, Connected, Unmerge,
                     Graffiti, Mosh, Surf, ChannelSurf, VHold, TestCard, Eat, Burp, Mime, Baguette, Zap, Scan, Stamp, Comms, Donut, Stunt, Flick };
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
            int prop = 0;                                   // in hand: 1 baguette, 2 a broken one, 3 a lighter, 5 a remote, 6 a stamp
            float propA = 0.0f;
            bool card = false, nocig = false;               // STATIC as a test card; LUNA without her cigarette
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
        struct Link  { int param = -1; bool toggle = false; float base = 0, off = 0, amp = 0, f = 0, ph = 0, flipAt = -1; bool flipped = false; juce::Point<int> aim;
                       juce::Rectangle<int> box; float pulse = 0.0f, lastV = 0.0f; };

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
        bool shownAnything() const { return ! decos.empty() || ! ghost.empty() || ! minions.empty() || ! parts.empty() || ! goos.empty() || ! splats.empty() || ! rings.empty() || logoFx > 0.0f || ! links.empty() || glass > 0.0f || teeth > 0.0f || crack > 0.0f || flash > 0.0f || burst > 0.0f || bubbleT > 0.0f || ! shards.empty() || C.out; }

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

            (void) sp;
            if (special (knobs, toggles)) return;                                         // each character's own moves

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

        // ---------------------------------------------------------------------------- the special moves
        // where to stand next to a control, and which way to face it
        juce::Point<float> besideOf (const Target& t, int& face) const
        {
            const bool left = t.aim.x > 90;
            face = left ? 1 : -1;
            return { (float) (left ? t.aim.x - 40 : t.aim.x + 40), (float) juce::jmax (80, t.aim.y + 24) };
        }

        float farValue (int param)
        {
            const float cur = getNorm (param), lo = param == AE_S ? 0.35f : 0.04f, hi = 0.96f;
            return cur < 0.5f ? hi - rnd.nextFloat() * 0.2f : lo + rnd.nextFloat() * 0.2f;
        }

        bool planGraffiti()
        {
            go (160.0f + rnd.nextFloat() * (float) (getWidth() - 320), 260.0f + rnd.nextFloat() * (float) (getHeight() - 330));
            push (Step::make (Step::Graffiti));
            return true;
        }

        void planSurf (const Target& t)
        {
            push (Step::make (Step::Surf, (float) t.aim.x, (float) (t.aim.y + 38)));
            stomp (t);
        }

        void planEat (const Target& t)
        {
            int face = 1;
            const auto p = besideOf (t, face);
            go (p.x, p.y);
            auto st = Step::make (Step::Eat);
            st.i = t.param; st.aim = t.aim; st.face = face;
            push (st);
            lastParam = t.param;
        }

        void planBaguette (const Target& t)
        {
            int face = 1;
            const auto p = besideOf (t, face);
            go (p.x, p.y);
            auto st = Step::make (Step::Baguette);
            st.i = t.param; st.aim = t.aim; st.face = face;
            push (st);
            lastParam = t.param;
        }

        void planBarrage (std::vector<Target>& knobs, std::vector<Target>& toggles)
        {
            std::vector<Target> all (knobs);
            all.insert (all.end(), toggles.begin(), toggles.end());
            if (all.empty()) return;
            const int n = juce::jmin ((int) all.size(), 4 + rnd.nextInt (2));
            push (say ("ZE BLINK!", 1.0f));
            for (int k = 0; k < n; ++k)
            {
                const int ix = rnd.nextInt ((int) all.size());
                const auto t = all[(size_t) ix];
                all.erase (all.begin() + ix);
                int face = 1;
                const auto p = besideOf (t, face);
                push (Step::make (Step::Teleport, p.x, p.y, 0.0f, 1.0f));
                auto z = Step::make (Step::Zap, t.kind == kToggle ? (getNorm (t.param) > 0.5f ? 0.0f : 1.0f) : farValue (t.param));
                z.i = t.param; z.aim = t.aim;
                push (z);
                lastParam = t.param;
            }
        }

        void planMime()
        {
            go (150.0f + rnd.nextFloat() * (float) (getWidth() - 300), 300.0f + rnd.nextFloat() * (float) (getHeight() - 400));
            push (Step::make (Step::Mime));
            go (80.0f + rnd.nextFloat() * (float) (getWidth() - 160), 240.0f + rnd.nextFloat() * (float) (getHeight() - 300));
        }

        void planScan (std::vector<Target>& knobs)
        {
            scanTargets.clear();
            const int n = juce::jmin ((int) knobs.size(), 3);
            for (int k = 0; k < n; ++k)
            {
                const int ix = rnd.nextInt ((int) knobs.size());
                scanTargets.push_back (knobs[(size_t) ix]);
                knobs.erase (knobs.begin() + ix);
            }
            std::sort (scanTargets.begin(), scanTargets.end(), [] (const Target& a, const Target& b) { return a.b.getY() < b.b.getY(); });
            push (Step::make (Step::Scan));
            for (const auto& t : scanTargets) twist (t, false);
            push (say ("TARGETS ADJUSTED.", 1.6f));
        }

        void planStamp (const Target& t)
        {
            go ((float) t.aim.x, (float) (t.aim.y + 40));
            auto st = Step::make (Step::Stamp);
            st.i = t.param; st.aim = t.aim; st.face = 1;
            push (st);
            lastParam = t.param;
        }

        void planDonut (const Target& t)
        {
            constexpr float R = 54.0f;
            const float cx = (float) t.aim.x, cy = (float) t.aim.y + 18.0f;
            go (cx + R < (float) getWidth() - 30.0f ? cx + R : cx - R, cy);
            auto st = Step::make (Step::Donut, farValue (t.param));
            st.i = t.param; st.aim = t.aim;
            push (st);
            lastParam = t.param;
        }

        void planStunt (const Target& t)
        {
            const float W = (float) getWidth();
            const float sx = juce::jlimit (40.0f, W - 40.0f, (float) t.aim.x + (t.aim.x > (int) (W * 0.5f) ? -1.0f : 1.0f) * (190.0f + rnd.nextFloat() * 60.0f));
            go (sx, (float) t.aim.y + 30.0f + rnd.nextFloat() * 20.0f);
            push (Step::make (Step::Stunt, (float) t.aim.x, (float) (t.aim.y + 38)));
            stomp (t);
        }

        void planFlick (const Target& t)
        {
            const float W = (float) getWidth();
            const float sx = juce::jlimit (40.0f, W - 40.0f, (float) t.aim.x + (t.aim.x > (int) (W * 0.5f) ? -1.0f : 1.0f) * 140.0f);
            go (sx, (float) t.aim.y + 30.0f);
            auto st = Step::make (Step::Flick);
            st.i = t.param; st.aim = t.aim;
            push (st);
            lastParam = t.param;
        }

        // each character's own moves: true if one was planned
        bool special (std::vector<Target>& knobs, std::vector<Target>& toggles)
        {
            const float r = rnd.nextFloat();
            auto pick = [this] (std::vector<Target>& v) { return v[(size_t) rnd.nextInt ((int) v.size())]; };
            switch (theme)
            {
                case 0:                                                                   // SKRIM
                {
                    if (helper) return r < 0.1f && planGraffiti();
                    bool crew = minions.size() == 2;
                    for (auto& m : minions) crew = crew && m.spawn >= 1.0f && m.vanish <= 0.0f && m.life > 7.0f;
                    if (minions.empty() && r < 0.11f) { push (Step::make (Step::Summon)); return true; }
                    if (crew && r < 0.13f) { push (Step::make (Step::Mosh, 4.5f)); return true; }
                    if (crew && r < 0.25f && ! toggles.empty()) { planSurf (pick (toggles)); return true; }
                    if (r > 0.80f) return planGraffiti();
                    return false;
                }
                case 1:                                                                   // STATIC
                    if (logoBounds && r < 0.09f && time - lastConnect > 25.0f) { planConnect(); return true; }
                    if (r > 0.09f && r < 0.17f && ! tabRects.empty()) { auto st = Step::make (Step::ChannelSurf); st.i = rnd.nextInt ((int) tabRects.size()); push (st); return true; }
                    if (r > 0.17f && r < 0.24f) { push (Step::make (Step::VHold, 2.4f)); return true; }
                    if (r > 0.24f && r < 0.31f) { push (Step::make (Step::TestCard)); return true; }
                    return false;
                case 2:                                                                   // MAW
                    if (r < 0.14f && ! knobs.empty()) { planEat (pick (knobs)); return true; }
                    if (r > 0.14f && r < 0.24f) { push (Step::make (Step::Burp)); return true; }
                    return false;
                case 3:                                                                   // RAZOR
                    if (r < 0.07f) { planMime(); return true; }
                    if (r > 0.07f && r < 0.19f && ! knobs.empty()) { planBaguette (pick (knobs)); return true; }
                    if (r > 0.19f && r < 0.29f) { planBarrage (knobs, toggles); return true; }
                    return false;
                case 4:                                                                   // AGENT
                    if (r < 0.12f && ! knobs.empty()) { planScan (knobs); return true; }
                    if (r > 0.12f && r < 0.24f && ! toggles.empty()) { planStamp (pick (toggles)); return true; }
                    if (r > 0.24f && r < 0.34f) { push (Step::make (Step::Comms)); return true; }
                    return false;
                case 5:                                                                   // LUNA
                    if (r < 0.12f && ! knobs.empty()) { planDonut (pick (knobs)); return true; }
                    if (r > 0.12f && r < 0.23f && ! toggles.empty()) { planStunt (pick (toggles)); return true; }
                    if (r > 0.23f && r < 0.35f && ! toggles.empty()) { planFlick (pick (toggles)); return true; }
                    return false;
                default: return false;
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
                    const float tt = s.d > 0.0f ? s.t * 2.2f : s.t;                     // (the blink barrage is quicker)
                    const juce::uint32 neon = Monsters::kThemes[(size_t) juce::jlimit (0, Monsters::kCount - 1, theme)].neon;
                    if (! s.started)
                    {
                        s.started = true;
                        if (s.d > 0.0f) { auto& g = addDeco (dGhost, C.x, C.y, 0.5f); g.a = (float) C.face; g.b = C.size; g.vx = pose ? 1.0f : 0.0f; }
                        if (std::abs (s.a - C.x) > 3.0f) C.face = s.a > C.x ? 1 : -1;
                        rings.push_back ({ C.x, C.y, 0.0f, 0 });
                        for (int k = 0; k < 8; ++k)
                            emit (C.x + (rnd.nextFloat() - 0.5f) * 30.0f, C.y - 10.0f - rnd.nextFloat() * 40.0f, (rnd.nextFloat() - 0.5f) * 140.0f, -40.0f - rnd.nextFloat() * 80.0f, 0.5f, 4.0f, neon, 1);
                        if (rnd.nextFloat() < 0.3f) say2 (line (kTele), 0.9f);
                    }
                    if (tt < t1) { C.tele = tt / t1; return false; }
                    if (tt < t1 + gap) { C.tele = 1.0f; C.hidden = true; return false; }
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
                    const float u = juce::jmin (1.0f, (tt - t1 - gap) / t2);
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

                // ---------------------------------------------------------------- SKRIM
                case Step::Graffiti:
                {
                    static const char* const words[] = { "SKRIM WAS HERE", "NO FUTURE", "DESTROY", "ANARCHY", "TURN IT UP", "ACID FOREVER", "NO RULES", "BOO!" };
                    constexpr float spray = 2.0f;
                    if (! s.started)
                    {
                        s.started = true;
                        const juce::String w (words[rnd.nextInt (8)]);
                        const float tw = (float) Monsters::Font::width (w, 3);
                        auto& d = addDeco (dTag, juce::jlimit (tw * 0.5f + 20.0f, (float) getWidth() - tw * 0.5f - 20.0f, C.x), juce::jmax (110.0f, C.y - 120.0f * C.size), 11.0f, w, neonOf());
                        d.b = spray;
                        say2 ("PSSSHHT", 1.4f);
                    }
                    const float k = std::sin (s.t * 31.0f);
                    C.rot = k * 0.06f; C.z = std::abs (std::sin (s.t * 9.0f)) * 3.0f; C.ph += dt * 14.0f; C.walking = true;
                    if (auto* d = findDeco (dTag, -1))
                    {
                        const float w = (float) Monsters::Font::width (d->text, 3), prog = juce::jmin (1.0f, s.t / spray);
                        if (s.t < spray && ((int) (s.t * 30.0f)) % 2 == 0)
                            emit (d->x - w * 0.5f + w * prog, d->y + 4.0f + rnd.nextFloat() * 14.0f, (rnd.nextFloat() - 0.5f) * 30.0f, 10.0f + rnd.nextFloat() * 20.0f, 0.4f, 4.0f, neonOf(), 2);
                    }
                    if (s.t >= spray + 0.3f) { C.rot = 0.0f; C.z = 0.0f; say2 ("HEH.", 1.0f); return true; }
                    return false;
                }

                case Step::Mosh:
                {
                    if (! s.started)
                    {
                        s.started = true; ctl = true;
                        s.fx = juce::jlimit (200.0f, (float) getWidth() - 200.0f, C.x);
                        s.fy = juce::jlimit (240.0f, (float) getHeight() - 70.0f, C.y);
                        for (auto& v : moshV) { const float a = rnd.nextFloat() * 6.2831853f, sp = 170.0f + rnd.nextFloat() * 70.0f; v = { std::cos (a) * sp, std::sin (a) * sp * 0.55f }; }
                        moshCool.fill (0.0f);
                        say2 ("MOSH PIT!", 1.4f);
                    }
                    std::vector<Char*> bodies;
                    bodies.push_back (&C);
                    for (auto& m : minions) if (m.vanish <= 0.0f && m.spawn >= 1.0f) bodies.push_back (&m.b.C);
                    constexpr float hx = 150.0f, hy = 55.0f;
                    for (size_t i = 0; i < bodies.size() && i < 3; ++i)
                    {
                        auto& c = *bodies[i];
                        auto& v = moshV[i];
                        c.x += v.x * dt; c.y += v.y * dt;
                        if (c.x < s.fx - hx) { c.x = s.fx - hx; v.x = std::abs (v.x); }
                        if (c.x > s.fx + hx) { c.x = s.fx + hx; v.x = -std::abs (v.x); }
                        if (c.y < s.fy - hy) { c.y = s.fy - hy; v.y = std::abs (v.y); }
                        if (c.y > s.fy + hy) { c.y = s.fy + hy; v.y = -std::abs (v.y); }
                        if (std::abs (v.x) > 5.0f) c.face = v.x > 0.0f ? 1 : -1;
                        c.ph += dt * 18.0f;
                        c.rot = std::sin (time * 14.0f + (float) i * 2.0f) * 0.14f;
                        c.z = juce::jmax (0.0f, c.z - 70.0f * dt) + std::abs (std::sin (time * 9.0f + (float) i)) * 1.0f;
                        moshCool[i] -= dt;
                        if (i > 0 && i - 1 < minions.size()) minions[i - 1].b.pose = ((int) (c.ph / 3.14159f) % 2 == 0);
                    }
                    C.walking = true;
                    for (size_t i = 0; i < bodies.size() && i < 3; ++i)
                        for (size_t j = i + 1; j < bodies.size() && j < 3; ++j)
                        {
                            auto &a = *bodies[i], &b = *bodies[j];
                            if (std::hypot (a.x - b.x, (a.y - b.y) * 1.6f) < 38.0f && moshCool[i] <= 0.0f && moshCool[j] <= 0.0f)
                            {
                                moshCool[i] = moshCool[j] = 0.35f;
                                std::swap (moshV[i], moshV[j]);
                                a.z = b.z = 16.0f;
                                const float mx = (a.x + b.x) * 0.5f, my = (a.y + b.y) * 0.5f - 24.0f;
                                for (int k = 0; k < 7; ++k)
                                    emit (mx, my, (rnd.nextFloat() - 0.5f) * 220.0f, -40.0f - rnd.nextFloat() * 120.0f, 0.5f, 4.0f, k % 2 ? neonOf() : 0xfff1ece0, 1);
                                if (rnd.nextFloat() < 0.5f) say2 (rnd.nextBool() ? "OOF!" : "WOOO!", 0.7f);
                                if (findTargets && rnd.nextFloat() < 0.6f)                                     // the knob nearest to the crash gets a shove
                                    for (const auto& t : findTargets())
                                        if (t.kind == kKnob && t.param >= 0 && inUse.count (t.param) == 0 && mayTouch (t.param, getReal)
                                            && std::hypot ((float) t.aim.x - mx, (float) t.aim.y - my) < 80.0f)
                                        {
                                            setInstant (t.param, juce::jlimit (0.04f, 0.96f, getNorm (t.param) + (rnd.nextFloat() - 0.5f) * 0.5f));
                                            break;
                                        }
                            }
                        }
                    if (s.t >= s.a)
                    {
                        ctl = false; C.rot = 0.0f; C.z = 0.0f;
                        for (auto& m : minions) { m.b.C.rot = 0.0f; m.b.C.z = 0.0f; }
                        return true;
                    }
                    return false;
                }

                case Step::Surf:                                                           // carried overhead by his helpers
                {
                    if (! s.started)
                    {
                        s.started = true; ctl = true; s.fx = C.x; s.fy = C.y;
                        s.from = juce::jmax (1.2f, std::hypot (s.a - C.x, s.b - C.y) / 150.0f);
                        say2 ("CROWD SURF!", 1.6f);
                    }
                    const float u = juce::jmin (1.0f, s.t / s.from);
                    C.x = s.fx + (s.a - s.fx) * u; C.y = s.fy + (s.b - s.fy) * u;
                    if (std::abs (s.a - s.fx) > 4.0f) C.face = s.a > s.fx ? 1 : -1;
                    C.z = 34.0f + std::sin (s.t * 10.0f) * 3.0f;
                    C.rot = std::sin (s.t * 6.0f) * 0.12f;
                    C.ph += dt * 14.0f; C.walking = true;
                    int k = 0;
                    for (auto& m : minions)
                    {
                        auto& c = m.b.C;
                        c.x = C.x + (k == 0 ? -13.0f : 13.0f); c.y = C.y + 2.0f; c.face = C.face;
                        c.z = std::abs (std::sin (s.t * 9.0f + (float) k)) * 3.0f; c.rot = 0.0f;
                        c.ph += dt * 14.0f; m.b.pose = ((int) (c.ph / 3.14159f) % 2 == 0);
                        ++k;
                    }
                    if (u >= 1.0f)
                    {
                        ctl = false; C.z = 0.0f; C.rot = 0.0f;
                        for (auto& m : minions) { m.b.C.z = 0.0f; m.b.C.x += (m.b.C.x > C.x ? 24.0f : -24.0f); }
                        return true;
                    }
                    return false;
                }

                // ---------------------------------------------------------------- STATIC
                case Step::ChannelSurf:
                {
                    if (! s.started) { s.started = true; C.prop = 5; C.propA = 0.0f; say2 ("FLIPPING.", 1.0f); }
                    if (s.t > 0.5f && ! s.fired)
                    {
                        s.fired = true;
                        addDeco (dSnow, 0.0f, 0.0f, 0.8f);
                        say2 ("CHANNEL " + juce::String (2 + rnd.nextInt (90)) + "!", 1.2f);
                    }
                    if (s.t > 0.75f && s.c < 0.5f)
                    {
                        s.c = 1.0f;
                        if (clickTab) { ignorePage = true; clickTab (s.i); ignorePage = false; }
                    }
                    C.sq = s.t > 0.45f && s.t < 0.6f ? 0.1f : 0.0f;
                    if (s.t >= 1.5f) { C.prop = 0; C.sq = 0.0f; return true; }
                    return false;
                }

                case Step::VHold:
                {
                    if (! s.started) { s.started = true; addDeco (dRoll, 0.0f, 0.0f, s.a); say2 ("VERTICAL HOLD!", 1.6f); }
                    C.rot = std::sin (s.t * 45.0f) * 0.05f;
                    C.x += (rnd.nextFloat() - 0.5f) * 3.0f;
                    if (s.t >= s.a) { C.rot = 0.0f; return true; }
                    return false;
                }

                case Step::TestCard:                                                       // he is a test card, and runs away from your mouse
                {
                    if (! s.started) { s.started = true; C.card = true; s.fy = 0.6f; say2 ("NO SIGNAL.", 1.4f); }
                    s.fy -= dt;
                    auto ms = juce::Desktop::getInstance().getMainMouseSource();
                    const auto mp = getLocalPoint (nullptr, ms.getScreenPosition()).toInt();
                    if (s.fy <= 0.0f && std::hypot ((float) mp.x - C.x, (float) mp.y - (C.y - 30.0f)) < 80.0f)
                    {
                        s.fy = 0.7f;
                        rings.push_back ({ C.x, C.y, 0.0f, 0 });
                        for (int k = 0; k < 8; ++k)
                            emit (C.x + (rnd.nextFloat() - 0.5f) * 30.0f, C.y - 20.0f - rnd.nextFloat() * 40.0f, (rnd.nextFloat() - 0.5f) * 160.0f, -30.0f - rnd.nextFloat() * 80.0f, 0.5f, 4.0f, k % 2 ? neonOf() : 0xfff1ece0, 1);
                        float nx = C.x, ny = C.y;
                        for (int tries = 0; tries < 8 && std::hypot (nx - C.x, ny - C.y) < 220.0f; ++tries)
                        {
                            nx = 60.0f + rnd.nextFloat() * (float) (getWidth() - 120);
                            ny = 220.0f + rnd.nextFloat() * (float) (getHeight() - 260);
                        }
                        C.x = nx; C.y = ny;
                        rings.push_back ({ C.x, C.y, 0.0f, 0 });
                        say2 ("BZZT!", 0.8f);
                    }
                    if (s.t >= 5.0f) { C.card = false; say2 ("BACK ON AIR.", 1.3f); return true; }
                    return false;
                }

                // ---------------------------------------------------------------- MAW
                case Step::Eat:                                                            // he eats a knob, chews, and spits it out somewhere else
                {
                    if (! s.started)
                    {
                        s.started = true; C.face = s.face;
                        holdParam = s.i; holdGesture = false; inUse.insert (s.i);
                    }
                    if (s.t < 0.6f) { C.sq = -0.05f - 0.05f * std::sin (s.t * 20.0f); C.rot = 0.1f * (float) C.face; return false; }
                    if (! s.fired)
                    {
                        s.fired = true;
                        auto& d = addDeco (dCover, (float) s.aim.x, (float) s.aim.y, 3.7f);
                        d.param = s.i;
                        say2 ("NOM NOM NOM", 1.6f);
                        for (int k = 0; k < 6; ++k) emit ((float) s.aim.x, (float) s.aim.y, (rnd.nextFloat() - 0.5f) * 120.0f, -20.0f - rnd.nextFloat() * 60.0f, 0.5f, 4.0f, 0xffa6ff2e, 1);
                    }
                    if (s.t < 3.2f) { C.sq = 0.05f * std::sin (s.t * 18.0f); C.rot = std::sin (s.t * 12.0f) * 0.05f; return false; }
                    if (s.c < 0.5f)
                    {
                        s.c = 1.0f;
                        const float cur = getNorm (s.i), lo = s.i == AE_S ? 0.35f : 0.04f, hi = 0.96f;
                        setInstant (s.i, cur < 0.5f ? hi - rnd.nextFloat() * 0.2f : lo + rnd.nextFloat() * 0.2f);
                        holdParam = -1; inUse.erase (s.i);
                        const auto m = mouthPoint();
                        for (int k = 0; k < 8; ++k)
                        {
                            const float T = 0.4f + rnd.nextFloat() * 0.15f;
                            const float ex = (float) s.aim.x + (rnd.nextFloat() - 0.5f) * 28.0f, ey = (float) s.aim.y + (rnd.nextFloat() - 0.5f) * 20.0f;
                            goos.push_back ({ m.x, m.y, (ex - m.x) / T, (ey - m.y) / T - 450.0f * T, 0.0f, T, ex, ey });
                        }
                        say2 (rnd.nextBool() ? "PTOOEY!" : "BLARRGH!", 1.2f);
                        C.sq = 0.12f;
                    }
                    C.rot = 0.0f; C.sq *= 0.9f;
                    if (s.t >= 4.0f) { C.sq = 0.0f; return true; }
                    return false;
                }

                case Step::Burp:
                {
                    if (! s.started) { s.started = true; s.from = C.size; }
                    if (s.t < 0.9f)
                    {
                        const float u = s.t / 0.9f;
                        C.size = s.from * (1.0f + 0.16f * u);
                        C.rot = std::sin (s.t * 40.0f) * 0.04f * u;
                        return false;
                    }
                    if (! s.fired)
                    {
                        s.fired = true;
                        say2 ("BWAAARF!", 1.5f);
                        const auto m = mouthPoint();
                        for (int k = 0; k < 18; ++k)
                            emit (m.x + (float) C.face * (4.0f + rnd.nextFloat() * 12.0f), m.y + (rnd.nextFloat() - 0.5f) * 10.0f,
                                  (float) C.face * (40.0f + rnd.nextFloat() * 90.0f), (rnd.nextFloat() - 0.5f) * 30.0f - 8.0f, 1.2f + rnd.nextFloat() * 0.5f, 7.0f, 0xff8fd43a, 0);
                    }
                    const float u = juce::jmin (1.0f, (s.t - 0.9f) / 0.5f);
                    C.size = s.from * (1.16f - 0.16f * u);
                    if (s.t < 1.3f) C.x -= (float) C.face * 70.0f * (1.3f - s.t) * dt;
                    C.x = juce::jlimit (16.0f, (float) getWidth() - 16.0f, C.x);
                    if (s.t >= 1.9f) { C.size = s.from; C.rot = 0.0f; return true; }
                    return false;
                }

                // ---------------------------------------------------------------- RAZOR
                case Step::Mime:                                                           // trapped in an invisible box
                {
                    constexpr float total = 4.8f;
                    if (! s.started)
                    {
                        s.started = true; s.fx = C.x;
                        auto& d = addDeco (dBox, C.x, C.y, total + 0.6f);
                        d.a = 46.0f; d.b = 100.0f;
                        say2 ("...", 1.4f);
                    }
                    const float amp = s.t < 2.6f ? 33.0f : 31.0f + std::sin (s.t * 40.0f) * 2.0f;
                    const float ph = s.t * 2.2f;
                    C.x = s.fx + amp * std::sin (ph);
                    C.face = std::cos (ph) > 0.0f ? 1 : -1;
                    C.ph += dt * 9.0f; C.walking = std::abs (std::cos (ph)) > 0.25f;                 // he stops to feel the wall
                    C.rot = std::abs (std::cos (ph)) < 0.25f ? 0.05f * (float) C.face : 0.0f;
                    if (s.t > 2.6f && ! s.fired) { s.fired = true; say2 ("...!", 1.2f); }
                    if (s.t >= total) { C.x = s.fx; C.rot = 0.0f; say2 ("VOILA!", 1.0f); return true; }
                    return false;
                }

                case Step::Baguette:                                                       // a baguette, a knob, a sad ending
                {
                    if (! s.started) { s.started = true; C.face = s.face; C.prop = 1; C.propA = -1.3f; }
                    if (s.t < 0.4f) { C.propA = -1.3f; return false; }
                    if (s.t < 0.75f) { C.propA = -1.3f + 2.2f * (s.t - 0.4f) / 0.35f; return false; }
                    if (s.t < 1.1f)  { C.propA = 0.9f - 2.2f * (s.t - 0.75f) / 0.35f; return false; }
                    if (s.t < 1.3f)  { C.propA = -1.3f + 2.2f * (s.t - 1.1f) / 0.2f; return false; }
                    if (! s.fired)
                    {
                        s.fired = true;
                        C.prop = 2; C.propA = 0.9f;
                        const float cur = getNorm (s.i), lo = s.i == AE_S ? 0.35f : 0.04f, hi = 0.96f;
                        setInstant (s.i, cur < 0.5f ? hi - rnd.nextFloat() * 0.15f : lo + rnd.nextFloat() * 0.15f);
                        for (int k = 0; k < 14; ++k)
                            emit ((float) s.aim.x - (float) C.face * 8.0f, (float) s.aim.y, (rnd.nextFloat() - 0.5f) * 200.0f, -60.0f - rnd.nextFloat() * 140.0f, 0.9f, 3.0f, k % 3 ? 0xffd9a35b : 0xff7a4a1c, 1);
                        say2 ("MON BAGUETTE!", 1.8f);
                    }
                    C.sq = 0.06f * std::sin (s.t * 22.0f);
                    C.rot = std::sin (s.t * 14.0f) * 0.05f;
                    if (s.t >= 2.7f) { C.prop = 0; C.sq = 0.0f; C.rot = 0.0f; return true; }
                    return false;
                }

                case Step::Zap:                                                            // one instant tweak (RAZOR's blink barrage)
                {
                    if (! s.fired)
                    {
                        s.fired = true;
                        if (inUse.count (s.i) == 0) setInstant (s.i, s.a);
                        for (int k = 0; k < 6; ++k) emit ((float) s.aim.x, (float) s.aim.y, (rnd.nextFloat() - 0.5f) * 160.0f, (rnd.nextFloat() - 0.5f) * 160.0f, 0.4f, 4.0f, neonOf(), 1);
                        C.sq = 0.1f;
                    }
                    C.sq *= 0.8f;
                    if (s.t >= 0.12f) { C.sq = 0.0f; return true; }
                    return false;
                }

                // ---------------------------------------------------------------- AGENT
                case Step::Scan:
                {
                    constexpr float sweep = 2.2f;
                    if (! s.started) { s.started = true; addDeco (dLaser, 0.0f, 0.0f, sweep); say2 ("SCANNING.", 1.6f); }
                    const float sy = 50.0f + ((float) getHeight() - 50.0f) * juce::jmin (1.0f, s.t / sweep);
                    for (size_t k = 0; k < scanTargets.size() && k < 8; ++k)
                        if ((s.i & (1 << k)) == 0 && sy >= (float) scanTargets[k].b.getY())
                        {
                            s.i |= (1 << k);
                            auto& d = addDeco (dReticle, (float) scanTargets[k].aim.x, (float) scanTargets[k].aim.y, 5.5f);
                            d.a = (float) scanTargets[k].b.getWidth() + 10.0f; d.b = (float) scanTargets[k].b.getHeight() + 10.0f; d.param = scanTargets[k].param;
                            if (k == 0) say2 ("TARGET ACQUIRED.", 1.6f);
                        }
                    if (s.t >= sweep + 0.5f) return true;
                    return false;
                }

                case Step::Stamp:                                                          // DENIED
                {
                    static const char* const words[] = { "DENIED", "CLASSIFIED", "REJECTED", "VOID" };
                    if (! s.started) { s.started = true; C.prop = 6; C.propA = 0.0f; C.face = s.face; }
                    if (s.t < 0.5f) { C.propA = s.t / 0.5f; return false; }
                    if (s.t < 0.62f) { C.propA = 1.0f - (s.t - 0.5f) / 0.12f; return false; }
                    if (! s.fired)
                    {
                        s.fired = true; C.propA = 0.0f; C.sq = 0.12f;
                        auto& d = addDeco (dStamp, (float) s.aim.x, (float) s.aim.y, 6.0f, words[rnd.nextInt (4)], 0xffd62839);
                        d.param = s.i;
                        if (getNorm (s.i) > 0.5f && inUse.count (s.i) == 0) setInstant (s.i, 0.0f);
                        else say2 ("ALREADY DENIED.", 1.4f);
                        for (int k = 0; k < 8; ++k) emit ((float) s.aim.x, (float) s.aim.y, (rnd.nextFloat() - 0.5f) * 160.0f, -20.0f - rnd.nextFloat() * 60.0f, 0.4f, 4.0f, 0xffd62839, 1);
                    }
                    C.sq *= 0.85f;
                    if (s.t >= 1.5f) { C.prop = 0; C.sq = 0.0f; return true; }
                    return false;
                }

                case Step::Comms:
                {
                    static const char* const mine[] = { "ALPHA TO BASE. KNOB SECURED.", "REQUESTING PERMISSION TO TWIST.", "ALPHA TO BASE. HE IS WATCHING.", "ALPHA TO BASE. I NEED COFFEE.", "ALPHA TO BASE. TARGET IS A KNOB." };
                    static const char* const hq[]   = { "HQ: NEGATIVE.", "HQ: DENIED.", "HQ: WHO?", "HQ: DENIED.", "HQ: ARE YOU SURE?" };
                    if (! s.started) { s.started = true; s.i = rnd.nextInt (5); say2 (mine[s.i], 2.4f); }
                    if (s.t > 2.5f && ! s.fired)
                    {
                        s.fired = true;
                        const float hx = C.x > (float) getWidth() * 0.6f ? C.x - 150.0f : C.x + 150.0f;
                        addDeco (dRadio, juce::jlimit (110.0f, (float) getWidth() - 110.0f, hx), C.y - 100.0f * C.size, 2.2f, hq[s.i], 0xffa7a7b2);
                    }
                    if (s.t > 4.9f && s.c < 0.5f) { s.c = 1.0f; say2 ("UNDERSTOOD.", 1.3f); }
                    if (s.t >= 5.8f) return true;
                    return false;
                }

                // ---------------------------------------------------------------- LUNA
                case Step::Donut:                                                          // she rides circles around a knob, and the knob turns
                {
                    constexpr float total = 3.0f, R = 54.0f;
                    const float cx = (float) s.aim.x, cy = (float) s.aim.y + 18.0f;
                    if (! s.started)
                    {
                        s.started = true;
                        s.fx = std::atan2 ((C.y - cy) / 0.42f, C.x - cx);                // where she is on the ring
                        s.fy = C.x; s.from = getNorm (s.i);
                        s.d = C.y;
                        holdParam = s.i; holdGesture = true; inUse.insert (s.i);
                        if (touched.find (s.i) == touched.end()) touched[s.i] = { s.from, s.from };
                        if (gesture) gesture (s.i, true);
                        auto& d = addDeco (dTire, cx, cy, total + 5.0f);
                        d.a = R; d.b = R * 0.42f; d.vx = s.fx; d.vy = 0.0f; d.param = s.i;
                        say2 ("HOLD ON.", 1.2f);
                    }
                    const float ease = juce::jmin (1.0f, s.t / 0.4f) * juce::jmin (1.0f, (total - s.t) / 0.6f);
                    const float w = 6.8f * juce::jmax (0.0f, ease);
                    s.fx += w * dt;
                    if (auto* d = findDeco (dTire, s.i)) d->vy = s.fx - d->vx;
                    const float u0 = juce::jmin (1.0f, s.t / 0.35f);
                    const float rx = cx + R * std::cos (s.fx), ry = cy + R * 0.42f * std::sin (s.fx);
                    C.x = s.fy + (rx - s.fy) * u0; C.y = s.d + (ry - s.d) * u0;
                    C.face = std::sin (s.fx) < 0.0f ? 1 : -1;
                    C.rot = -0.14f * (float) C.face * juce::jmin (1.0f, ease * 2.0f);
                    C.ph += dt * 22.0f; C.walking = true;
                    if (((int) (s.t * 30.0f)) % 2 == 0)
                        emit (C.x - (float) C.face * 22.0f, C.y - 3.0f, (rnd.nextFloat() - 0.5f) * 30.0f, -10.0f - rnd.nextFloat() * 12.0f, 0.9f, 6.0f, 0xffd8d8e0, 0);
                    const float k = juce::jmin (1.0f, s.t / total);
                    const float e = k * k * (3.0f - 2.0f * k);
                    const float v = s.from + (s.a - s.from) * e;
                    setNorm (s.i, v);
                    touched[s.i].last = v;
                    if (s.t >= total)
                    {
                        if (gesture) gesture (s.i, false);
                        holdParam = -1; holdGesture = false; inUse.erase (s.i);
                        C.rot = 0.0f;
                        say2 ("TOO SLOW.", 1.2f);
                        return true;
                    }
                    return false;
                }

                case Step::Stunt:                                                          // ramp, backflip, landing on a button
                {
                    if (! s.started)
                    {
                        s.started = true; s.fx = C.x; s.fy = C.y;
                        C.face = s.a > C.x ? 1 : -1;
                        auto& d = addDeco (dRamp, C.x + (float) C.face * 34.0f, C.y, 3.4f);
                        d.a = (float) C.face;
                        say2 ("WATCH THIS.", 1.4f);
                    }
                    if (s.t < 0.5f)                                                        // revving up
                    {
                        C.rot = -0.22f * (float) C.face * juce::jmin (1.0f, s.t / 0.2f);
                        C.z = std::sin (s.t * 70.0f) * 0.8f; C.ph += dt * 26.0f; C.walking = true;
                        if (((int) (s.t * 30.0f)) % 2 == 0) emit (C.x - (float) C.face * 26.0f, C.y - 3.0f, -(float) C.face * (40.0f + rnd.nextFloat() * 40.0f), -6.0f - rnd.nextFloat() * 14.0f, 0.6f, 6.0f, 0xffb4a58c, 2);
                        return false;
                    }
                    const float u = juce::jmin (1.0f, (s.t - 0.5f) / 1.0f);
                    C.x = s.fx + (s.a - s.fx) * u; C.y = s.fy + (s.b - s.fy) * u;
                    C.z = std::sin (u * juce::MathConstants<float>::pi) * 85.0f;
                    C.rot = -u * 6.2831853f * (float) C.face;
                    if (! s.fired && u > 0.2f) { s.fired = true; say2 ("WHOOO!", 1.0f); }
                    if (u >= 1.0f)
                    {
                        C.z = 0.0f; C.rot = 0.0f; C.sq = 0.15f;
                        rings.push_back ({ C.x, C.y, 0.0f, 1 });
                        for (int k = 0; k < 10; ++k) emit (C.x + (rnd.nextFloat() - 0.5f) * 40.0f, C.y - 3.0f, (rnd.nextFloat() - 0.5f) * 140.0f, -10.0f - rnd.nextFloat() * 30.0f, 0.6f, 6.0f, 0xffb4a58c, 2);
                        say2 ("SMOOTH.", 1.0f);
                        return true;
                    }
                    return false;
                }

                case Step::Flick:                                                          // she flicks the butt at a button, then lights another
                {
                    if (! s.started) { s.started = true; C.face = s.aim.x > (int) C.x ? 1 : -1; }
                    if (s.t < 0.45f) { C.rot = -0.05f * (float) C.face; return false; }
                    if (! s.fired)
                    {
                        s.fired = true; C.nocig = true; C.rot = 0.0f; C.sq = 0.08f;
                        const auto tip = cigaretteTip();
                        const float T = 0.65f;
                        auto& d = addDeco (dButt, tip.x, tip.y, T);
                        d.vx = ((float) s.aim.x - tip.x) / T;
                        d.vy = ((float) s.aim.y - tip.y) / T - 350.0f * T;
                        d.a = (float) s.aim.x; d.b = (float) s.aim.y; d.param = s.i;
                        inUse.insert (s.i);
                        say2 ("WHATEVER.", 1.1f);
                    }
                    C.sq *= 0.85f;
                    if (s.t > 1.1f && C.prop != 3) { C.prop = 3; for (int k = 0; k < 4; ++k) emit (cigaretteTip().x, cigaretteTip().y, (rnd.nextFloat() - 0.5f) * 40.0f, -20.0f - rnd.nextFloat() * 20.0f, 0.3f, 3.0f, 0xffff9a2e, 1); }
                    if (s.t > 1.8f && C.nocig) { C.nocig = false; C.prop = 0; say2 ("*PUFF*", 1.0f); }
                    if (s.t >= 2.1f) return true;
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
            if (! queue.empty() && queue.front().started)
            {
                if (queue.front().type == Step::Burp) C.size = queue.front().from;
                if (queue.front().type == Step::Mime) C.x = queue.front().fx;
            }
            if (holdParam >= 0)
            {
                if (holdGesture && gesture) gesture (holdParam, false);
                inUse.erase (holdParam);
                holdParam = -1; holdGesture = false;
            }
            ctl = false;
            endLinks();
            unhide();
            focusOn = false; armA = 0.0f;
            C.sq = 0.0f; C.tele = 0.0f; C.hidden = false; C.prop = 0; C.card = false; C.nocig = false; C.rot = 0.0f; C.z = 0.0f;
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
            linkAge = 0.0f;
            if (! findTargets) return;
            if (batch) batch (true);
            for (const auto& t : findTargets())
            {
                if (links.size() >= 44) break;
                if (t.param < 0 || inUse.count (t.param) != 0 || ! mayTouch (t.param, getReal)) continue;
                Link L;
                L.param = t.param; L.toggle = t.kind == kToggle; L.aim = t.aim; L.box = t.b; L.lastV = getNorm (t.param);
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
            linkAge = t;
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
                        L.pulse = 1.0f;
                    }
                    L.pulse *= 0.9f;
                    continue;
                }
                const float lo = L.param == AE_S ? 0.35f : 0.03f, hi = 0.97f;
                const float v = juce::jlimit (lo, hi, L.base + L.off * prog + L.amp * env * std::sin (6.2831853f * L.f * t + L.ph));
                setNorm (L.param, v);
                touched[L.param].last = v;
                L.pulse = juce::jmax (L.pulse * 0.88f, juce::jmin (1.0f, std::abs (v - L.lastV) * 40.0f));
                L.lastV = v;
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
            ghost = links;
            unplugT = 0.5f;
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
            if (C.card) { drawCard (g); return; }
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

            if (C.prop != 0) drawProp (g, x, y);

            if (theme == 5 && ! C.nocig)                                              // LUNA's cigarette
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
                const int w = Monsters::Font::width (t, 2), x = lb.getRight() + 14, y = lb.getCentreY() - 11;
                g.setColour (juce::Colour (0xff0e0d10)); g.fillRect (x, y, w + 22, 22);
                g.setColour (neon); g.drawRect (x, y, w + 22, 22, 2);
                g.fillRect (x + 6, y + 8, 6, 6);
                Monsters::Font::draw (g, t, x + 18 - 6 + 6, y + 7, 2, juce::Colour (0xfff1ece0));
                if (linkAge < 0.45f)                                                  // the picture tube switches on: a line that opens up
                {
                    const float u = linkAge / 0.45f;
                    const int h = u < 0.5f ? 2 + (int) (u / 0.5f * (float) lb.getHeight()) : lb.getHeight();
                    g.setColour (juce::Colours::white.withAlpha (u < 0.5f ? 0.95f : 1.0f - (u - 0.5f) * 2.0f));
                    g.fillRect (lb.getX() - 6, lb.getCentreY() - h / 2, lb.getWidth() + 12, h);
                }
            }
        }

        // ---------------------------------------------------------------------------- STATIC is connected: a circuit board over the whole plug-in
        static void pixelLine (juce::Graphics& g, juce::Point<int> a, juce::Point<int> b, int th)
        {
            g.fillRect (juce::jmin (a.x, b.x) - th / 2, juce::jmin (a.y, b.y) - th / 2, std::abs (b.x - a.x) + th, std::abs (b.y - a.y) + th);
        }

        // the four corners of a trace: logo, down to the bus, along the bus, down to the control
        struct Trace { juce::Point<int> p[4]; float len[3]; float total; };

        Trace traceFor (const Link& L, int idx, juce::Rectangle<int> lb) const
        {
            Trace t;
            const int busY = lb.getBottom() + 8, lx = lb.getCentreX();
            const int dropX = L.aim.x + (idx % 5 - 2) * 3;
            const int endY = juce::jmax (busY + 6, L.box.getY() - 4);
            t.p[0] = { lx, lb.getBottom() }; t.p[1] = { lx, busY }; t.p[2] = { dropX, busY }; t.p[3] = { dropX, endY };
            t.total = 0.0f;
            for (int k = 0; k < 3; ++k)
            {
                t.len[k] = (float) (std::abs (t.p[k + 1].x - t.p[k].x) + std::abs (t.p[k + 1].y - t.p[k].y));
                t.total += t.len[k];
            }
            return t;
        }

        static juce::Point<int> traceAt (const Trace& t, float dist)
        {
            for (int k = 0; k < 3; ++k)
            {
                if (dist <= t.len[k] || k == 2)
                {
                    const float f = t.len[k] > 0.0f ? juce::jlimit (0.0f, 1.0f, dist / t.len[k]) : 1.0f;
                    return { t.p[k].x + (int) ((float) (t.p[k + 1].x - t.p[k].x) * f), t.p[k].y + (int) ((float) (t.p[k + 1].y - t.p[k].y) * f) };
                }
                dist -= t.len[k];
            }
            return t.p[3];
        }

        void drawLinks (juce::Graphics& g) const
        {
            const bool live = ! links.empty();
            const auto& use = live ? links : ghost;
            if (use.empty() || ! logoBounds) return;
            const auto& th = Monsters::kThemes[(size_t) juce::jlimit (0, Monsters::kCount - 1, theme)];
            const juce::Colour neon (th.neon);
            const auto lb = logoBounds();
            const float ext = live ? juce::jmin (1.0f, linkAge / 0.55f) : juce::jlimit (0.0f, 1.0f, unplugT / 0.5f);
            const juce::Colour wire = neon.interpolatedWith (juce::Colour (0xff0e0d10), 0.5f);
            const juce::Colour dark (0xff0e0d10);

            int idx = 0;
            for (const auto& L : use)
            {
                const auto tr = traceFor (L, idx, lb);
                // the wire: dark edge, then colour (grows out of the logo and, when he unplugs, is pulled back in)
                float left = ext * tr.total;
                for (int pass = 0; pass < 2; ++pass)
                {
                    g.setColour (pass == 0 ? dark : wire);
                    float rem = left;
                    for (int k = 0; k < 3 && rem > 0.0f; ++k)
                    {
                        const float f = tr.len[k] > 0.0f ? juce::jmin (1.0f, rem / tr.len[k]) : 1.0f;
                        const juce::Point<int> b (tr.p[k].x + (int) ((float) (tr.p[k + 1].x - tr.p[k].x) * f), tr.p[k].y + (int) ((float) (tr.p[k + 1].y - tr.p[k].y) * f));
                        pixelLine (g, tr.p[k], b, pass == 0 ? 4 : 2);
                        rem -= tr.len[k];
                    }
                }

                if (live && ext >= 1.0f)
                {
                    // data packets running to the control
                    for (int k = 0; k < 2; ++k)
                    {
                        const float ph = std::fmod (time * (0.55f + 0.1f * (float) (idx % 4)) + (float) idx * 0.173f + (float) k * 0.5f, 1.0f);
                        const auto pt = traceAt (tr, ph * tr.total);
                        g.setColour (neon); g.fillRect (pt.x - 3 - (pt.x & 1), pt.y - 3 - (pt.y & 1), 6, 6);
                        g.setColour (juce::Colour (0xfff1ece0)); g.fillRect (pt.x - 1 - (pt.x & 1), pt.y - 1 - (pt.y & 1), 2, 2);
                    }

                    // the control itself: pixel corner brackets, lit when it moves
                    const auto bx = L.box.expanded (3);
                    const int ln = 7;
                    g.setColour (neon.interpolatedWith (juce::Colour (0xfff1ece0), juce::jlimit (0.0f, 1.0f, L.pulse)));
                    g.fillRect (bx.getX(), bx.getY(), ln, 2);                  g.fillRect (bx.getX(), bx.getY(), 2, ln);
                    g.fillRect (bx.getRight() - ln, bx.getY(), ln, 2);         g.fillRect (bx.getRight() - 2, bx.getY(), 2, ln);
                    g.fillRect (bx.getX(), bx.getBottom() - 2, ln, 2);         g.fillRect (bx.getX(), bx.getBottom() - ln, 2, ln);
                    g.fillRect (bx.getRight() - ln, bx.getBottom() - 2, ln, 2); g.fillRect (bx.getRight() - 2, bx.getBottom() - ln, 2, ln);
                    if (L.pulse > 0.15f)
                    {
                        g.setColour (neon.withAlpha (0.35f * L.pulse));
                        g.drawRect (bx, 1);
                    }
                    if (idx % 3 == 0)                                           // a channel tag on some of them
                    {
                        const juce::String tag = "CH " + juce::String (idx + 1).paddedLeft ('0', 2);
                        const int w = Monsters::Font::width (tag, 1);
                        g.setColour (dark); g.fillRect (bx.getX(), bx.getY() - 11, w + 6, 10);
                        g.setColour (neon); g.drawRect (bx.getX(), bx.getY() - 11, w + 6, 10, 1);
                        Monsters::Font::draw (g, tag, bx.getX() + 3, bx.getY() - 9, 1, juce::Colour (0xfff1ece0));
                    }
                }
                ++idx;
            }

            if (live)                                                           // a slow scanline over the whole thing
            {
                const float f = std::fmod (time * 0.33f, 1.0f);
                const int y = lb.getBottom() + (int) (f * (float) (getHeight() - lb.getBottom())) / 2 * 2;
                g.setColour (neon.withAlpha (0.07f)); g.fillRect (0, y - 22, getWidth(), 22);
                g.setColour (neon.withAlpha (0.35f)); g.fillRect (0, y, getWidth(), 2);
            }
        }

        // ---------------------------------------------------------------------------- the lasting things on the screen
        static bool decoInFront (int k) { return k == dStamp || k == dLaser || k == dRoll || k == dSnow || k == dRadio || k == dButt || k == dReticle; }

        void drawDecos (juce::Graphics& g, bool front) const
        {
            const auto& th = Monsters::kThemes[(size_t) juce::jlimit (0, Monsters::kCount - 1, theme)];
            const int W = getWidth(), H = getHeight();
            for (const auto& d : decos)
            {
                if (decoInFront (d.kind) != front) continue;
                const float u = d.age / d.life;
                const float fadeOut = juce::jlimit (0.0f, 1.0f, (d.life - d.age) / juce::jmin (1.5f, d.life * 0.4f));
                switch (d.kind)
                {
                    case dTag:                                                 // SKRIM's spray paint
                    {
                        const juce::String& t = d.text;
                        const int sc = 3, w = Monsters::Font::width (t, sc), x0 = (int) d.x - w / 2, y0 = (int) d.y - 10;
                        const float prog = juce::jmin (1.0f, d.age / juce::jmax (0.1f, d.b));
                        g.saveState();
                        g.reduceClipRegion (juce::Rectangle<int> (x0 - 6, y0 - 8, (int) ((float) w * prog) + 10, 120));
                        for (auto o : { juce::Point<int> (-3, 0), juce::Point<int> (3, 0), juce::Point<int> (0, -3), juce::Point<int> (0, 3) })
                            Monsters::Font::draw (g, t, x0 + o.x, y0 + o.y, sc, juce::Colour (0xff0e0d10).withAlpha (0.85f * fadeOut));
                        Monsters::Font::draw (g, t, x0, y0, sc, juce::Colour (d.col).withAlpha (fadeOut));
                        g.setColour (juce::Colour (d.col).withAlpha (fadeOut));
                        for (int k = 0; k < 4; ++k)                                   // paint runs down
                        {
                            const int len = (int) juce::jlimit (0.0f, 6.0f + 18.0f * hash2 ((int) d.x, k), (d.age - 1.2f) * 9.0f);
                            if (len > 0) g.fillRect (x0 + (int) ((float) w * ((float) k + 0.5f) / 4.0f) / 2 * 2, y0 + 22, 3, len);
                        }
                        g.restoreState();
                        break;
                    }
                    case dTire:                                                // LUNA's donut marks
                    {
                        if (d.vy <= 0.0f) break;
                        juce::Path p;
                        const int n = juce::jmax (2, (int) (d.vy * 8.0f));
                        for (int k = 0; k <= n; ++k)
                        {
                            const float a = d.vx + d.vy * (float) k / (float) n;
                            const juce::Point<float> pt (d.x + d.a * std::cos (a), d.y + d.b * std::sin (a));
                            if (k == 0) p.startNewSubPath (pt); else p.lineTo (pt);
                        }
                        g.setColour (juce::Colour (0xff0e0d10).withAlpha (0.55f * fadeOut));
                        g.strokePath (p, juce::PathStrokeType (5.0f));
                        break;
                    }
                    case dCover:                                               // MAW's goo over a knob
                    {
                        const float grow = juce::jmin (1.0f, d.age / 0.2f);
                        const int r = (int) ((20.0f + 3.0f * std::sin (d.age * 14.0f)) * grow) / 2 * 2;
                        const int x = (int) d.x, y = (int) d.y;
                        g.setColour (juce::Colour (0xff1f3a08)); g.fillRect (x - r - 2, y - r - 2, 2 * r + 4, 2 * r + 4);
                        g.setColour (juce::Colour (0xffa6ff2e)); g.fillRect (x - r, y - r, 2 * r, 2 * r);
                        g.setColour (juce::Colour (0xfff0ffc0)); g.fillRect (x - r + 4, y - r + 4, 6, 6); g.fillRect (x - r + 12, y - r + 4, 3, 3);
                        g.setColour (juce::Colour (0xffa6ff2e));
                        for (int k = 0; k < 3; ++k) g.fillRect (x - r + 5 + k * 12, y + r, 4, 4 + (int) (6.0f * hash2 (k, 5) + 4.0f * std::sin (d.age * 6.0f + (float) k)));
                        break;
                    }
                    case dSlime:
                    {
                        const int x = (int) d.x / 2 * 2, y = (int) d.y / 2 * 2;
                        g.setColour (juce::Colour (0xff1f3a08).withAlpha (0.8f * fadeOut)); g.fillRect (x - 7, y - 1, 14, 5);
                        g.setColour (juce::Colour (0xffa6ff2e).withAlpha (0.9f * fadeOut)); g.fillRect (x - 5, y, 10, 3);
                        g.setColour (juce::Colour (0xfff0ffc0).withAlpha (0.8f * fadeOut)); g.fillRect (x - 3, y, 2, 1);
                        break;
                    }
                    case dBox:                                                 // the mime's invisible box
                    {
                        const int hw = (int) d.a, hh = (int) d.b, cx = (int) d.x, bot = (int) d.y + 6;
                        const juce::Colour c = juce::Colour (th.neon).withAlpha (0.9f * fadeOut);
                        g.setColour (c);
                        auto edge = [&] (float t0, int x1, int y1, int x2, int y2)
                        {
                            const float f = juce::jlimit (0.0f, 1.0f, (d.age - t0) / 0.6f);
                            if (f <= 0.0f) return;
                            const int len = std::abs (x2 - x1) + std::abs (y2 - y1);
                            for (int k = 0; k < len; k += 8)
                                if ((float) k / (float) len <= f)
                                {
                                    const int px = x1 + (x2 - x1) * k / len, py = y1 + (y2 - y1) * k / len;
                                    g.fillRect (px - 1, py - 1, (x1 == x2 ? 3 : 6), (y1 == y2 ? 3 : 6));
                                }
                        };
                        edge (0.4f, cx - hw, bot, cx - hw, bot - hh);
                        edge (1.0f, cx - hw, bot - hh, cx + hw, bot - hh);
                        edge (1.6f, cx + hw, bot - hh, cx + hw, bot);
                        edge (2.2f, cx + hw, bot, cx - hw, bot);
                        break;
                    }
                    case dGhost:                                               // RAZOR's afterimage
                    {
                        const auto& im = imgs[d.vx > 0.5f ? 1 : 0][0];
                        if (! im.isValid()) break;
                        const float px = (float) kImg * 0.5f, py = (float) Monsters::kPad + (float) Monsters::N * (float) kScale;
                        g.setColour (juce::Colours::black.withAlpha (0.5f * (1.0f - u)));
                        g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
                        g.drawImageTransformed (im, juce::AffineTransform::translation (-px, -py).scaled (d.a * d.b, d.b).translated (std::round (d.x), std::round (d.y)), false);
                        break;
                    }
                    case dRamp:
                    {
                        const int x = (int) d.x, y = (int) d.y, f = (int) d.a;
                        for (int k = 0; k < 6; ++k)
                        {
                            g.setColour (juce::Colour (0xff2a2a30)); g.fillRect (f > 0 ? x + k * 4 : x - k * 4 - 4, y - 3 * k - 4, 4, 3 * k + 4);
                            g.setColour (juce::Colour (th.neon)); g.fillRect (f > 0 ? x + k * 4 : x - k * 4 - 4, y - 3 * k - 4, 4, 2);
                        }
                        break;
                    }
                    case dReticle:                                             // AGENT has found a target
                    {
                        const int w = (int) d.a, h = (int) d.b, x = (int) d.x - w / 2, y = (int) d.y - h / 2;
                        const bool on = ((int) (d.age * 8.0f)) % 2 == 0 || d.age > 0.6f;
                        g.setColour (juce::Colour (0xffe62a2a).withAlpha (on ? fadeOut : 0.0f));
                        g.drawRect (x - 4, y - 4, w + 8, h + 8, 2);
                        g.fillRect ((int) d.x - 1, y - 12, 2, 8); g.fillRect ((int) d.x - 1, y + h + 4, 2, 8);
                        g.fillRect (x - 12, (int) d.y - 1, 8, 2); g.fillRect (x + w + 4, (int) d.y - 1, 8, 2);
                        if (d.age < 4.0f) Monsters::Font::draw (g, "TARGET", x, y - 22, 1, juce::Colour (0xffe62a2a).withAlpha (fadeOut));
                        break;
                    }
                    case dStamp:                                               // DENIED
                    {
                        const int sc = 3, w = Monsters::Font::width (d.text, sc) + 24, h = 7 * sc + 18;
                        const float slam = d.age < 0.18f ? 1.0f + 1.6f * (1.0f - d.age / 0.18f) : 1.0f;
                        g.saveState();
                        g.addTransform (juce::AffineTransform::scale (slam, slam, d.x, d.y).rotated (-0.22f, d.x, d.y));
                        const float a = juce::jmin (1.0f, d.age / 0.1f) * fadeOut;
                        g.setColour (juce::Colour (d.col).withAlpha (0.2f * a)); g.fillRect ((int) d.x - w / 2, (int) d.y - h / 2, w, h);
                        g.setColour (juce::Colour (d.col).withAlpha (a)); g.drawRect ((int) d.x - w / 2, (int) d.y - h / 2, w, h, 4);
                        Monsters::Font::draw (g, d.text, (int) d.x - w / 2 + 12, (int) d.y - 7 * sc / 2, sc, juce::Colour (d.col).withAlpha (a));
                        g.restoreState();
                        break;
                    }
                    case dRadio:                                               // HQ answers
                    {
                        const int w = Monsters::Font::width (d.text, 2) + 16, h = 26, x = (int) d.x - w / 2, y = (int) d.y - h;
                        const float a = juce::jmin (1.0f, d.age / 0.12f) * fadeOut;
                        g.setColour (juce::Colour (0xff0e0d10).withAlpha (a)); g.fillRect (x, y, w, h);
                        g.setColour (juce::Colour (d.col).withAlpha (a)); g.drawRect (x, y, w, h, 2);
                        for (int k = 0; k < 3; ++k)                              // crackle in the corner
                            g.fillRect (x + w - 8 + (int) (hash2 ((int) (time * 20.0f), k) * 6.0f), y + 3 + k * 3, 2, 2);
                        Monsters::Font::draw (g, d.text, x + 8, y + 6, 2, juce::Colour (0xfff1ece0).withAlpha (a));
                        break;
                    }
                    case dButt:
                    {
                        const int x = (int) d.x, y = (int) d.y;
                        g.setColour (juce::Colour (0xfff1ece0)); g.fillRect (x - 4 + (int) (std::sin (d.age * 20.0f) * 3.0f), y - 1, 8, 3);
                        g.setColour (juce::Colour (0xffff7a1c)); g.fillRect (x - 4 + (int) (std::sin (d.age * 20.0f) * 3.0f), y - 1, 2, 3);
                        break;
                    }
                    case dLaser:                                               // the scanning line
                    {
                        const int y = 50 + (int) ((float) (H - 50) * u);
                        g.setColour (juce::Colour (0xffe62a2a).withAlpha (0.10f)); g.fillRect (0, y - 30, W, 30);
                        g.setColour (juce::Colour (0xffe62a2a).withAlpha (0.55f)); g.fillRect (0, y - 2, W, 4);
                        g.setColour (juce::Colour (0xfff1ece0).withAlpha (0.8f)); g.fillRect (0, y - 1, W, 2);
                        for (int x = 0; x < W; x += 24)                                   // tick marks, like a ruler
                            g.fillRect (x, y + 3, 1, (x / 24) % 5 == 0 ? 7 : 3);
                        break;
                    }
                    case dRoll:                                                // vertical hold: the picture rolls
                    {
                        const float f = std::fmod (u * 2.0f, 1.0f);
                        const int y = (int) (f * (float) (H + 160)) - 100;
                        g.setColour (juce::Colour (0xff0e0d10).withAlpha (0.40f)); g.fillRect (0, y, W, 90);
                        for (int k = 0; k < 90; k += 6) { g.setColour (juce::Colours::white.withAlpha (0.05f)); g.fillRect (0, y + k, W, 2); }
                        g.setColour (juce::Colours::white.withAlpha (0.6f)); g.fillRect (0, y, W, 2); g.fillRect (0, y + 88, W, 2);
                        for (int k = 0; k < 40; ++k)                                       // snow
                        {
                            const int tick = (int) (time * 30.0f);
                            g.setColour (juce::Colours::white.withAlpha (0.5f));
                            g.fillRect ((int) (hash2 (tick, k) * (float) W) / 2 * 2, y + (int) (hash2 (tick, k + 99) * 90.0f), 4 + (int) (hash2 (tick, k + 7) * 14.0f), 2);
                        }
                        break;
                    }
                    case dSnow:                                                // changing channel
                    {
                        const float a = std::sin (u * juce::MathConstants<float>::pi);
                        const int tick = (int) (time * 30.0f), cell = 20;
                        for (int cy = 0, row = 0; cy < H; cy += cell, ++row)
                            for (int cx = 0, col = 0; cx < W; cx += cell, ++col)
                            {
                                const float h = hash2 (tick * 131 + row, col);
                                g.setColour ((h > 0.5f ? juce::Colours::white : juce::Colours::black).withAlpha (0.8f * a * (0.5f + 0.5f * h)));
                                g.fillRect (cx, cy, cell, cell);
                            }
                        static const juce::uint32 bars[7] = { 0xfff1ece0, 0xffe6d82a, 0xff2ad8e6, 0xff2ae65a, 0xffe62ad8, 0xffe62a2a, 0xff2a3ae6 };
                        if (u > 0.3f && u < 0.7f)
                            for (int k = 0; k < 7; ++k) { g.setColour (juce::Colour (bars[k]).withAlpha (0.9f)); g.fillRect (k * W / 7, H / 2 - 110, W / 7 + 1, 220); }
                        break;
                    }
                    default: break;
                }
            }
        }

        // STATIC as a test card
        void drawCard (juce::Graphics& g) const
        {
            static const juce::uint32 bars[7] = { 0xfff1ece0, 0xffe6d82a, 0xff2ad8e6, 0xff2ae65a, 0xffe62ad8, 0xffe62a2a, 0xff2a3ae6 };
            const float sz = C.size;
            const int w = (int) (42.0f * sz) / 7 * 7, h = (int) (52.0f * sz), x0 = (int) C.x - w / 2, y1 = (int) (C.y - C.z) - (int) (8.0f * sz), y0 = y1 - h;
            g.setColour (juce::Colours::black.withAlpha (0.22f));
            g.fillEllipse (C.x - 20.0f * sz, C.y - 2.0f, 40.0f * sz, 6.0f);
            g.setColour (juce::Colour (0xff2a2a30));
            g.fillRect (x0 + 5, y1, 5, (int) (8.0f * sz)); g.fillRect (x0 + w - 10, y1, 5, (int) (8.0f * sz));
            g.fillRect (x0 - 4, y0 - 4, w + 8, h + 8);
            const int tick = (int) (time * 20.0f);
            for (int k = 0; k < 7; ++k)
            {
                g.setColour (juce::Colour (bars[k]));
                g.fillRect (x0 + k * (w / 7), y0, w / 7, h);
            }
            for (int k = 0; k < 4; ++k)                                           // the picture slips now and then
            {
                if (hash2 (tick, k) < 0.2f)
                {
                    g.setColour (juce::Colour (0xfff1ece0).withAlpha (0.8f));
                    g.fillRect (x0, y0 + (int) (hash2 (tick, k + 5) * (float) h) / 2 * 2, w, 3);
                }
            }
            g.setColour (juce::Colour (0xff0e0d10)); g.fillRect (x0, y1 - 8, w, 8);
            g.setColour (((int) (time * 2.0f)) % 2 == 0 ? juce::Colour (0xffe62a2a) : juce::Colour (0xff0e0d10)); g.fillRect (x0 + w - 8, y1 - 6, 4, 4);
        }

        // what a character holds in its hand
        void drawProp (juce::Graphics& g, float x, float y) const
        {
            const float f = (float) C.face, sz = C.size;
            const float hx = x + f * 12.0f * sz, hy = y - 28.0f * sz;
            switch (C.prop)
            {
                case 1: case 2:                                                   // a baguette, or what is left of it
                {
                    const float len = (C.prop == 1 ? 34.0f : 13.0f) * sz;
                    g.saveState();
                    g.addTransform (juce::AffineTransform::rotation (C.propA * f, hx, hy));
                    const float x0 = f > 0.0f ? hx : hx - len;
                    g.setColour (juce::Colour (0xff7a4a1c)); g.fillRect (x0 - 1.0f, hy - 4.0f * sz, len + 2.0f, 8.0f * sz);
                    g.setColour (juce::Colour (0xffd9a35b)); g.fillRect (x0, hy - 3.0f * sz, len, 6.0f * sz);
                    g.setColour (juce::Colour (0xff7a4a1c));
                    for (float k = 6.0f; k < len - 4.0f; k += 8.0f) g.fillRect (x0 + k, hy - 2.0f * sz, 2.0f, 4.0f * sz);
                    g.restoreState();
                    break;
                }
                case 3:                                                           // a lighter, with a flame at the cigarette
                {
                    const auto tip = cigaretteTip();
                    g.setColour (juce::Colour (0xffc9c9d4)); g.fillRect (tip.x + f * 3.0f - 2.0f, tip.y + 2.0f, 5.0f, 8.0f);
                    const int fl = 4 + (int) (hash2 ((int) (time * 25.0f), 3) * 4.0f);
                    g.setColour (juce::Colour (0xffff7a1c)); g.fillRect (tip.x + f * 3.0f - 2.0f, tip.y - 2.0f - (float) fl, 4.0f, (float) fl + 4.0f);
                    g.setColour (juce::Colour (0xffffe27a)); g.fillRect (tip.x + f * 3.0f - 1.0f, tip.y - (float) fl * 0.5f, 2.0f, (float) fl * 0.5f + 3.0f);
                    break;
                }
                case 5:                                                           // a remote
                {
                    const float ry = hy - 6.0f;
                    g.setColour (juce::Colour (0xff0e0d10)); g.fillRect (hx - 4.0f, ry, 9.0f, 16.0f);
                    g.setColour (juce::Colour (0xffe62a2a)); g.fillRect (hx - 1.0f, ry + 3.0f, 3.0f, 3.0f);
                    g.setColour (juce::Colour (0xfff1ece0)); g.fillRect (hx - 2.0f, ry + 9.0f, 5.0f, 2.0f);
                    if (((int) (time * 12.0f)) % 2 == 0) { g.setColour (juce::Colour (0xffe62a2a)); g.fillRect (hx + f * 8.0f, ry - 2.0f, 3.0f, 3.0f); }
                    break;
                }
                case 6:                                                           // a rubber stamp
                {
                    const float lift = C.propA * 22.0f * sz;
                    g.setColour (juce::Colour (0xff8a8a92)); g.fillRect (hx - 3.0f, hy - 26.0f - lift, 6.0f, 14.0f);
                    g.setColour (juce::Colour (0xff3d2f4a)); g.fillRect (hx - 9.0f, hy - 12.0f - lift, 18.0f, 6.0f);
                    g.setColour (juce::Colour (0xffd62839)); g.fillRect (hx - 9.0f, hy - 6.0f - lift, 18.0f, 3.0f);
                    break;
                }
                default: break;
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

            // the lasting things (the full-screen ones: the scanning line, the rolling picture, the snow)
            for (const auto& d : decos)
            {
                if (d.kind == dLaser || d.kind == dRoll || d.kind == dSnow) { now = getLocalBounds(); break; }
                now = now.getUnion (juce::Rectangle<int> ((int) d.x - 230, (int) d.y - 140, 460, 280));
            }
            if (! links.empty() || ! ghost.empty()) now = getLocalBounds();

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
        std::vector<Deco> decos;
        std::vector<Link> ghost;                               // the traces while they are pulled back
        std::vector<Target> scanTargets;                       // AGENT's list
        std::array<juce::Point<float>, 3> moshV {};
        std::array<float, 3> moshCool {};
        bool ctl = false;                                      // SKRIM moves his helpers himself (mosh pit, crowd surf)
        int holdParam = -1;                                    // a parameter that a long step is working on
        bool holdGesture = false;
        float slimeT = 0.0f, linkAge = 0.0f, unplugT = 0.0f;
        std::set<int> inUse;                                   // parameters that a character is working on right now
        std::vector<Tween> tweens;
        std::vector<std::vector<juce::Point<int>>> rays;
        std::vector<Teeth> teethList;
        std::map<int, Touched> touched;
        std::array<std::array<juce::Image, 5>, 2> imgs;
        juce::Random rnd { 2024 };
    };
}
