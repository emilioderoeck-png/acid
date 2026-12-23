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
            case SMP_ROOT: case SMP_SEMI: case SMP_FINE: case TUNING: case PENV_AMT: case PENV_TIME: case BEND:
                return true;
            default:
                return false;
        }
    }

    // never: pitch, level, the chord switch, the sequencer, the generator and the randomiser
    inline bool neverTouch (int p)
    {
        return pitchLike (p) || p == VOLUME || p == VELO || p == POLY || p == RAND_AMT || (p >= SEQ_ON && p <= GEN_RANGE);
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

    // ------------------------------------------------------------------------------------------ the new look
    // In the new interface there is no glass stage and no pixel sprite: the head tears itself out of the poster and is drawn
    // by the look (Look/Poster.h). The behaviour below is the same; only what is drawn goes through here.
    struct Poster
    {
        struct Colours { juce::uint32 c, d, p, s; };
        struct HeadPose
        {
            int slot = 0, theme = 0;
            juce::Point<float> chin;
            float size = 1.0f, stretchX = 1.0f, stretchY = 1.0f, rotation = 0.0f, lookX = 0.0f, bite = 0.0f, split = 0.0f, alpha = 1.0f;
            bool mirrored = false;
            juce::uint32 tint = 0;
        };
        virtual ~Poster() = default;
        virtual Colours colours (int theme) = 0;
        virtual void head (juce::Graphics&, const HeadPose&) = 0;
        virtual juce::Rectangle<float> headBox (int theme, juce::Point<float> chin, float size) = 0;
        virtual float textWidth (const juce::String&, float height) = 0;
        virtual void text (juce::Graphics&, const juce::String&, float x, float baseline, float height, juce::Colour) = 0;
        virtual void setHole (bool) = 0;
        virtual void setShake (float) = 0;
    };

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
            if (poster != nullptr && i >= Monsters::kFirstGiant && mode != Off)        // a titan cannot be out: at once
            {
                restoreNow();
                queue.clear();
                mode = Off; C = {}; held = false;
                poster->setShake (0.0f); poster->setHole (false);
                repaint();
            }
            theme = i;
            for (auto& row : imgs) for (auto& im : row) im = juce::Image();
            if (i >= 0 && i < Monsters::kFirstGiant)
                for (int pose = 0; pose < 2; ++pose)
                    for (int gl = 0; gl < 5; ++gl)
                        imgs[(size_t) pose][(size_t) gl] = Monsters::render (i, false, 1u, kScale, pose != 0, i == 5, (float) gl * 0.25f);       // (LUNA comes on her motorbike)
        }

        void setStageRect (juce::Rectangle<int> r) { stageRect = r; }

        // the new look takes over the drawing (nullptr: back to the glass stage and the sprite). If he is out he stays out.
        void setPoster (Poster* p)
        {
            if (p == poster) return;
            poster = p;
            if (poster != nullptr) poster->setHole (C.out);
            glass = crack = teeth = flash = burst = shake = punchArm = 0.0f;
            shards.clear();
            repaint();
        }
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
                if (poster != nullptr && instant)
                {
                    mode = Out;
                    C = {};
                    C.out = true;
                    C.x = (float) stageRect.getCentreX(); C.y = (float) stageRect.getBottom() + 90.0f; C.size = 1.0f;
                    poster->setHole (true);
                    return;
                }
                if (poster != nullptr)
                {
                    mode = Intro;
                    C = {};
                    push (Step::make (Step::Shake, 0.4f));
                    push (Step::make (Step::TakeOver));
                    push (Step::make (Step::Wait, 0.25f));
                    auto h = Step::make (Step::Hop, (float) stageRect.getCentreX() + 20.0f, (float) stageRect.getBottom() + 100.0f, 0.7f, 58.0f);
                    h.i = 1;
                    push (h);
                    push (say (line (kFree), 1.5f));
                    push (Step::make (Step::SetMode, (float) Out));
                    return;
                }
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
            else if (poster != nullptr)
            {
                mode = Outro;
                poster->setShake (0.0f);
                if (C.out)
                {
                    push (Step::make (Step::Restore));
                    push (say (line (kHome), 1.2f));
                    push (Step::make (Step::Walk, (float) stageRect.getCentreX(), (float) stageRect.getBottom() + 100.0f, 130.0f));
                    auto h = Step::make (Step::Hop, (float) stageRect.getCentreX(), (float) stageRect.getBottom(), 0.65f, 46.0f);
                    h.i = 2;
                    push (h);
                    push (Step::make (Step::GiveBack));
                }
                push (Step::make (Step::SetMode, (float) Off));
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
            if (poster == nullptr)
            {
                push (Step::make (Step::Heal, 1.1f));
                push (Step::make (Step::GlassFade, 0.0f, 0.5f));
            }
            push (Step::make (Step::SetMode, (float) Off));
        }

        // ---- picking him up
        bool hitTest (int x, int y) override
        {
            if (held) return true;
            if (blockAt ({ x, y }) >= 0 || blobAt ({ x, y }) >= 0) return true;
            return mode == Out && C.out && ! C.hidden && ! inLogo && bodyRect().contains (x, y);
        }

        juce::MouseCursor getMouseCursor() override { return held ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::PointingHandCursor; }

        void mouseDown (const juce::MouseEvent& e) override
        {
            wiping = false;
            const bool onChar = mode == Out && C.out && ! C.hidden && ! inLogo && bodyRect().contains (e.getPosition());
            if (! onChar)
            {
                if (const int bl = blobAt (e.getPosition()); bl >= 0) { popBlob (bl, true); return; }
                if (const int bi = blockAt (e.getPosition()); bi >= 0)
                {
                    wiping = true; wipeAcc = 0.0f; lastWipe = e.getPosition();
                    wipe (bi);
                    return;
                }
            }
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
            if (wiping)
            {
                const auto p = e.getPosition();
                wipeAcc += (float) p.getDistanceFrom (lastWipe);
                lastWipe = p;
                if (wipeAcc > 34.0f)
                {
                    wipeAcc = 0.0f;
                    if (const int bi = blockAt (p); bi >= 0) wipe (bi);
                }
                return;
            }
            if (held) grabbed = e.getEventRelativeTo (this).getPosition();
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (wiping) { wiping = false; return; }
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
                C.y = juce::jlimit (minY(), (float) getHeight() - 2.0f, C.y);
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
                const bool dragging = ms.isDragging() && inside && ! wiping;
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
                    if (theme == 4 && confiscateT > 0.0f) confiscateAt (dragStart);
                    else if (rnd.nextFloat() < 0.75f) sabotageAt (dragStart);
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
            confiscateT = juce::jmax (0.0f, confiscateT - dt);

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
            if (theme == 5 && C.out && ! C.hidden && C.walking && ((int) (time * 30.0f)) % 3 == 0 && mode == Out)
                emit (C.x - (float) C.face * 26.0f * C.size, C.y - 5.0f, -(float) C.face * (20.0f + rnd.nextFloat() * 20.0f), -6.0f - rnd.nextFloat() * 8.0f, 0.7f, 5.0f, 0xff8c8c96, 0);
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

        // LUNA's biker gang: variations of her, from both edges of the window
        void summonGang()
        {
            minions.clear();
            static const juce::uint32 tints[] = { 0xffe62a2a, 0xff2ad8e6, 0xff8cff2e, 0xffffb02e, 0xffb02ae6 };
            const float W = (float) getWidth(), H = (float) getHeight();
            for (int k = 0; k < 5; ++k)
            {
                Minion m;
                m.b.C = C;
                const bool fromLeft = k % 2 == 0;
                m.b.C.x = fromLeft ? 20.0f : W - 20.0f;
                m.b.C.y = 250.0f + (H - 330.0f) * (float) k / 4.0f;
                m.b.C.z = 0.0f; m.b.C.rot = 0.0f; m.b.C.sq = 0.0f; m.b.C.prop = 0; m.b.C.nocig = false;
                m.b.C.size = 0.8f + 0.15f * (float) (k % 3);
                m.b.C.face = fromLeft ? 1 : -1;
                m.b.C.tint = tints[k]; m.b.C.hat = 1 + k % 4;
                m.spawn = 1.0f; m.life = 15.0f;
                m.b.nextChat = 2.0f + rnd.nextFloat() * 3.0f;
                m.b.pause = 0.0f;
                m.b.q.push_back (Step::make (Step::Walk, fromLeft ? W - 60.0f : 60.0f, m.b.C.y, 420.0f, 105.0f));       // first they ride across in formation
                rings.push_back ({ m.b.C.x, m.b.C.y, 0.0f, 1 });
                minions.push_back (std::move (m));
            }
        }

        // ---------------------------------------------------------------------------- things in your way
        // something that is in your way: it blocks the mouse over its area until you scrub it off (a few clicks, or drag over it), or it goes away by itself
        enum BlockKind { bGoo = 0, bTape, bSnow, bPaint, bFlood, bBlack };
        struct Block { int kind = 0; juce::Rectangle<int> r; float age = 0, life = 8; int hits = 0, need = 4; int param = -1; juce::String text; };
        // MAW's little slimes: they crawl to a knob, sit on it and turn it; a click squashes one
        struct Blob  { float x = 0, y = 0, z = 0, tx = 0, ty = 0, age = 0, sit = 0, from = 0, to = 0; int param = -1; int state = 0; juce::Rectangle<int> box; };
        Block& addBlock (int kind, juce::Rectangle<int> r, float life, int need, const juce::String& text = {}, int param = -1)
        {
            if (blocks.size() > 24) blocks.erase (blocks.begin());
            Block b;
            b.kind = kind; b.r = r; b.life = life; b.need = need; b.text = text; b.param = param;
            blocks.push_back (std::move (b));
            return blocks.back();
        }

        int blockAt (juce::Point<int> p) const
        {
            for (int i = (int) blocks.size() - 1; i >= 0; --i)
                if (blocks[(size_t) i].age < blocks[(size_t) i].life && blocks[(size_t) i].r.contains (p)) return i;
            return -1;
        }

        void wipe (int i)
        {
            auto& b = blocks[(size_t) i];
            if (b.need >= 999) return;
            const auto c = b.r.getCentre();
            const juce::uint32 col = b.kind == bGoo ? 0xffa6ff2e : (b.kind == bTape ? 0xffe6d82a : (b.kind == bSnow ? 0xfff1ece0 : neonOf()));
            if (++b.hits >= b.need)
            {
                b.age = b.life;
                for (int k = 0; k < 16; ++k) emit ((float) c.x + (rnd.nextFloat() - 0.5f) * (float) b.r.getWidth(), (float) c.y + (rnd.nextFloat() - 0.5f) * (float) b.r.getHeight(),
                                                   (rnd.nextFloat() - 0.5f) * 240.0f, -40.0f - rnd.nextFloat() * 120.0f, 0.6f, 5.0f, col, 1);
            }
            else
                for (int k = 0; k < 5; ++k) emit ((float) c.x + (rnd.nextFloat() - 0.5f) * (float) b.r.getWidth(), (float) c.y + (rnd.nextFloat() - 0.5f) * (float) b.r.getHeight(),
                                                  (rnd.nextFloat() - 0.5f) * 120.0f, -20.0f - rnd.nextFloat() * 60.0f, 0.4f, 4.0f, col, 1);
        }

        float floodLevel (float age, float life) const
        {
            const float maxL = 0.42f * (float) getHeight();
            auto sm = [] (float x) { x = juce::jlimit (0.0f, 1.0f, x); return x * x * (3.0f - 2.0f * x); };
            return maxL * (sm (age / 1.6f) * (1.0f - sm ((age - (life - 2.5f)) / 2.5f)));
        }

        void updateBlocks (float dt)
        {
            for (auto& b : blocks)
            {
                b.age += dt;
                if (b.kind == bFlood) { const int h = (int) floodLevel (b.age, b.life); b.r = { 0, getHeight() - h, getWidth(), h }; }
                if (b.kind == bBlack) b.r = getLocalBounds();
            }
            blocks.erase (std::remove_if (blocks.begin(), blocks.end(), [] (const Block& b) { return b.age >= b.life; }), blocks.end());
        }

        // ---- the little slimes
        int blobAt (juce::Point<int> p) const
        {
            for (int i = (int) blobs.size() - 1; i >= 0; --i)
                if (juce::Rectangle<int> ((int) blobs[(size_t) i].x - 16, (int) (blobs[(size_t) i].y - blobs[(size_t) i].z) - 26, 32, 30).contains (p)) return i;
            return -1;
        }

        void popBlob (int i, bool byUser)
        {
            auto b = blobs[(size_t) i];
            if (b.state == 1)
            {
                if (gesture) gesture (b.param, false);
                inUse.erase (b.param);
            }
            blobs.erase (blobs.begin() + i);
            splats.push_back ({ b.x, b.y, 0.0f, (unsigned) rnd.nextInt (100000) });
            for (int k = 0; k < 10; ++k) emit (b.x, b.y - 8.0f, (rnd.nextFloat() - 0.5f) * 200.0f, -30.0f - rnd.nextFloat() * 140.0f, 0.6f, 5.0f, 0xffa6ff2e, 1);
            if (byUser) say2 ("SPLORT!", 0.6f);
        }

        void clearBlobs()
        {
            while (! blobs.empty()) popBlob ((int) blobs.size() - 1, false);
        }

        void updateBlobs (float dt)
        {
            for (int i = (int) blobs.size() - 1; i >= 0; --i)
            {
                auto& b = blobs[(size_t) i];
                b.age += dt;
                if (b.state == 0)
                {
                    const float dx = b.tx - b.x, dy = b.ty - b.y, d = std::hypot (dx, dy);
                    if (d < 5.0f)
                    {
                        if (inUse.count (b.param) != 0 || ! mayTouch (b.param, getReal)) { popBlob (i, false); continue; }
                        b.state = 1; b.sit = 0.0f; b.z = 0.0f;
                        b.from = getNorm (b.param);
                        const float lo = b.param == AE_S ? 0.35f : 0.04f, hi = 0.96f;
                        b.to = b.from < 0.5f ? hi - rnd.nextFloat() * 0.15f : lo + rnd.nextFloat() * 0.15f;
                        inUse.insert (b.param);
                        if (touched.find (b.param) == touched.end()) touched[b.param] = { b.from, b.from };
                        if (gesture) gesture (b.param, true);
                    }
                    else
                    {
                        const float st = juce::jmin (d, 95.0f * dt);
                        b.x += dx / d * st; b.y += dy / d * st;
                        b.z = std::abs (std::sin (b.age * 9.0f)) * 8.0f;
                    }
                }
                else
                {
                    b.sit += dt;
                    b.z = std::abs (std::sin (b.sit * 7.0f)) * 2.0f;
                    const float k = juce::jmin (1.0f, b.sit / 6.5f), v = b.from + (b.to - b.from) * k * k * (3.0f - 2.0f * k);
                    setNorm (b.param, v);
                    touched[b.param].last = v;
                    if (b.sit >= 8.5f) popBlob (i, false);
                }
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
            blocks.clear();
            clearBlobs();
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
            }
            for (auto& p : parts)
            {
                p.age += dt; p.x += p.vx * dt; p.y += p.vy * dt;
                if (p.kind == 1) p.vy += 300.0f * dt;
            }
            parts.erase (std::remove_if (parts.begin(), parts.end(), [] (const Part& p) { return p.age >= p.life; }), parts.end());

            updateDecos (dt);
            updateBlocks (dt);
            updateBlobs (dt);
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
                if (it->age >= it->life)
                {
                    splats.push_back ({ it->tx, it->ty, 0.0f, (unsigned) rnd.nextInt (100000) });
                    if (it->block)                                                    // it landed on a knob: stuck, and turned
                    {
                        addBlock (bGoo, it->box.expanded (6), 10.0f, 4, {}, it->param);
                        if (it->param >= 0 && inUse.count (it->param) == 0 && mayTouch (it->param, getReal)) setInstant (it->param, farValue (it->param));
                    }
                    it = goos.erase (it);
                }
                else ++it;
            for (auto& sp : splats) sp.age += dt;
            splats.erase (std::remove_if (splats.begin(), splats.end(), [] (const Splat& sp) { return sp.age > 8.0f; }), splats.end());
        }

        juce::Point<float> mouthPoint() const
        {
            if (poster != nullptr) return { C.x, C.y - C.z - 34.0f * C.size };
            // MAW's mouth is at cell (14, 17.5)
            return { C.x + (float) C.face * 4.0f * C.size, C.y - C.z - (28.0f - 17.5f) * C.size * (float) kScale };
        }

        juce::Point<float> cigaretteTip() const
        {
            if (poster != nullptr) return { C.x + (float) C.face * 34.0f * C.size, C.y - C.z - 16.0f * C.size };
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
            drawBlocks (g);
            drawLogoFx (g);
            drawLinks (g);
            helperDrawing = true;
            poseSlot = 1;
            for (auto& m : minions)
            {
                swapBody (m.b);
                if (C.out) { drawFocus (g); drawChar (g); drawBubble (g); }
                swapBody (m.b);
                poseSlot = juce::jmin (6, poseSlot + 1);
            }
            poseSlot = 0;
            helperDrawing = false;
            if (C.out)
            {
                drawFocus (g);
                drawChar (g);
                drawBubble (g);
            }
            drawBlobs (g);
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
                     Graffiti, Mosh, Surf, ChannelSurf, VHold, TestCard, Eat, Burp, Mime, Baguette, Zap, Scan, Stamp, Comms, Donut, Stunt, Flick,
                     Flood, GooBomb, Swarm, Jam, TvOff, Heist, Photobomb, Lockdown, Confiscate, Dive, Gang, DriveBy, Shake };
            T type = Wait;
            float a = 0, b = 0, c = 0, d = 0;
            int i = 0, face = 1;
            juce::Point<int> aim;
            juce::Rectangle<int> rect;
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
            juce::uint32 tint = 0; int hat = 0;             // the biker gang: another colour, another hat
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
        struct Goo   { float x, y, vx, vy, age, life, tx, ty; int param = -1; juce::Rectangle<int> box; bool block = false; };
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
            if (poster != nullptr) return poster->headBox (theme, { C.x, C.y - C.z }, C.size).getSmallestIntegerContainer();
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
                  "RIDE OR DIE!|GANG'S HERE.|WE RIDE!", "", "", "", "LATER." } };
            const int th = juce::jlimit (0, 5, theme);
            if (th == 2 && (kind == kTwist || kind == kPress || kind == kTab || kind == kIdle)) return gibberish();
            const auto sa = juce::StringArray::fromTokens (juce::String (L[th][juce::jlimit (0, (int) kLines - 1, kind)]), "|", "");
            return sa.isEmpty() ? juce::String() : sa[rnd.nextInt (sa.size())];
        }
        int floorY() const { return stageRect.getBottom() - (poster != nullptr ? 0 : 18); }
        float minY() const { return poster != nullptr ? 140.0f : 60.0f; }      // (a head is taller than the sprite was)
        bool shownAnything() const { return ! blocks.empty() || ! blobs.empty() || ! decos.empty() || ! ghost.empty() || ! minions.empty() || ! parts.empty() || ! goos.empty() || ! splats.empty() || ! rings.empty() || logoFx > 0.0f || ! links.empty() || glass > 0.0f || teeth > 0.0f || crack > 0.0f || flash > 0.0f || burst > 0.0f || bubbleT > 0.0f || ! shards.empty() || C.out; }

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

        // walk up to a knob and set it to a value
        void twistTo (const Target& t, float to, bool careful)
        {
            const bool left = t.aim.x > 90;
            const float sx = (float) (left ? t.aim.x - 40 : t.aim.x + 40), sy = (float) juce::jmax (80, t.aim.y + 24);
            go (sx, sy);
            auto s = Step::make (Step::Turn, to, 0.0f, 0.0f, careful ? 0.0f : 1.0f);
            s.i = t.param; s.aim = t.aim; s.face = left ? 1 : -1;
            push (s);
            lastParam = t.param;
        }

        // the controls around a target, as one area (to cover it)
        juce::Rectangle<int> groupRect (const Target& t)
        {
            auto r = t.b;
            if (findTargets)
                for (const auto& o : findTargets())
                    if (o.param >= 0 && std::hypot ((float) (o.aim.x - t.aim.x), (float) (o.aim.y - t.aim.y)) < 120.0f) r = r.getUnion (o.b);
            r = r.expanded (8);
            if (r.getWidth() > 380 || r.getHeight() > 240)
                r = juce::Rectangle<int> (juce::jmin (380, r.getWidth()), juce::jmin (240, r.getHeight())).withCentre (t.aim);
            return r;
        }

        // a few random knobs of the page that is showing, changed at once
        void shuffleSome (int n)
        {
            if (! findTargets) return;
            auto all = findTargets();
            for (int k = 0; k < n && ! all.empty(); ++k)
            {
                const int ix = rnd.nextInt ((int) all.size());
                const auto t = all[(size_t) ix];
                all.erase (all.begin() + ix);
                if (t.param >= 0 && t.kind == kKnob && inUse.count (t.param) == 0 && mayTouch (t.param, getReal)) setInstant (t.param, farValue (t.param));
            }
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
            push (Step::make (Step::Wait, theme == 4 ? 0.3f + rnd.nextFloat() * 0.6f : 0.05f + rnd.nextFloat() * 0.35f));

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
            st.i = t.param; st.aim = t.aim; st.face = face; st.rect = t.b;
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
            const int n = juce::jmin ((int) knobs.size(), 6);
            for (int k = 0; k < n; ++k)
            {
                const int ix = rnd.nextInt ((int) knobs.size());
                scanTargets.push_back (knobs[(size_t) ix]);
                knobs.erase (knobs.begin() + ix);
            }
            std::sort (scanTargets.begin(), scanTargets.end(), [] (const Target& a, const Target& b) { return a.b.getY() < b.b.getY(); });
            push (Step::make (Step::Scan));
            for (const auto& t : scanTargets) twistTo (t, std::round (juce::jlimit (0.05f, 0.95f, farValue (t.param)) * 20.0f) / 20.0f, true);       // precise, and wrecked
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

        void planStunt (const Target& t, std::vector<Target> toggles)
        {
            const float W = (float) getWidth();
            const float sx = juce::jlimit (40.0f, W - 40.0f, (float) t.aim.x + (t.aim.x > (int) (W * 0.5f) ? -1.0f : 1.0f) * (190.0f + rnd.nextFloat() * 60.0f));
            go (sx, (float) t.aim.y + 30.0f + rnd.nextFloat() * 20.0f);
            push (Step::make (Step::Stunt, (float) t.aim.x, (float) (t.aim.y + 38)));
            stomp (t);                                                                  // and then she stomps a few more around it
            std::sort (toggles.begin(), toggles.end(), [&] (const Target& a, const Target& b) { return a.aim.getDistanceFrom (t.aim) < b.aim.getDistanceFrom (t.aim); });
            int more = 0;
            for (const auto& o : toggles) if (o.param != t.param && more++ < 3) stomp (o);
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

        void planRiot (std::vector<Target> pool)
        {
            if (pool.size() < 3) return;
            std::sort (pool.begin(), pool.end(), [] (const Target& a, const Target& b) { return a.aim.x < b.aim.x; });
            const size_t bodies = 1 + minions.size();
            const size_t per = juce::jmin ((size_t) 5, pool.size() / bodies);
            if (per == 0) return;
            push (say ("RIOT!!", 1.2f));
            for (size_t b = 0; b < bodies; ++b)                                        // each of them gets a part of the window to wreck
            {
                if (b > 0) { swapBody (minions[b - 1].b); queue.clear(); pause = 0.0f; }
                for (size_t k = 0; k < per; ++k) twist (pool[b * per + k], true);
                if (b > 0) swapBody (minions[b - 1].b);
            }
        }

        void planDive (std::vector<Target> toggles, const Target& anchor)
        {
            std::sort (toggles.begin(), toggles.end(), [&] (const Target& a, const Target& b)
                       { return a.aim.getDistanceFrom (anchor.aim) < b.aim.getDistanceFrom (anchor.aim); });
            if (toggles.size() > 5) toggles.resize (5);
            go ((float) toggles[0].aim.x, 80.0f);
            push (Step::make (Step::Dive, (float) toggles[0].aim.x, (float) (toggles[0].aim.y + 38)));
            for (const auto& t : toggles) stomp (t);
        }

        void planSprayLock (const Target& t)
        {
            const auto r = groupRect (t);
            go ((float) r.getCentreX(), juce::jmin ((float) getHeight() - 10.0f, (float) r.getBottom() + 30.0f));
            auto st = Step::make (Step::Graffiti);
            st.rect = r;
            push (st);
        }

        void planGooBombs (std::vector<Target> knobs)
        {
            const int n = juce::jmin ((int) knobs.size(), 6);
            if (n == 0) return;
            for (int k = 0; k < n; ++k)
            {
                const int ix = rnd.nextInt ((int) knobs.size());
                const auto t = knobs[(size_t) ix];
                knobs.erase (knobs.begin() + ix);
                auto st = Step::make (Step::GooBomb);
                st.i = t.param; st.aim = t.aim; st.rect = t.b;
                push (st);
                lastParam = t.param;
            }
        }

        void planSwarm (std::vector<Target> knobs)
        {
            swarmTargets.clear();
            const int n = juce::jmin ((int) knobs.size(), 4);
            for (int k = 0; k < n; ++k)
            {
                const int ix = rnd.nextInt ((int) knobs.size());
                swarmTargets.push_back (knobs[(size_t) ix]);
                knobs.erase (knobs.begin() + ix);
            }
            push (Step::make (Step::Swarm));
        }

        void planHeist (const Target& t)
        {
            int face = 1;
            const auto p = besideOf (t, face);
            push (Step::make (Step::Teleport, p.x, p.y));
            auto st = Step::make (Step::Heist);
            st.i = t.param; st.aim = t.aim; st.rect = t.b; st.face = face;
            push (st);
            lastParam = t.param;
            push (Step::make (Step::Teleport, 80.0f + rnd.nextFloat() * (float) (getWidth() - 160), 240.0f + rnd.nextFloat() * (float) (getHeight() - 300)));
        }

        void planLockdown (const Target& t)
        {
            const auto r = groupRect (t);
            go ((float) r.getCentreX(), juce::jmin ((float) getHeight() - 10.0f, (float) r.getBottom() + 34.0f));
            auto st = Step::make (Step::Lockdown);
            st.rect = r;
            push (st);
        }

        void planAudit (std::vector<Target> toggles)
        {
            std::stable_sort (toggles.begin(), toggles.end(), [this] (const Target& a, const Target& b) { return getNorm (a.param) > getNorm (b.param); });      // switches that are on first
            if (toggles.size() > 5) toggles.resize (5);
            push (say ("AUDIT IN PROGRESS.", 1.6f));
            for (const auto& t : toggles) planStamp (t);
        }

        void confiscateAt (juce::Point<int> p)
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
            push (say ("CONFISCATED.", 1.2f));
            go ((float) best.aim.x, (float) (best.aim.y + 40));
            auto st = Step::make (Step::Lockdown, 0.0f, 0.0f, 3.0f, 8.0f);
            st.rect = best.b.expanded (4); st.text = "CONFISCATED";
            push (st);
            pause = 0.3f;
        }

        void planDriveBy (const Target& t)
        {
            const float W = (float) getWidth();
            const bool fromLeft = t.aim.x > (int) (W * 0.5f);
            const float y = (float) t.aim.y + 28.0f;
            go (fromLeft ? 30.0f : W - 30.0f, y);
            push (Step::make (Step::DriveBy, fromLeft ? W - 20.0f : 20.0f, y));
        }

        // each character's own moves: true if one was planned
        bool special (std::vector<Target>& knobs, std::vector<Target>& toggles)
        {
            struct Opt { float w; bool big; std::function<void()> act; };
            std::vector<Opt> opts;
            auto add = [&] (float w, bool big, std::function<void()> f) { if (! big || time - lastBig > 5.0f) opts.push_back ({ w, big, std::move (f) }); };
            auto pick = [this] (std::vector<Target>& v) { return v[(size_t) rnd.nextInt ((int) v.size())]; };

            switch (theme)
            {
                case 0:                                                                   // SKRIM
                {
                    if (helper) { add (1.0f, false, [this] { planGraffiti(); }); break; }
                    bool crew = minions.size() == 2;
                    for (auto& m : minions) crew = crew && m.spawn >= 1.0f && m.vanish <= 0.0f && m.life > 9.0f;
                    if (minions.empty()) add (3.0f, true, [this] { push (Step::make (Step::Summon)); });
                    if (crew && knobs.size() >= 6) add (3.0f, true, [&] { planRiot (knobs); });
                    if (toggles.size() >= 3) add (2.5f, true, [&] { planDive (toggles, pick (toggles)); });
                    if (! knobs.empty()) add (2.5f, false, [&] { planSprayLock (pick (knobs)); });
                    break;
                }
                case 1:                                                                   // STATIC
                    if (logoBounds && time - lastConnect > 20.0f) add (3.0f, true, [this] { planConnect(); });
                    if (! tabRects.empty()) add (2.0f, true, [this] { push (Step::make (Step::ChannelSurf, 5.0f)); });
                    add (2.0f, false, [this] { push (Step::make (Step::Jam)); });
                    add (1.5f, true, [this] { push (Step::make (Step::TvOff)); });
                    add (1.2f, false, [this] { push (Step::make (Step::VHold, 2.4f)); });
                    add (1.2f, false, [this] { push (Step::make (Step::TestCard)); });
                    break;
                case 2:                                                                   // MAW
                    add (2.0f, true, [this] { push (Step::make (Step::Flood)); });
                    if (knobs.size() >= 3) { add (3.0f, false, [&] { planGooBombs (knobs); }); add (2.5f, false, [&] { planSwarm (knobs); }); }
                    if (! knobs.empty()) add (2.5f, false, [&] { planEat (pick (knobs)); });
                    break;
                case 3:                                                                   // RAZOR
                    if (! knobs.empty()) add (3.0f, false, [&] { planHeist (pick (knobs)); });
                    add (2.5f, false, [this] { push (Step::make (Step::Photobomb)); });
                    add (3.0f, false, [&] { planBarrage (knobs, toggles); });
                    break;
                case 4:                                                                   // AGENT
                    if (! knobs.empty()) add (3.0f, true, [&] { planLockdown (pick (knobs)); });
                    if (toggles.size() >= 3) add (3.0f, false, [&] { planAudit (toggles); });
                    if (confiscateT <= 0.0f) add (2.0f, false, [this] { push (Step::make (Step::Confiscate)); });
                    if (knobs.size() >= 3) add (3.0f, false, [&] { planScan (knobs); });
                    break;
                case 5:                                                                   // LUNA
                    if (minions.empty()) add (2.5f, true, [this] { push (Step::make (Step::Gang)); });
                    if (! knobs.empty() || ! toggles.empty()) add (3.0f, false, [&] { planDriveBy (! toggles.empty() && (knobs.empty() || rnd.nextBool()) ? pick (toggles) : pick (knobs)); });
                    if (! knobs.empty()) add (2.5f, false, [&] { planDonut (pick (knobs)); });
                    if (! toggles.empty()) add (2.0f, false, [&] { planStunt (pick (toggles), toggles); });
                    break;
                default: break;
            }
            if (opts.empty() || rnd.nextFloat() > (helper ? 0.12f : 0.68f)) return false;
            float total = 0.0f;
            for (const auto& o : opts) total += o.w;
            float r = rnd.nextFloat() * total;
            for (auto& o : opts)
            {
                r -= o.w;
                if (r <= 0.0f) { if (o.big) lastBig = time; o.act(); return true; }
            }
            opts.back().act();
            return true;
        }

        // STATIC: to the logo, into it, and then everything on the page moves at once
        void planConnect()
        {
            lastConnect = time;
            const auto lb = logoBounds();
            go ((float) lb.getCentreX(), (float) lb.getBottom() + 44.0f);
            push (Step::make (Step::Merge));
            push (Step::make (Step::Connected, 15.0f + rnd.nextFloat() * 4.0f));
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

                case Step::Shake:                                                          // it pulls at the poster before it comes off
                {
                    const float u = juce::jmin (1.0f, s.t / s.a);
                    if (poster != nullptr) poster->setShake (u >= 1.0f ? 0.0f : 0.4f + 0.6f * u);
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
                    if (poster != nullptr)
                    {
                        C.x = (float) stageRect.getCentreX(); C.y = (float) stageRect.getBottom(); C.face = 1;
                        poster->setHole (true);
                    }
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
                    C.y = juce::jlimit (minY(), (float) getHeight() - 2.0f, C.y);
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
                    if (poster != nullptr) moveAsHead (style, lx);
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
                        C.y = juce::jlimit (minY(), (float) getHeight() - 2.0f, s.b);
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
                    if (! s.started) { s.started = true; startLinks(); s.d = 0.0f; }
                    if (s.c < 0.5f && s.t > 6.0f && clickTab && ! tabRects.empty())              // he flips the page under you ...
                    {
                        s.c = 1.0f; s.fx = s.t;
                        ignorePage = true; clickTab (rnd.nextInt ((int) tabRects.size())); ignorePage = false;
                        addDeco (dSnow, 0.0f, 0.0f, 0.6f);
                    }
                    if (s.c > 0.5f && s.c < 1.5f && s.t > s.fx + 0.3f) { s.c = 2.0f; endLinks(); startLinks(); s.d = s.t; }       // ... and takes over that one too
                    runLinks (s.t - s.d, s.a - s.d);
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
                        if (! s.rect.isEmpty())                                                 // he paints over a whole group of controls
                        {
                            addBlock (bPaint, s.rect, 9.0f, 5, w);
                            s.fired = true;
                        }
                        else
                        {
                            auto& d = addDeco (dTag, juce::jlimit (tw * 0.5f + 20.0f, (float) getWidth() - tw * 0.5f - 20.0f, C.x), juce::jmax (110.0f, C.y - 120.0f * C.size), 11.0f, w, neonOf());
                            d.b = spray;
                        }
                        say2 ("PSSSHHT", 1.4f);
                    }
                    const float k = std::sin (s.t * 31.0f);
                    C.rot = k * 0.06f; C.z = std::abs (std::sin (s.t * 9.0f)) * 3.0f; C.ph += dt * 14.0f; C.walking = true;
                    if (s.fired && s.t < spray && ((int) (s.t * 30.0f)) % 2 == 0)
                        emit ((float) s.rect.getX() + rnd.nextFloat() * (float) s.rect.getWidth(), (float) s.rect.getY() + rnd.nextFloat() * (float) s.rect.getHeight(), (rnd.nextFloat() - 0.5f) * 30.0f, 10.0f + rnd.nextFloat() * 20.0f, 0.4f, 4.0f, neonOf(), 2);
                    else if (auto* d = findDeco (dTag, -1))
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
                case Step::ChannelSurf:                                                    // a flood of channels: snow, another page, values shuffled, again
                {
                    constexpr float period = 0.95f;
                    const int n = (int) s.a;
                    if (! s.started) { s.started = true; C.prop = 5; C.propA = 0.0f; say2 ("CHANNEL FLOOD!", 1.2f); }
                    if (s.t > 0.4f && (int) s.c < n && (int) ((s.t - 0.4f) / period) >= (int) s.c)       // the next flip is due
                    {
                        s.c += 1.0f; s.fx = s.t; s.fy = 1.0f;
                        addDeco (dSnow, 0.0f, 0.0f, 0.8f);
                        say2 ("CHANNEL " + juce::String (2 + rnd.nextInt (90)) + "!", 0.9f);
                        C.sq = 0.1f;
                    }
                    if (s.fy > 0.5f && s.t > s.fx + 0.25f)
                    {
                        s.fy = 0.0f; s.from = s.t; s.b = 1.0f;
                        if (clickTab && ! tabRects.empty()) { ignorePage = true; clickTab (rnd.nextInt ((int) tabRects.size())); ignorePage = false; }
                    }
                    if (s.b > 0.5f && s.t > s.from + 0.3f) { s.b = 0.0f; shuffleSome (3); }
                    C.sq *= 0.85f;
                    if (s.t > 0.4f + (float) n * period + 0.6f) { C.prop = 0; C.sq = 0.0f; return true; }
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
                        addBlock (bGoo, s.rect.isEmpty() ? juce::Rectangle<int> (40, 40).withCentre (s.aim) : s.rect.expanded (6), 3.7f, 999, {}, s.i);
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
                        for (auto& b : blocks) if (b.kind == bGoo && b.param == s.i) b.age = b.life;
                        addBlock (bGoo, s.rect.isEmpty() ? juce::Rectangle<int> (40, 40).withCentre (s.aim) : s.rect.expanded (6), 8.0f, 4, {}, s.i);        // and he leaves it stuck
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

                // ---------------------------------------------------------------- MAW's new moves
                case Step::Flood:                                                          // slime rises over the lower half of the window, and he surfs on it
                {
                    constexpr float total = 10.5f;
                    if (! s.started)
                    {
                        s.started = true; s.fx = C.x; s.fy = C.y;
                        addBlock (bFlood, { 0, getHeight(), getWidth(), 0 }, total, 9999, "SLIME");
                        say2 ("BLEARGH!", 1.6f);
                    }
                    const float lvl = floodLevel (s.t, total);
                    const float tx = juce::jlimit (60.0f, (float) getWidth() - 60.0f, s.fx + std::sin (s.t * 0.9f) * 240.0f);
                    C.face = tx > C.x ? 1 : -1;
                    C.x += juce::jlimit (-90.0f * dt, 90.0f * dt, tx - C.x);
                    C.y = juce::jmin (s.fy, (float) getHeight() - lvl + 24.0f + std::sin (s.t * 3.0f) * 3.0f);
                    C.ph += dt * 7.0f; C.walking = true; C.rot = std::sin (s.t * 4.0f) * 0.08f;
                    if (lvl > 20.0f && ((int) (s.t * 30.0f)) % 4 == 0)
                        emit (C.x + (rnd.nextFloat() - 0.5f) * 30.0f, C.y - 6.0f, (rnd.nextFloat() - 0.5f) * 60.0f, -40.0f - rnd.nextFloat() * 50.0f, 0.5f, 5.0f, 0xff8fd43a, 1);
                    if (s.t >= total) { C.rot = 0.0f; C.y = s.fy; return true; }
                    return false;
                }

                case Step::GooBomb:                                                        // one lob of goo at a knob: it gets stuck, and turned
                {
                    if (! s.started) { s.started = true; C.face = (float) s.aim.x > C.x ? 1 : -1; }
                    if (s.t < 0.35f) { C.sq = -0.07f * (s.t / 0.35f); return false; }
                    if (! s.fired)
                    {
                        s.fired = true; C.sq = 0.12f;
                        const auto m = mouthPoint();
                        const float ex = (float) s.aim.x, ey = (float) s.aim.y, T = juce::jlimit (0.5f, 1.0f, std::hypot (ex - m.x, ey - m.y) / 520.0f);
                        Goo gx { m.x, m.y, (ex - m.x) / T, (ey - m.y) / T - 450.0f * T, 0.0f, T, ex, ey };
                        gx.block = true; gx.param = s.i; gx.box = s.rect;
                        goos.push_back (gx);
                        if (rnd.nextFloat() < 0.4f) say2 (rnd.nextBool() ? "BLORP!" : "SPLAT!", 0.7f);
                    }
                    C.sq *= 0.85f;
                    if (s.t >= 0.7f) { C.sq = 0.0f; return true; }
                    return false;
                }

                case Step::Swarm:                                                          // four slimes crawl out and sit on knobs
                {
                    if (! s.started) { s.started = true; say2 ("BLEARGH!", 1.4f); C.face = 1; }
                    if (s.t < 0.7f) { C.sq = -0.08f * (s.t / 0.7f); return false; }
                    const int want = (int) juce::jmin ((size_t) 4, swarmTargets.size());
                    if (s.i < want && s.t > 0.7f + 0.35f * (float) s.i)
                    {
                        const auto& t = swarmTargets[(size_t) s.i];
                        const auto m = mouthPoint();
                        Blob b;
                        b.x = m.x; b.y = C.y; b.tx = (float) t.aim.x; b.ty = (float) t.b.getBottom() + 4.0f;
                        b.param = t.param; b.box = t.b;
                        blobs.push_back (b);
                        C.sq = 0.1f;
                        for (int k = 0; k < 5; ++k) emit (m.x, m.y, (rnd.nextFloat() - 0.5f) * 120.0f, -20.0f - rnd.nextFloat() * 50.0f, 0.4f, 4.0f, 0xffa6ff2e, 1);
                        ++s.i;
                    }
                    C.sq *= 0.9f;
                    if (s.i >= want && s.t > 0.7f + 0.35f * (float) want + 0.4f) { C.sq = 0.0f; return true; }
                    return false;
                }

                // ---------------------------------------------------------------- STATIC's new moves
                case Step::Jam:                                                            // a patch of snow over what you were just working on
                {
                    if (! s.started) { s.started = true; C.prop = 5; say2 ("SIGNAL LOST!", 1.4f); }
                    if (s.t > 0.6f && ! s.fired)
                    {
                        s.fired = true;
                        auto ms = juce::Desktop::getInstance().getMainMouseSource();
                        auto mp = getLocalPoint (nullptr, ms.getScreenPosition()).toInt();
                        if (! getLocalBounds().contains (mp)) mp = { 100 + rnd.nextInt (juce::jmax (1, getWidth() - 200)), 200 + rnd.nextInt (juce::jmax (1, getHeight() - 300)) };
                        const auto r = juce::Rectangle<int> (250, 170).withCentre (mp).constrainedWithin (getLocalBounds().withTrimmedTop (50));
                        addBlock (bSnow, r, 8.0f, 5);
                        addDeco (dSnow, 0.0f, 0.0f, 0.5f);
                    }
                    if (s.t >= 1.3f) { C.prop = 0; return true; }
                    return false;
                }

                case Step::TvOff:                                                          // the whole screen goes off
                {
                    if (! s.started) { s.started = true; addBlock (bBlack, getLocalBounds(), 2.6f, 9999); say2 ("NIGHT NIGHT.", 0.8f); }
                    C.rot = 0.0f;
                    if (s.t >= 3.0f) { say2 ("...HELLO?", 1.2f); return true; }
                    return false;
                }

                // ---------------------------------------------------------------- RAZOR's new moves
                case Step::Heist:                                                          // he steals a control: taped over, turned, locked
                {
                    if (! s.started) { s.started = true; C.face = s.face; }
                    if (s.t < 0.45f) { C.rot = 0.08f * (float) C.face; return false; }
                    if (! s.fired)
                    {
                        s.fired = true; C.rot = 0.0f; C.sq = 0.1f;
                        addBlock (bTape, s.rect.expanded (4), 10.0f, 4, "STOLEN", s.i);
                        if (inUse.count (s.i) == 0 && mayTouch (s.i, getReal)) setInstant (s.i, farValue (s.i));
                        for (int k = 0; k < 8; ++k) emit ((float) s.aim.x, (float) s.aim.y, (rnd.nextFloat() - 0.5f) * 200.0f, -30.0f - rnd.nextFloat() * 100.0f, 0.5f, 4.0f, k % 2 ? 0xffe6d82a : neonOf(), 1);
                        say2 (rnd.nextBool() ? "HON HON HON!" : "C'EST A MOI!", 1.5f);
                    }
                    C.sq *= 0.85f;
                    if (s.t >= 1.4f) { C.sq = 0.0f; return true; }
                    return false;
                }

                case Step::Photobomb:                                                      // he keeps popping up on your cursor and poking what is under it
                {
                    constexpr float total = 6.5f;
                    if (! s.started) { s.started = true; s.fy = 0.0f; say2 ("COUCOU!", 1.2f); }
                    s.fy -= dt;
                    auto ms = juce::Desktop::getInstance().getMainMouseSource();
                    const auto mp = getLocalPoint (nullptr, ms.getScreenPosition()).toInt();
                    const bool inside = getLocalBounds().contains (mp);
                    if (s.fy <= 0.0f && inside)
                    {
                        s.fy = 0.9f;
                        auto& g = addDeco (dGhost, C.x, C.y, 0.5f); g.a = (float) C.face; g.b = C.size; g.vx = pose ? 1.0f : 0.0f;
                        rings.push_back ({ C.x, C.y, 0.0f, 0 });
                        C.x = juce::jlimit (30.0f, (float) getWidth() - 30.0f, (float) mp.x + 34.0f);
                        C.y = juce::jlimit (80.0f, (float) getHeight() - 2.0f, (float) mp.y + 40.0f);
                        C.face = -1;
                        rings.push_back ({ C.x, C.y, 0.0f, 0 });
                        for (int k = 0; k < 6; ++k) emit (C.x + (rnd.nextFloat() - 0.5f) * 30.0f, C.y - 10.0f - rnd.nextFloat() * 40.0f, (rnd.nextFloat() - 0.5f) * 140.0f, -40.0f - rnd.nextFloat() * 80.0f, 0.5f, 4.0f, neonOf(), 1);
                        if (rnd.nextFloat() < 0.5f) say2 (rnd.nextBool() ? "BOO!" : "ICI!", 0.7f);
                        if (findTargets)
                            for (const auto& t : findTargets())
                                if (t.param >= 0 && inUse.count (t.param) == 0 && mayTouch (t.param, getReal) && t.b.expanded (14).contains (mp))
                                {
                                    setInstant (t.param, t.kind == kToggle ? (getNorm (t.param) > 0.5f ? 0.0f : 1.0f) : farValue (t.param));
                                    break;
                                }
                    }
                    if (! inside && s.t > 1.5f) return true;
                    return s.t >= total;
                }

                // ---------------------------------------------------------------- AGENT's new moves
                case Step::Lockdown:                                                       // tape over a whole area
                {
                    if (! s.started) { s.started = true; C.face = 1; say2 (s.text.isEmpty() ? "AREA SEALED." : "EVIDENCE.", 1.4f); }
                    if (s.t > 0.7f && ! s.fired)
                    {
                        s.fired = true; C.sq = 0.1f;
                        addBlock (bTape, s.rect, s.d > 0.0f ? s.d : 9.0f, s.c > 0.0f ? (int) s.c : 6, s.text.isEmpty() ? juce::String ("RESTRICTED") : s.text);
                        for (int k = 0; k < 8; ++k) emit ((float) s.rect.getCentreX(), (float) s.rect.getCentreY(), (rnd.nextFloat() - 0.5f) * 200.0f, -30.0f - rnd.nextFloat() * 100.0f, 0.5f, 4.0f, 0xffe6d82a, 1);
                    }
                    C.sq *= 0.85f;
                    if (s.t >= 1.5f) { C.sq = 0.0f; return true; }
                    return false;
                }

                case Step::Confiscate:                                                     // for a while, whatever you touch gets taken
                {
                    if (! s.started) { s.started = true; confiscateT = 12.0f; say2 ("YOU ARE BEING WATCHED.", 2.0f); }
                    if (s.t >= 1.6f) return true;
                    return false;
                }

                // ---------------------------------------------------------------- SKRIM's new move
                case Step::Dive:                                                           // from the top of the window onto the switches
                {
                    if (! s.started) { s.started = true; s.fx = C.x; s.fy = C.y; C.face = s.a > C.x ? 1 : -1; say2 ("STAGE DIVE!", 1.4f); }
                    if (s.t < 0.4f) { C.z = 6.0f * std::sin (s.t * 25.0f); C.rot = std::sin (s.t * 30.0f) * 0.1f; return false; }
                    const float u = juce::jmin (1.0f, (s.t - 0.4f) / 0.65f);
                    C.x = s.fx + (s.a - s.fx) * u; C.y = s.fy + (s.b - s.fy) * u * u;
                    C.z = 0.0f; C.rot = -u * 6.2831853f * (float) C.face;
                    if (u >= 1.0f)
                    {
                        C.rot = 0.0f; C.sq = 0.2f;
                        rings.push_back ({ C.x, C.y, 0.0f, 1 });
                        for (int k = 0; k < 14; ++k) emit (C.x + (rnd.nextFloat() - 0.5f) * 40.0f, C.y - 4.0f, (rnd.nextFloat() - 0.5f) * 260.0f, -40.0f - rnd.nextFloat() * 160.0f, 0.6f, 4.0f, k % 2 ? neonOf() : 0xfff1ece0, 1);
                        say2 ("SMASH!", 1.0f);
                        return true;
                    }
                    return false;
                }

                // ---------------------------------------------------------------- LUNA's new moves
                case Step::Gang:                                                           // she calls her gang
                {
                    if (! s.started) { s.started = true; say2 (line (kSummon), 1.6f); }
                    C.rot = -0.2f * (float) C.face * juce::jmin (1.0f, s.t / 0.3f);                 // a wheelie while she revs
                    C.ph += dt * 26.0f; C.walking = true;
                    if (s.t > 0.8f && ! s.fired) { s.fired = true; summonGang(); }
                    if (s.t >= 1.5f) { C.rot = 0.0f; return true; }
                    return false;
                }

                case Step::DriveBy:                                                        // straight through everything on one row
                {
                    const float dir = s.a > C.x ? 1.0f : -1.0f;
                    if (! s.started)
                    {
                        s.started = true; s.fx = dir;
                        driveList.clear();
                        if (findTargets)
                            for (const auto& t : findTargets())
                                if (t.param >= 0 && std::abs ((float) t.aim.y - (s.b - 28.0f)) < 50.0f && inUse.count (t.param) == 0 && mayTouch (t.param, getReal)) driveList.push_back (t);
                        say2 ("OUT OF MY WAY.", 1.4f);
                    }
                    C.face = dir > 0.0f ? 1 : -1;
                    C.x += dir * 560.0f * dt;
                    C.y += (s.b - C.y) * juce::jmin (1.0f, dt * 8.0f);
                    C.rot = -0.1f * (float) C.face; C.ph += dt * 28.0f; C.walking = true;
                    if (((int) (s.t * 60.0f)) % 2 == 0)
                        emit (C.x - (float) C.face * 26.0f, C.y - 3.0f, -(float) C.face * (60.0f + rnd.nextFloat() * 60.0f), -10.0f - rnd.nextFloat() * 20.0f, 0.7f, 7.0f, 0xffb4a58c, 0);
                    for (size_t i = 0; i < driveList.size();)
                    {
                        const auto t = driveList[i];
                        if (((float) t.aim.x - C.x) * dir <= 0.0f)
                        {
                            setInstant (t.param, t.kind == kToggle ? (getNorm (t.param) > 0.5f ? 0.0f : 1.0f) : farValue (t.param));
                            for (int k = 0; k < 6; ++k) emit ((float) t.aim.x, (float) t.aim.y, (rnd.nextFloat() - 0.5f) * 200.0f, -30.0f - rnd.nextFloat() * 120.0f, 0.5f, 4.0f, k % 2 ? neonOf() : 0xffb4a58c, 1);
                            driveList.erase (driveList.begin() + (long) i);
                        }
                        else ++i;
                    }
                    if ((C.x - s.a) * dir >= 0.0f) { C.rot = 0.0f; C.x = juce::jlimit (16.0f, (float) getWidth() - 16.0f, C.x); return true; }
                    return false;
                }

                case Step::SetMode:
                    mode = (Mode) juce::roundToInt (s.a);
                    if (mode == Off) { C.out = false; teeth = 0.0f; if (poster != nullptr) { poster->setShake (0.0f); poster->setHole (false); } }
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
                if (links.size() >= 60) break;
                if (t.param < 0 || inUse.count (t.param) != 0 || ! mayTouch (t.param, getReal)) continue;
                Link L;
                L.param = t.param; L.toggle = t.kind == kToggle; L.aim = t.aim; L.box = t.b; L.lastV = getNorm (t.param);
                L.base = getNorm (t.param);
                const float lo = t.param == AE_S ? 0.35f : 0.04f, hi = 0.96f;
                L.off = juce::jlimit (lo - L.base, hi - L.base, (rnd.nextFloat() - 0.5f) * 0.9f);
                L.amp = 0.12f + rnd.nextFloat() * 0.28f;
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
            if (poster != nullptr)                                            // the hole asks for him
            {
                const auto pal = poster->colours (theme);
                g.setColour (juce::Colour (pal.s).withAlpha (0.6f + 0.4f * pulse));
                const float dashes[] = { 9.0f, 7.0f };
                juce::Path box, dashed; box.addRectangle (stageRect.toFloat());
                juce::PathStrokeType (3.0f).createDashedStroke (dashed, box, dashes, 2);
                g.fillPath (dashed);
                return;
            }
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
            if (poster != nullptr)
                return poster->headBox (theme, { C.x, C.y - C.z }, C.size).expanded (70.0f * C.size, 50.0f * C.size).getSmallestIntegerContainer();
            const int s = (int) (kImg * C.size) + 24;
            return juce::Rectangle<int> ((int) C.x - s / 2, (int) (C.y - C.z) - s, s, s + 14);
        }

        void drawChar (juce::Graphics& g) const
        {
            if (poster != nullptr) { drawHead (g); return; }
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

            if (C.tint != 0)                                                          // another colour: one of the biker gang
            {
                g.setColour (juce::Colour (C.tint).withAlpha (0.38f));
                g.drawImageTransformed (im, tf, true);
            }
            if (C.hat != 0)
            {
                const float f = (float) C.face, sz = C.size, hx = x + f * 4.0f * sz, top = y - 45.0f * sz;
                const juce::Colour hc = C.tint != 0 ? juce::Colour (C.tint) : juce::Colour (0xffe62a2a);
                switch (C.hat)
                {
                    case 1: for (int k = -2; k <= 2; ++k) { g.setColour (k % 2 ? hc : juce::Colour (0xfff1ece0)); g.fillRect (hx + (float) k * 4.0f * sz - 2.0f, top - (8.0f - (float) std::abs (k) * 2.0f) * sz, 4.0f * sz, (8.0f - (float) std::abs (k) * 2.0f) * sz + 3.0f); } break;   // a mohawk
                    case 2: g.setColour (hc); g.fillRect (hx - 9.0f * sz, top + 5.0f * sz, 18.0f * sz, 4.0f * sz); g.fillRect (hx - 12.0f * sz * f - 2.0f, top + 7.0f * sz, 5.0f * sz, 8.0f * sz); break;           // a bandana
                    case 3: g.setColour (juce::Colour (0xff2a2a30)); g.fillRect (hx - 10.0f * sz, top - 4.0f * sz, 20.0f * sz, 9.0f * sz); g.setColour (hc); g.fillRect (hx - 10.0f * sz, top, 20.0f * sz, 2.0f * sz); break; // a helmet
                    default: g.setColour (juce::Colour (0xff8a8a92)); g.fillRect (hx - 8.0f * sz, top - 7.0f * sz, 3.0f * sz, 8.0f * sz); g.fillRect (hx + 5.0f * sz, top - 7.0f * sz, 3.0f * sz, 8.0f * sz); break;           // horns
                }
            }
            if (theme == 4 && confiscateT > 0.0f && ((int) (time * 3.0f)) % 2 == 0)  // AGENT: recording
            {
                g.setColour (juce::Colour (0xffe62a2a)); g.fillRect (x + 10.0f * C.size, y - 62.0f * C.size, 6.0f, 6.0f);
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

        // the new look: no legs, no arm; he is the head from the poster
        void drawHead (juce::Graphics& g) const
        {
            if (C.hidden || inLogoNow()) return;
            if (C.card) { drawCard (g); return; }
            if (theme == 5 && C.walking && ! held) drawTyres (g);
            Poster::HeadPose h;
            h.slot = poseSlot; h.theme = theme;
            h.chin = { C.x, C.y - C.z };
            h.size = C.size;
            h.stretchX = (1.0f + C.sq * 0.6f);
            h.stretchY = (1.0f - C.sq);
            h.rotation = C.rot;
            h.lookX = juce::jlimit (-1.0f, 1.0f, (focusOn ? (float) focusPt.x - C.x : (float) C.face * 60.0f) / 90.0f);
            h.mirrored = theme == 5 && C.face > 0;              // LUNA is seen from the side: she turns round
            h.split = C.tele;
            h.tint = C.tint != 0 ? C.tint : 0;
            if (focusOn && armA > 0.5f) h.bite = std::sin (time * 13.0f) > 0.0f ? 9.0f * C.size : 0.0f;      // he bites the knob
            poster->head (g, h);
            if (theme == 4 && confiscateT > 0.0f && ((int) (time * 3.0f)) % 2 == 0)
            {
                g.setColour (juce::Colour (poster->colours (theme).s)); g.fillRect (C.x + 44.0f * C.size, C.y - C.z - 140.0f * C.size, 6.0f, 6.0f);
            }
            if (C.prop != 0) drawProp (g, C.x + (float) C.face * 14.0f * C.size, C.y - C.z - 0.0f);
            if (theme == 5 && ! C.nocig)                                              // the cigarette: black, edged, a live end
            {
                const auto pal = poster->colours (theme);
                const auto tip = cigaretteTip();
                const float f = (float) C.face, len = 14.0f * C.size;
                juce::Rectangle<float> body (juce::jmin (tip.x - f * len, tip.x), tip.y - 2.0f, len, 4.5f);
                g.setColour (juce::Colour (0xff060607)); g.fillRect (body);
                g.setColour (juce::Colour (pal.p)); g.drawRect (body, 1.0f);
                g.setColour (juce::Colour (pal.s)); g.fillRect (f > 0.0f ? tip.x - 3.0f : tip.x, tip.y - 2.0f, 3.0f, 4.5f);
            }
        }

        // two tyre lines in the deep colour, behind the way she is riding
        void drawTyres (juce::Graphics& g) const
        {
            g.setColour (juce::Colour (poster->colours (theme).d));
            const float back = -(float) C.face;
            for (int i = 0; i < 2; ++i)
            {
                const float y = C.y - 4.0f - (float) i * 9.0f;
                juce::Path p;
                p.startNewSubPath (C.x + back * 20.0f * C.size, y);
                p.lineTo (C.x + back * (90.0f + (float) i * 14.0f) * C.size, y + 3.0f);
                g.strokePath (p, juce::PathStrokeType (3.0f));
            }
        }

        // how each of them gets about without legs
        void moveAsHead (int style, float lateral)
        {
            switch (theme)
            {
                case 0:                                                  // SKRIM hops, and squashes when he lands
                    C.rot *= 0.4f;
                    C.z = std::abs (std::sin (C.ph * 0.6f)) * 16.0f;
                    C.sq = C.z < 4.0f ? 0.14f * (1.0f - C.z / 4.0f) : 0.0f;
                    break;
                case 1: C.rot = std::sin (C.ph * 0.5f) * 0.105f; C.z = 0.0f; break;       // STATIC crawls, head swinging six degrees
                case 4: C.rot = 0.0f; C.z = 0.0f; C.sq = 0.0f; break;                      // AGENT glides, never tilting
                case 5: if (style == 2) C.rot = juce::jlimit (-0.244f, 0.244f, (float) C.face * 0.244f + lateral * 0.001f); break;     // LUNA leans into the ride
                default: break;
            }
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
            if (poster != nullptr)
            {
                const auto head = poster->headBox (theme, { C.x, C.y - C.z }, C.size);
                const int w = juce::roundToInt (poster->textWidth (bubble, 9.0f)) + 18, h = 21;
                return juce::Rectangle<int> ((int) C.x - w / 2, (int) head.getY() - h - 8, w, h).constrainedWithin (getLocalBounds().reduced (2));
            }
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
            if (poster != nullptr)
            {
                const auto pal = poster->colours (theme);
                const float x = juce::jlimit ((float) r.getX() + 8.0f, (float) r.getRight() - 16.0f, C.x);
                juce::Path tail; tail.addTriangle (x, (float) r.getBottom(), x + 9.0f, (float) r.getBottom(), x + 3.0f, (float) r.getBottom() + 7.0f);
                g.setColour (juce::Colour (0xff060607)); g.fillRect (r);
                g.setColour (juce::Colour (pal.p)); g.drawRect (r.toFloat(), 1.6f); g.fillPath (tail);
                poster->text (g, bubble, (float) r.getX() + 9.0f, (float) r.getY() + 15.0f, 9.0f, juce::Colour (pal.p));
                return;
            }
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
            if (poster != nullptr)                                            // flat drops of the signal colour, running
            {
                const auto pal = poster->colours (theme);
                for (const auto& sp : splats)
                {
                    const float thin = sp.age > 6.0f ? juce::jmax (0.0f, 1.0f - (sp.age - 6.0f) / 2.0f) : 1.0f;
                    g.setColour (juce::Colour (pal.s));
                    for (int k = 0; k < 7; ++k)
                    {
                        const float r = (3.0f + hash2 ((int) sp.seed, k + 20) * (k == 0 ? 11.0f : 5.0f)) * thin;
                        const float ox = k == 0 ? 0.0f : (hash2 ((int) sp.seed, k) - 0.5f) * 40.0f, oy = k == 0 ? 0.0f : (hash2 ((int) sp.seed, k + 9) - 0.5f) * 22.0f;
                        g.fillEllipse (sp.x + ox - r, sp.y + oy - r, 2.0f * r, 2.0f * r);
                    }
                    for (int k = 0; k < 3; ++k)
                    {
                        const float x = sp.x - 9.0f + (float) k * 9.0f, len = juce::jmin (6.0f + 22.0f * hash2 ((int) sp.seed, k + 50), 4.0f + sp.age * 6.0f);
                        g.fillRect (x, sp.y + 3.0f, 3.0f * thin, len);
                    }
                }
                return;
            }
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
            if (poster != nullptr)
            {
                g.setColour (juce::Colour (poster->colours (theme).s));
                for (const auto& gx : goos) g.fillEllipse (gx.x - 5.0f, gx.y - 5.0f, 10.0f, 10.0f);
                return;
            }
            for (const auto& gx : goos)
            {
                const int x = (int) gx.x / 2 * 2, y = (int) gx.y / 2 * 2;
                g.setColour (juce::Colour (0xff1f3a08)); g.fillRect (x - 5, y - 5, 10, 10);
                g.setColour (juce::Colour (0xffa6ff2e)); g.fillRect (x - 3, y - 3, 6, 6);
            }
        }

        void drawParts (juce::Graphics& g) const
        {
            if (poster != nullptr)                                            // smoke and steam: black puffs, edged; sparks: the signal colour
            {
                const auto pal = poster->colours (theme);
                for (const auto& p : parts)
                {
                    const float u = p.age / p.life;
                    if (p.kind == 1)
                    {
                        const float r = juce::jmax (1.0f, p.size * (1.0f - u));
                        g.setColour (juce::Colour (pal.s)); g.fillRect (p.x - r * 0.5f, p.y - r * 0.5f, r, r);
                        continue;
                    }
                    const float r = p.size * (0.5f + 0.9f * u);
                    g.setColour (juce::Colour (0xff060607).withAlpha (1.0f - u)); g.fillEllipse (p.x - r, p.y - r, 2.0f * r, 2.0f * r);
                    g.setColour (juce::Colour (pal.p).withAlpha (1.0f - u)); g.drawEllipse (p.x - r, p.y - r, 2.0f * r, 2.0f * r, 1.2f);
                }
                return;
            }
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
            if (poster != nullptr)                                            // a flat ring opening where he goes or comes
            {
                const auto pal = poster->colours (theme);
                for (const auto& r : rings)
                {
                    const float u = r.age / 0.5f, rad = 8.0f + u * 46.0f;
                    g.setColour (juce::Colour (r.kind == 0 ? pal.s : pal.p).withAlpha (juce::jmax (0.0f, 1.0f - u)));
                    g.drawEllipse (r.x - rad, r.y - rad * 0.28f - 2.0f, 2.0f * rad, rad * 0.56f, 2.0f);
                }
                return;
            }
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
                        if (poster != nullptr)
                        {
                            const auto pal = poster->colours (theme);
                            const float h = 18.0f, w = poster->textWidth (d.text, h), x0 = d.x - w * 0.5f, y0 = d.y - 8.0f;
                            const float prog = juce::jmin (1.0f, d.age / juce::jmax (0.1f, d.b));
                            g.saveState();
                            g.reduceClipRegion (juce::Rectangle<int> ((int) x0 - 6, (int) y0 - 8, (int) (w * prog) + 10, 90));
                            for (auto o : { juce::Point<float> (-2.5f, 0), juce::Point<float> (2.5f, 0), juce::Point<float> (0, -2.5f), juce::Point<float> (0, 2.5f) })
                                poster->text (g, d.text, x0 + o.x, y0 + h + o.y, h, juce::Colour (0xff060607).withAlpha (fadeOut));
                            poster->text (g, d.text, x0, y0 + h, h, juce::Colour (pal.s).withAlpha (fadeOut));
                            g.setColour (juce::Colour (pal.s).withAlpha (fadeOut));
                            for (int k = 0; k < 4; ++k)                               // paint runs down
                                g.fillRect (x0 + w * (0.1f + 0.25f * (float) k), y0 + h, 2.5f, juce::jlimit (0.0f, 6.0f + 18.0f * hash2 ((int) d.x, k), (d.age - 1.2f) * 9.0f));
                            g.restoreState();
                            break;
                        }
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
                        if (poster != nullptr)
                        {
                            const float rad = (20.0f + 3.0f * std::sin (d.age * 14.0f)) * juce::jmin (1.0f, d.age / 0.2f);
                            g.setColour (juce::Colour (poster->colours (theme).s));
                            g.fillEllipse (d.x - rad, d.y - rad, 2.0f * rad, 2.0f * rad);
                            for (int k = 0; k < 3; ++k) g.fillRect (d.x - rad * 0.6f + (float) k * rad * 0.5f, d.y + rad * 0.5f, 4.0f, rad * 0.6f + 6.0f * hash2 (k, 5));
                            break;
                        }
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
                        if (poster != nullptr)
                        {
                            g.setColour (juce::Colour (poster->colours (theme).s).withAlpha (0.9f * fadeOut));
                            g.fillEllipse (d.x - 7.0f, d.y - 2.0f, 14.0f, 5.0f);
                            break;
                        }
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
                        if (poster != nullptr)
                        {
                            Poster::HeadPose h;
                            h.slot = 7; h.theme = theme; h.chin = { d.x, d.y }; h.size = d.b; h.alpha = 0.4f * (1.0f - u);
                            poster->head (g, h);
                            break;
                        }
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

        // ---------------------------------------------------------------------------- drawing the things in your way
        void drawBlocks (juce::Graphics& g) const
        {
            const auto& th = Monsters::kThemes[(size_t) juce::jlimit (0, Monsters::kCount - 1, theme)];
            const juce::Colour neon (th.neon), accent (th.accent), ink (0xff0e0d10), paper (0xfff1ece0);
            const int W = getWidth(), H = getHeight(), tick = (int) (time * 12.0f);
            for (const auto& b : blocks)
            {
                const auto r = b.r;
                if (r.isEmpty()) continue;
                const float a = juce::jmin (1.0f, b.age / 0.15f) * juce::jlimit (0.0f, 1.0f, (b.life - b.age) / 0.5f);
                if (poster != nullptr && (b.kind == bGoo || b.kind == bPaint))        // flat drops and strokes of the signal colour
                {
                    const auto pal = poster->colours (theme);
                    const auto area = r.toFloat();
                    g.setColour (juce::Colour (pal.s).withAlpha (a));
                    if (b.kind == bGoo)
                    {
                        const int n = juce::jlimit (6, 60, r.getWidth() * r.getHeight() / 420);
                        for (int k = 0; k < n; ++k)
                        {
                            const float rad = 8.0f + 9.0f * hash2 (k, 71);
                            const float x = area.getX() + rad + hash2 (k, 72) * juce::jmax (1.0f, area.getWidth() - 2.0f * rad),
                                        y = area.getY() + rad + hash2 (k, 73) * juce::jmax (1.0f, area.getHeight() - 2.0f * rad);
                            g.fillEllipse (x - rad, y - rad, 2.0f * rad, 2.0f * rad);
                            if (k % 5 == 0) g.fillRect (x - 2.0f, y, 4.0f, rad + juce::jmin (26.0f, b.age * 9.0f));
                        }
                    }
                    else
                    {
                        for (int k = 0; k < 5; ++k)
                        {
                            juce::Path l;
                            const float y0 = area.getY() + area.getHeight() * (0.1f + 0.2f * (float) k);
                            l.startNewSubPath (area.getX() + 14.0f * hash2 (k, 81), y0 + 14.0f * (hash2 (k, 82) - 0.5f));
                            l.lineTo (area.getRight() - 14.0f * hash2 (k, 83), y0 + 22.0f * (hash2 (k, 84) - 0.5f));
                            g.strokePath (l, juce::PathStrokeType (7.0f + 5.0f * hash2 (k, 85), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                        }
                    }
                    if (b.text.isNotEmpty())
                    {
                        const float w = poster->textWidth (b.text, 11.0f) + 18.0f, cx = area.getCentreX(), cy = area.getCentreY();
                        const juce::Rectangle<float> box (cx - w * 0.5f, cy - 12.0f, w, 24.0f);
                        g.setColour (juce::Colour (0xff060607).withAlpha (a)); g.fillRect (box);
                        g.setColour (juce::Colour (pal.p).withAlpha (a)); g.drawRect (box, 1.6f);
                        poster->text (g, b.text, box.getX() + 9.0f, cy + 5.5f, 11.0f, juce::Colour (pal.s).withAlpha (a));
                    }
                    continue;
                }
                switch (b.kind)
                {
                    case bGoo:
                    {
                        const int cs = r.getWidth() * r.getHeight() > 30000 ? 10 : 6;
                        const juce::Colour dark (0xff1f3a08), lite (0xffa6ff2e), shine (0xfff0ffc0);
                        for (int y = r.getY(); y < r.getBottom(); y += cs)
                            for (int x = r.getX(); x < r.getRight(); x += cs)
                            {
                                const bool edge = x - r.getX() < cs || r.getRight() - x <= cs || y - r.getY() < cs || r.getBottom() - y <= cs;
                                if (edge && hash2 (x / cs, y / cs) < 0.35f) continue;
                                g.setColour (dark.withAlpha (a)); g.fillRect (x, y, cs, cs);
                                g.setColour ((hash2 (x / cs + 50, y / cs) < 0.08f ? shine : lite).withAlpha (a)); g.fillRect (x + 1, y + 1, cs - 2, cs - 2);
                            }
                        for (int k = 0; k < 4; ++k)                                       // drips
                        {
                            const int x = r.getX() + (int) ((float) r.getWidth() * ((float) k + 0.5f) / 4.0f) / 2 * 2;
                            const int len = 6 + (int) (10.0f * hash2 (k, 9)) + (int) (6.0f * std::sin (b.age * 3.0f + (float) k));
                            g.setColour (dark.withAlpha (a)); g.fillRect (x - 1, r.getBottom() - 2, 8, len + 2);
                            g.setColour (lite.withAlpha (a)); g.fillRect (x, r.getBottom() - 2, 6, len);
                        }
                        break;
                    }
                    case bTape:
                    {
                        if (poster != nullptr)                                 // black tape with a pale edge, crossed, the words in the signal colour
                        {
                            const auto pal = poster->colours (theme);
                            const auto area = r.toFloat().reduced (4.0f);
                            auto band = [&] (juce::Point<float> from, juce::Point<float> to, float width)
                            {
                                juce::Path l, stroked;
                                l.startNewSubPath (from); l.lineTo (to);
                                juce::PathStrokeType (width).createStrokedPath (stroked, l);
                                g.setColour (juce::Colour (0xff060607).withAlpha (a)); g.fillPath (stroked);
                                g.setColour (juce::Colour (pal.p).withAlpha (a)); g.strokePath (stroked, juce::PathStrokeType (1.6f));
                            };
                            band (area.getTopLeft(), area.getBottomRight(), 16.0f);
                            band (area.getBottomLeft(), area.getTopRight(), 16.0f);
                            if (b.text.isNotEmpty())
                            {
                                const float w = poster->textWidth (b.text, 9.0f) + 18.0f, cx = area.getCentreX(), cy = area.getCentreY();
                                const juce::Rectangle<float> box (cx - w * 0.5f, cy - 11.0f, w, 22.0f);
                                g.setColour (juce::Colour (0xff060607).withAlpha (a)); g.fillRect (box);
                                g.setColour (juce::Colour (pal.p).withAlpha (a)); g.drawRect (box, 1.6f);
                                poster->text (g, b.text, box.getX() + 9.0f, cy + 4.5f, 9.0f, juce::Colour (pal.s).withAlpha (a));
                            }
                            break;
                        }
                        const juce::Colour yel (0xffe6d82a);
                        g.setColour (ink.withAlpha (0.55f * a)); g.fillRect (r);
                        auto stripe = [&] (int x, int y, int w, int h, int k) { g.setColour ((k % 2 ? yel : ink).withAlpha (a)); g.fillRect (x, y, w, h); };
                        int k = 0;
                        for (int x = r.getX(); x < r.getRight(); x += 12, ++k) { stripe (x, r.getY(), juce::jmin (12, r.getRight() - x), 10, k); stripe (x, r.getBottom() - 10, juce::jmin (12, r.getRight() - x), 10, k + 1); }
                        for (int y = r.getY(); y < r.getBottom(); y += 12, ++k) { stripe (r.getX(), y, 10, juce::jmin (12, r.getBottom() - y), k); stripe (r.getRight() - 10, y, 10, juce::jmin (12, r.getBottom() - y), k + 1); }
                        const int n = juce::jmax (4, juce::jmax (r.getWidth(), r.getHeight()) / 10);       // the big X
                        for (int i = 0; i <= n; ++i)
                        {
                            const float f = (float) i / (float) n;
                            const int x1 = r.getX() + (int) (f * (float) r.getWidth()), y1 = r.getY() + (int) (f * (float) r.getHeight()), y2 = r.getBottom() - (int) (f * (float) r.getHeight());
                            g.setColour ((i % 2 ? yel : ink).withAlpha (0.9f * a));
                            g.fillRect (x1 - 5, y1 - 5, 10, 10); g.fillRect (x1 - 5, y2 - 5, 10, 10);
                        }
                        if (b.text.isNotEmpty())
                        {
                            const int w = Monsters::Font::width (b.text, 2) + 20, c = r.getCentreX(), m = r.getCentreY();
                            g.setColour (ink.withAlpha (a)); g.fillRect (c - w / 2, m - 14, w, 28);
                            g.setColour (yel.withAlpha (a)); g.drawRect (c - w / 2, m - 14, w, 28, 2);
                            Monsters::Font::draw (g, b.text, c - w / 2 + 10, m - 7, 2, yel.withAlpha (a));
                        }
                        break;
                    }
                    case bSnow:
                    {
                        const int cs = 10;
                        for (int y = r.getY(); y < r.getBottom(); y += cs)
                            for (int x = r.getX(); x < r.getRight(); x += cs)
                            {
                                const float h = hash2 (tick * 97 + x / cs, y / cs);
                                g.setColour ((h > 0.5f ? juce::Colours::white : juce::Colours::black).withAlpha ((0.55f + 0.4f * h) * a));
                                g.fillRect (x, y, juce::jmin (cs, r.getRight() - x), juce::jmin (cs, r.getBottom() - y));
                            }
                        g.setColour (neon.withAlpha (a)); g.drawRect (r, 3);
                        break;
                    }
                    case bPaint:
                    {
                        g.setColour (ink.withAlpha (0.3f * a)); g.fillRect (r);
                        for (int k = 0; k < 12; ++k)
                        {
                            const float x0 = (float) r.getX() + hash2 (k, 71) * (float) r.getWidth(), y0 = (float) r.getY() + hash2 (k, 72) * (float) r.getHeight();
                            const float x1 = (float) r.getX() + hash2 (k, 73) * (float) r.getWidth(), y1 = (float) r.getY() + hash2 (k, 74) * (float) r.getHeight();
                            const int n = juce::jmax (2, (int) (std::hypot (x1 - x0, y1 - y0) / 8.0f));
                            g.setColour ((k % 2 ? neon : accent).withAlpha (0.85f * a));
                            for (int i = 0; i <= n; ++i)
                                g.fillRect ((int) (x0 + (x1 - x0) * (float) i / (float) n) / 2 * 2 - 4, (int) (y0 + (y1 - y0) * (float) i / (float) n) / 2 * 2 - 4, 8, 8);
                        }
                        if (b.text.isNotEmpty())
                        {
                            const int w = Monsters::Font::width (b.text, 3) + 16, c = r.getCentreX(), m = r.getCentreY();
                            g.setColour (ink.withAlpha (0.9f * a)); g.fillRect (c - w / 2, m - 16, w, 32);
                            Monsters::Font::draw (g, b.text, c - w / 2 + 8, m - 10, 3, neon.withAlpha (a));
                        }
                        break;
                    }
                    case bFlood:
                    {
                        const juce::Colour dark (0xff1f3a08), lite (0xff8fd43a), shine (0xffd8ff90);
                        const int top = r.getY();
                        for (int x = 0; x < W; x += 8)
                        {
                            const int wave = (int) (6.0f * std::sin ((float) x * 0.05f + time * 3.0f) + 4.0f * std::sin ((float) x * 0.13f - time * 2.0f));
                            const int y = top + wave;
                            g.setColour (dark.withAlpha (0.92f)); g.fillRect (x, y - 4, 8, 6);
                            g.setColour (lite.withAlpha (0.92f)); g.fillRect (x, y, 8, H - y);
                        }
                        const int span = juce::jmax (1, H - top);
                        for (int k = 0; k < 14; ++k)                                       // bubbles
                        {
                            const float f = std::fmod (time * 0.25f + hash2 (k, 3), 1.0f);
                            g.setColour (shine.withAlpha (0.8f));
                            g.fillRect ((int) (hash2 (k, 4) * (float) W) / 2 * 2, H - (int) (f * (float) span), 6, 6);
                        }
                        break;
                    }
                    case bBlack:                                                           // the TV is switched off, and on again
                    {
                        const float u = b.age, off = 0.35f, dot = 0.6f, on = b.life - 0.5f;
                        g.setColour (ink);
                        if (u < off)
                        {
                            const int h = (int) ((float) H * (1.0f - u / off)) + 4;
                            g.fillRect (0, 0, W, (H - h) / 2); g.fillRect (0, (H + h) / 2, W, (H - h) / 2 + 1);
                            g.setColour (juce::Colours::white.withAlpha (0.55f)); g.fillRect (0, (H - h) / 2, W, h);
                        }
                        else if (u < on)
                        {
                            g.fillRect (0, 0, W, H);
                            if (u < dot)
                            {
                                const int w = (int) ((float) W * (1.0f - (u - off) / (dot - off))) + 6;
                                g.setColour (juce::Colours::white); g.fillRect ((W - w) / 2, H / 2 - 2, w, 4);
                            }
                            else if (u < dot + 0.5f) { g.setColour (juce::Colours::white.withAlpha (1.0f - (u - dot) / 0.5f)); g.fillRect (W / 2 - 3, H / 2 - 3, 6, 6); }
                        }
                        else
                        {
                            const int h = (int) ((float) H * (u - on) / 0.5f) + 4;
                            g.fillRect (0, 0, W, (H - h) / 2); g.fillRect (0, (H + h) / 2, W, (H - h) / 2 + 1);
                            g.setColour (juce::Colours::white.withAlpha (0.6f)); g.fillRect (0, (H - h) / 2, W, h);
                        }
                        break;
                    }
                    default: break;
                }
            }
        }

        void drawBlobs (juce::Graphics& g) const
        {
            if (poster != nullptr)
            {
                const auto pal = poster->colours (theme);
                for (const auto& b : blobs)
                {
                    const float x = b.x + (b.state == 1 ? std::sin (b.sit * 30.0f) * 1.5f : 0.0f), y = b.y - b.z;
                    juce::Path body;
                    body.startNewSubPath (x - 15.0f, y);
                    body.quadraticTo (x - 16.0f, y - 25.0f, x, y - 25.0f);
                    body.quadraticTo (x + 16.0f, y - 25.0f, x + 15.0f, y);
                    body.closeSubPath();
                    g.setColour (juce::Colour (0xff060607)); g.fillPath (body);
                    g.setColour (juce::Colour (pal.p)); g.strokePath (body, juce::PathStrokeType (1.6f));
                    const float px = b.tx > b.x ? 1.5f : -1.5f;
                    g.setColour (juce::Colour (pal.s));
                    g.fillEllipse (x - 8.0f + px, y - 16.0f, 5.0f, 5.0f); g.fillEllipse (x + 3.0f + px, y - 16.0f, 5.0f, 5.0f);
                }
                return;
            }
            const juce::Colour dark (0xff1f3a08), lite (0xffa6ff2e), shine (0xfff0ffc0);
            for (const auto& b : blobs)
            {
                const int x = (int) (b.x + (b.state == 1 ? std::sin (b.sit * 30.0f) * 1.5f : 0.0f)) / 2 * 2, y = (int) (b.y - b.z) / 2 * 2;
                g.setColour (juce::Colours::black.withAlpha (0.25f)); g.fillRect (x - 12, (int) b.y - 1, 24, 4);
                g.setColour (dark); g.fillRect (x - 14, y - 20, 28, 20); g.fillRect (x - 12, y - 22, 24, 24);
                g.setColour (lite); g.fillRect (x - 12, y - 18, 24, 16); g.fillRect (x - 10, y - 20, 20, 20);
                g.setColour (shine); g.fillRect (x - 8, y - 17, 4, 3);
                g.setColour (juce::Colours::white); g.fillRect (x - 8, y - 14, 6, 6); g.fillRect (x + 2, y - 14, 6, 6);
                const int px = b.tx > b.x ? 1 : 0;
                g.setColour (dark); g.fillRect (x - 6 + px * 2, y - 12, 3, 3); g.fillRect (x + 4 + px * 2, y - 12, 3, 3);
                g.fillRect (x - 9, y - 17, 8, 2); g.fillRect (x + 1, y - 17, 8, 2);                    // angry brows
                g.fillRect (x - 5, y - 5, 10, 3);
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
            if (poster != nullptr)
            {
                const auto pal = poster->colours (theme);
                g.setColour (juce::Colour (pal.s));
                g.drawEllipse ((float) focusPt.x - 28.0f, (float) focusPt.y - 28.0f, 56.0f, 56.0f, 2.0f);
                if (textOf)
                {
                    const auto t = textOf (focusParam, focusValue);
                    const int w = juce::roundToInt (poster->textWidth (t, 9.0f)) + 18;
                    const auto r = juce::Rectangle<int> (focusPt.x - w / 2, focusPt.y - 54, w, 21).constrainedWithin (getLocalBounds().reduced (4));
                    g.setColour (juce::Colour (0xff060607)); g.fillRect (r);
                    g.setColour (juce::Colour (pal.p)); g.drawRect (r.toFloat(), 1.6f);
                    poster->text (g, t, (float) r.getX() + 9.0f, (float) r.getY() + 15.0f, 9.0f, juce::Colour (pal.p));
                }
                return;
            }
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
            for (const auto& b : blocks) now = now.getUnion (b.kind == bBlack ? getLocalBounds() : b.r.expanded (14, 40));
            for (const auto& b : blobs) now = now.getUnion (juce::Rectangle<int> ((int) b.x - 30, (int) b.y - 50, 60, 70));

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

        Poster* poster = nullptr;
        int poseSlot = 0;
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
        std::vector<Block> blocks;
        std::vector<Blob> blobs;
        std::vector<Target> swarmTargets, driveList;
        bool wiping = false;
        float wipeAcc = 0.0f, confiscateT = 0.0f, lastBig = -100.0f;
        juce::Point<int> lastWipe;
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
