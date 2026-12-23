#pragma once
#include "Monsters.h"
#include "AcidLine.h"

namespace Monsters
{
    // ------------------------------------------------------------------------------------------ the stage
    // The chosen character's room. The pattern runs through it as one line (AcidLine.h). While nothing plays the character
    // stands in front, large: it wanders about with its own way of walking and plays its idle gag. When the music starts
    // it jumps up onto the line and travels along it: it lands on every note as it sounds, skids down the slides, stamps
    // on accents (heavier and bigger through a run of them, like the 303's own accent) and takes it easy on the rests.
    class MonsterStage : public juce::Component
    {
    public:
        std::function<void()> onClick;

        MonsterStage() { setTheme (0); setMouseCursor (juce::MouseCursor::PointingHandCursor); }

        void setTheme (int i)
        {
            theme = juce::jlimit (0, kCount - 1, i);
            open = false; pose = false;
            rot = 0.0f; walkRot = 0.0f;
            hitCount = 0;
            hitAge = 9.0f;
            up = 0.0f; weight = 0.0f; line.clear(); dust.clear(); backKey = -1;
            walking = false; riding = false; drawnRiding = false; idleTimer = 1.0f; gagT = -1.0f; nextGag = 1.5f;
            particles.clear(); puffs.clear();
            rebuild();
            repaint();
        }

        // called about 30 times a second from the editor
        void update (float peak, unsigned notes, float hostBpm, const Acid::Groove& gr)
        {
            constexpr float dt = 1.0f / 30.0f;
            time += dt;
            hitAge += dt;
            ++frame;
            bpm = hostBpm;
            const float w = (float) getWidth();
            if (x <= 0.0f) x = w * 0.5f;

            // ---- the sound
            bool hit = false;
            float strength = 0.75f;
            if (! started) { lastNotes = notes; started = true; }
            if (notes != lastNotes) { lastNotes = notes; hit = true; }
            if (peak > 0.03f && peak > prevPeak * 1.45f + 0.015f && hitAge > 0.09f)
            {
                hit = true;
                strength = juce::jlimit (0.45f, 1.0f, peak * 4.0f);
            }
            prevPeak = peak;
            lvl = juce::jmax (juce::jlimit (0.0f, 1.0f, peak * 3.5f), lvl * 0.82f);
            shakeE = juce::jmax (std::exp (-hitAge * 14.0f) * hitStr, lvl * 0.35f);

            bool redraw = false;
            if (hit)
            {
                hitAge = 0.0f;
                hitStr = strength;
                ++hitCount;
                spawnParticle();
                if (theme == 1) { seed = (unsigned) hitCount * 977u + 3u; redraw = true; }
            }

            updateLine (gr, dt);

            // ---- walking about, and standing still (in front, while nothing plays)
            const float minX = 64.0f, maxX = juce::jmax (minX + 1.0f, w - 64.0f);
            if (up > 0.0f)
            {
                walking = false; gagT = -1.0f; idleTimer = juce::jmax (idleTimer, 0.8f);
                riding = theme == 5;
            }
            else if (walking)
            {
                static const float speeds[kCount] { 40.0f, 36.0f, 22.0f, 34.0f, 30.0f, 26.0f, 24.0f, 20.0f, 30.0f };   // pixels per second
                float step = speeds[theme] * dt;
                if (riding) step = 95.0f * dt;                                                   // LUNA on her bike
                if (theme == 1) step = (frame % 3 == 0) ? step * 3.0f : 0.0f;                     // STATIC moves in glitchy bursts
                const float d = targetX - x;
                if (std::abs (d) <= step)
                {
                    x = targetX;
                    walking = false;
                    riding = false;
                    idleTimer = 1.5f + rnd.nextFloat() * 3.0f;
                }
                else
                {
                    const float mv = d > 0.0f ? step : -step;
                    x += mv;
                    walkDist += std::abs (mv);
                    facing = d > 0.0f ? 1 : -1;
                }
                walkPhase += dt * (theme == 0 ? 18.0f : 11.0f);
                gagT = -1.0f;
            }
            else
            {
                idleTimer -= dt;
                if (idleTimer <= 0.0f)
                {
                    targetX = minX + rnd.nextFloat() * (maxX - minX);
                    if (std::abs (targetX - x) < 50.0f)
                        targetX = juce::jlimit (minX, maxX, x + (rnd.nextBool() ? -90.0f : 90.0f));
                    walking = true;
                    riding = theme == 5 && rnd.nextFloat() < 0.45f;                           // sometimes she rides instead of walking
                }
                nextGag -= dt;
                if (gagT < 0.0f && nextGag <= 0.0f) { gagT = 0.0f; nextGag = 2.0f + rnd.nextFloat() * 3.0f; }
            }

            // ---- the idle gag, and the sprite's second picture for it
            bool wantPose = false, wantOpen = hitAge < 0.14f && theme == 2;
            if (gagT >= 0.0f)
            {
                gagT += dt;
                if (gagT > gagLen (theme)) gagT = -1.0f;
                else
                {
                    const bool flicker = theme == 0 || theme == 3 || theme == 5 || theme >= kFirstGiant;
                    if (flicker) wantPose = ((int) (gagT * 8.0f) % 2) == 0;                                   // blink, blink (or flap, wiggle, sweep)
                    else wantPose = true;                                                                       // glance, channel flip
                    if (theme == 2) wantOpen = true;                                                            // yawn
                }
            }
            if (theme == 3 && hitAge < 0.15f) wantPose = true;                                                // the visor flips on a hit
            if (up > 0.0f && theme != 1 && theme != 2)                                                       // on the line: a pose on the accents
                wantPose = theme >= kFirstGiant ? ((int) (time * 6.0f)) % 2 == 0 : (weight > 0.5f && hitAge < 0.12f);
            if (riding && up <= 0.0f) wantPose = ((int) (walkDist * 0.2f)) % 2 == 0;
            if (riding && up > 0.0f) wantPose = (frame / 2) % 2 == 0;                                       // the wheels turn over
            if (wantPose != pose) { pose = wantPose; redraw = true; }
            if (wantOpen != open) { open = wantOpen; redraw = true; }
            if (theme == 1 && lvl > 0.06f && (frame % 2) == 0 && ! pose)      // the screen keeps crackling while it plays
            {
                seed = seed * 1664525u + 1013904223u;
                redraw = true;
            }
            if (riding != drawnRiding) { drawnRiding = riding; redraw = true; }
            {                                                                   // the eyes glow with the level and flare on a hit
                const int gs = (int) std::lround (juce::jlimit (0.0f, 1.0f, juce::jmax (lvl, std::exp (-hitAge * 9.0f) * hitStr)) * 4.0f);
                if (gs != glowStep) { glowStep = gs; redraw = true; }
            }
            if (up > 0.0f != drawnUp) { drawnUp = up > 0.0f; redraw = true; }
            if (riding && up <= 0.0f && frame % 4 == 0)                           // exhaust puffs
                puffs.push_back ({ x - (float) facing * 40.0f, (float) getHeight() - 22.0f, 1.0f });
            for (auto& pf : puffs) { pf.x -= (float) facing * 1.0f; pf.y -= 1.0f; pf.life -= 0.06f; }
            puffs.erase (std::remove_if (puffs.begin(), puffs.end(), [] (const Particle& pf) { return pf.life <= 0.0f; }), puffs.end());
            if (redraw) rebuild();

            // the level meter: bars quantised in steps, each with its own random height
            for (size_t i = 0; i < bars.size(); ++i)
            {
                const float target = lvl * (0.35f + 0.65f * std::abs (std::sin ((float) i * 0.45f))) * rnd.nextFloat();
                bars[i] = std::round (target * 100.0f / 6.0f) * 6.0f / 100.0f;
            }

            for (auto& d : dust) { d.x += d.vx * dt; d.y += d.vy * dt; d.vy += 420.0f * dt; d.life -= dt; }
            dust.erase (std::remove_if (dust.begin(), dust.end(), [] (const Bit& d) { return d.life <= 0.0f; }), dust.end());
            for (auto& p : particles) { p.y -= 2.0f; p.life -= 0.05f; }
            particles.erase (std::remove_if (particles.begin(), particles.end(), [] (const Particle& p) { return p.life <= 0.0f; }), particles.end());

            repaint();
        }

        // 0..1: how hard the sound is hitting right now (the editor shakes its panels with it)
        float getShake() const { return shakeE; }

        // ASSISTANT: the character has left the stage (the room stays), and it comes back to where it climbed in
        void setAway (bool a) { away = a; repaint(); }
        void placeMonster (float atX, int face) { x = atX; targetX = atX; facing = face >= 0 ? 1 : -1; walking = false; riding = false; idleTimer = 2.0f; up = 0.0f; }
        float getMonsterX() const { return up > 0.5f ? juce::jlimit (30.0f, (float) getWidth() - 30.0f, hero.x) : x; }
        int getMonsterFacing() const { return facing; }

        // for the giants swimming behind the window: the output level (0..1) and how hard the latest hit was (0..1, dying away)
        float getLevel() const { return lvl; }
        float getHit() const { return std::exp (-hitAge * 6.0f) * hitStr; }

        void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }

        static constexpr int kPlinth = 18;                                      // the front edge of the stage, with the name on it

        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds();
            const int w = b.getWidth(), h = b.getHeight();
            const int floorH = kPlinth;
            const auto& th = kThemes[(size_t) theme];
            const juce::Colour paper (th.ink), accent (th.accent), neon (th.neon);                    // `paper` is the theme's ink
            const juce::Colour stageBg = th.light ? juce::Colour (th.bg).interpolatedWith (juce::Colours::white, 0.5f) : juce::Colour (0xff050506);

            g.fillAll (stageBg);
            drawBack (g, w, h, stageBg);

            // level meter: behind everything that lives here
            {
                const float mx0 = 14.0f, mx1 = (float) w - 14.0f, base = (float) (h - floorH - 2), maxH = 80.0f;
                const float bw = (mx1 - mx0) / (float) bars.size();
                g.setColour (stageBg.interpolatedWith (accent, th.light ? 0.26f : 0.36f));
                for (size_t i = 0; i < bars.size(); ++i)
                {
                    const float bh = juce::jmax (2.0f, bars[i] * maxH);
                    g.fillRect (mx0 + (float) i * bw, base - bh, juce::jmax (1.0f, bw - 2.0f), bh);
                }
            }

            drawRoom (g, w, h, floorH, paper, accent, neon);

            // the acid line
            line.draw (g, shape, groove, theme, time, lvl, ! groove.active());

            // the front edge: hazard stripes, and the name on a plate that nothing can stand in front of
            {
                g.setColour (stageBg);
                g.fillRect (0, h - floorH, w, floorH);
                g.setColour (paper.withAlpha (0.9f));
                for (int fx = -h; fx < w; fx += 24)
                {
                    juce::Path p;
                    p.addQuadrilateral ((float) fx, (float) h, (float) fx + 12.0f, (float) h, (float) fx + 12.0f + (float) floorH, (float) (h - floorH), (float) fx + (float) floorH, (float) (h - floorH));
                    g.fillPath (p);
                }
                g.setColour (paper);
                g.fillRect (0, h - floorH - 2, w, 2);
                const int nw = Font::width (th.name, 2) + 24;
                const juce::Rectangle<int> plate (w / 2 - nw / 2, h - floorH - 2, nw, floorH + 2);
                g.setColour (paper); g.fillRect (plate.expanded (2, 0));
                g.setColour (stageBg); g.fillRect (plate.reduced (0, 2));
                Font::draw (g, th.name, plate.getX() + 12, plate.getY() + 3, 2, th.light ? accent : neon);
            }

            // exhaust puffs
            for (const auto& pf : puffs)
            {
                g.setColour (paper.withAlpha (0.5f * pf.life));
                const int sz = 2 + (int) ((1.0f - pf.life) * 5.0f);
                g.fillRect ((int) pf.x, (int) pf.y, sz, sz);
            }

            for (const auto& d : dust)
            {
                g.setColour (juce::Colour (d.col).withAlpha (juce::jlimit (0.0f, 1.0f, d.life * 4.0f)));
                g.fillRect (((int) d.x / 2) * 2, ((int) d.y / 2) * 2, d.size, d.size);
            }

            if (img.isValid() && ! away && up > 0.0f)
                drawOnLine (g, w, h, floorH);
            else if (img.isValid() && ! away)
            {
                const float s = hitStr;
                float p = std::exp (-hitAge * 9.0f);
                p = std::floor (p * 4.0f) / 4.0f;                                      // stepped, like a sprite animation
                const float sway = std::floor (juce::jmin (2.0f, lvl * 3.0f) * std::sin (time * 9.0f) + 0.5f);
                const float lift = 5.0f + 7.0f * s;
                const float hop = std::floor (std::abs (std::sin (walkPhase)) * 3.0f + 0.5f) / 3.0f;     // 0..1 in three steps
                const float tilt = std::sin (walkPhase);
                const bool gag = gagT >= 0.0f;

                float dx = 0, dy = sway, rotation = 0, sx = 1, sy = 1, shear = 0;

                // dancing: what each one does when it is hit
                switch (theme)
                {
                    case 0:  dy -= lift * p; rotation = (hitCount % 2 ? 0.19f : -0.19f) * p; sx = 1.0f + 0.05f * s * p; sy = 1.0f - 0.04f * s * p; break;
                    case 1:  dx = std::floor ((rnd.nextFloat() * 2.0f - 1.0f) * 7.0f * p); dy -= 3.0f * p + 3.0f * s * p; shear = (rnd.nextFloat() * 2.0f - 1.0f) * 0.15f * p; break;
                    case 2:  dy -= 2.0f * p; sx = 1.0f - 0.08f * p; sy = 1.0f + 0.14f * p; break;
                    case 3:  dy -= (3.0f + 5.0f * s) * p; break;                                                          // the tiger hops, the lights flip
                    case 4:  rotation = (hitCount % 2 ? 0.08f : -0.08f) * p; dy -= 3.0f * s * p; break;                   // the agent nods along, cool
                    case 5:  if (riding) { dy -= 1.0f * p; sx = 1.0f - 0.04f * p; }                                       // revs the engine
                             else { dy -= (3.0f + 4.0f * s) * p; rotation = (hitCount % 2 ? 0.07f : -0.07f) * p; }       // headbangs
                             break;
                    default: dy -= (4.0f + 5.0f * s) * p; sy = 1.0f - 0.10f * p; sx = 1.0f + 0.06f * p; break;            // the giants squash and bounce
                }

                // walking: a gait of its own
                if (walking)
                    switch (theme)
                    {
                        case 0:  dy -= 4.0f * hop; rotation += 0.05f * tilt; break;                               // scurries
                        case 1:  dx += std::floor ((rnd.nextFloat() - 0.5f) * 4.0f); shear += (rnd.nextFloat() - 0.5f) * 0.12f; break;   // glitches along
                        case 2:  rotation += 0.10f * tilt; sy *= 1.0f - 0.06f * (1.0f - hop); dy -= 2.0f * hop; break;   // waddles
                        case 3:  dy -= 3.0f * hop; break;                                                         // little hops
                        case 4:  rotation += 0.03f * tilt; dy -= hop; break;                                      // struts
                        case 5:  if (riding) { dy -= (float) (frame % 2); rotation += 0.05f * (float) facing; }   // vroom: leaning into it
                                 else        { rotation += 0.04f * tilt; dy -= 2.0f * hop; }                      // a swagger
                                 break;
                        default: dy -= 5.0f * hop; rotation += 0.04f * tilt; break;                               // swims along, bobbing
                    }
                else if (gag)                                                                                      // its idle gag
                {
                    const float k = gagT / gagLen (theme);
                    switch (theme)
                    {
                        case 0:  rotation += 0.12f * std::sin (gagT * 50.0f); break;                              // a head shake and a blink
                        case 1:  dx += std::floor ((rnd.nextFloat() * 2.0f - 1.0f) * 4.0f); break;                // flipping channels
                        case 2:  sy *= 1.0f + 0.12f * std::sin (juce::jmin (1.0f, k) * juce::MathConstants<float>::pi); break;   // a big yawn
                        case 3:  dy -= 2.0f * std::abs (std::sin (gagT * 12.0f)); break;                          // flaps
                        case 4:  rotation += 0.05f * std::sin (gagT * 8.0f); break;                               // pushes its shades up
                        case 5:  rotation += 0.06f * std::sin (gagT * 14.0f); break;                              // a wink and a headbang
                        default: dy -= 3.0f * std::abs (std::sin (gagT * 9.0f)); sy *= 1.0f + 0.05f * std::sin (gagT * 18.0f); break;   // ripples and wriggles
                    }
                }

                const float iw = (float) img.getWidth();
                const float pvx = iw * 0.5f;
                const float pvy = (float) kPad + 28.0f * 3.0f;                                                    // the feet
                const float imgX = x - iw * 0.5f;
                const float imgY = (float) (h - floorH) - ((float) kPad + 28.0f * 3.0f) + 2.0f;

                auto tf = juce::AffineTransform::translation (-pvx, -pvy)
                              .scaled (sx * (float) facing, sy)
                              .sheared (shear, 0.0f)
                              .rotated (rotation)
                              .translated (pvx + imgX + dx, pvy + imgY + dy);
                g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
                g.drawImageTransformed (img, tf, false);
            }

            // little stars thrown off by each hit
            for (const auto& pt : particles)
            {
                g.setColour (accent.withAlpha (juce::jlimit (0.0f, 1.0f, pt.life)));
                Font::fill (g, Font::bitmap ("*"), (int) pt.x, (int) pt.y, 2);
            }

            // the neon corners, with a soft halo
            {
                const float len = 12.0f, in = 5.0f, top = in, bot = (float) (h - floorH - 2) - in;
                // an L-shaped corner: one horizontal and one vertical arm, drawn twice (soft halo, then solid)
                auto lshape = [&] (float cx, float cy, bool right, bool below)
                {
                    for (int pass = 0; pass < 2; ++pass)
                    {
                        g.setColour (pass == 0 ? neon.withAlpha (0.25f) : neon);
                        const float t = pass == 0 ? 6.0f : 3.0f, o = (6.0f - t) * 0.5f;
                        const float hx = right ? cx - len : cx, vy = below ? cy - len : cy;
                        g.fillRect (hx - o, (below ? cy - t : cy) - o, len + 2 * o, t);               // the horizontal arm
                        g.fillRect ((right ? cx - t : cx) - o, vy - o, t, len + 2 * o);               // the vertical arm
                    }
                };
                lshape (in, top, false, false);
                lshape ((float) w - in, top, true, false);
                lshape (in, bot, false, true);
                lshape ((float) w - in, bot, true, true);
            }

            if (bpm > 1.0f)
            {
                g.setColour (paper.withAlpha (0.7f));
                g.setFont (TE::mono (10.0f, true));
                g.drawText (juce::String (juce::roundToInt (bpm)) + " BPM", juce::Rectangle<int> (w - 110, 8, 88, 14), juce::Justification::centredRight, false);
            }
            if (groove.bars > 1 && groove.seqOn)                                                   // which bar of the loop this is
                for (int i = 0; i < groove.bars; ++i)
                {
                    g.setColour (i == groove.bar ? neon : paper.withAlpha (0.35f));
                    g.fillRect (24 + i * 9, 11, 7, 5);
                }

            g.setColour (paper);
            g.drawRect (b, 2);
        }

    private:
        struct Particle { float x, y, life; };
        struct Bit { float x, y, vx, vy, life; int size; juce::uint32 col; };
        struct Hero { float x = 0, y = 0, rot = 0, sx = 1, sy = 1, shear = 0; bool skid = false, sitting = false; };

        void spray (float px, float py, int n, float force, juce::uint32 c1, juce::uint32 c2)
        {
            for (int i = 0; i < n && dust.size() < 90; ++i)
                dust.push_back ({ px + (rnd.nextFloat() - 0.5f) * 14.0f, py, (rnd.nextFloat() - 0.5f) * force, -rnd.nextFloat() * force * 0.8f, 0.25f + rnd.nextFloat() * 0.3f, rnd.nextInt (3) == 0 ? 4 : 2, rnd.nextInt (3) == 0 ? c2 : c1 });
        }

        // ---- the line, and where on it the character is
        void updateLine (const Acid::Groove& gr, float dt)
        {
            groove = gr;
            const auto& th = kThemes[(size_t) theme];
            line.update (groove, dt);
            const float target = groove.active() ? 1.0f : 0.0f;
            up = target > up ? juce::jmin (1.0f, up + dt * 5.0f) : juce::jmax (0.0f, up - dt * 2.5f);

            // how heavy it has become: each accent of a run adds to the one before, and it takes a moment to wear off
            if (groove.struck) weight = groove.accent ? juce::jmin (1.0f, 0.30f + 0.24f * (float) groove.run) : weight * 0.45f;
            else weight = juce::jmax (0.0f, weight - dt * 1.2f);

            const float h = (float) getHeight();
            shape.floor = h - (float) kPlinth - 8.0f;
            shape.bottom = shape.floor - 10.0f;
            shape.top = shape.floor - 48.0f;
            static const float ends[kCount][2] { { 34.0f, 20.0f }, { 20.0f, 10.0f }, { 8.0f, 6.0f }, { 24.0f, 30.0f }, { 10.0f, 38.0f }, { 0.0f, 0.0f }, { 28.0f, 28.0f }, { 4.0f, 18.0f }, { 28.0f, 40.0f } };
            shape.build (groove, getWidth(), shape.floor - ends[theme][0], shape.floor - ends[theme][1], groove.keys ? groove.slideIn : 0.0f);
            if (up <= 0.0f) { hero.x = x; return; }

            place();
            if (groove.struck && up > 0.9f)
            {
                const float fx = hero.x, fy = shape.at (juce::jlimit (0.0f, (float) getWidth() - 1.0f, hero.x));
                if (groove.accent) spray (fx, fy, 6 + 4 * juce::jmin (4, groove.run), 90.0f + 60.0f * weight, theme == 5 ? 0xffff7a2eu : th.neon, th.ink);
                else spray (fx, fy, 2, 60.0f, th.accent, th.ink);
            }
            if (hero.skid && frame % 2 == 0) spray (hero.x - 10.0f, hero.y, 2, 70.0f, theme == 5 ? 0xffb8b8c8u : th.neon, th.accent);
        }

        void place()
        {
            const float f = groove.frac;
            Hero o;
            if (groove.keys)                                                    // your own notes: it hops from the last one to the new one
            {
                const int i = Acid::Groove::kSlots - 1;
                const float k = 1.0f - groove.slideIn, a = shape.levelAt (i - 1), b2 = shape.levelAt (i);
                o.x = shape.stepX (i) - groove.slideIn * 0.0f;
                o.y = a + (b2 - a) * k - std::sin (k * juce::MathConstants<float>::pi) * 12.0f;
                if (a >= shape.floor) o.y = b2 - (1.0f - k) * 14.0f;
                hero = o;
                return;
            }
            const int i = juce::jmax (0, groove.step);
            const auto& c = groove.cell (i);
            const auto& n = groove.cell (i + 1);
            const float x0 = shape.stepX (i), x1 = x0 + shape.dx, y0 = shape.levelAt (i), y1 = shape.levelAt (i + 1);
            const bool glide = c.gate && (c.slide || (n.gate && n.tie)) && n.gate;

            if (theme == 5)                                                     // LUNA rides: never stops, leans into the road, lifts the front wheel on accents
            {
                o.x = x0 + shape.dx * f;
                const float ya = shape.at (juce::jmax (0.0f, o.x - 9.0f)), yb = shape.at (juce::jmin ((float) getWidth() - 1.0f, o.x + 9.0f));
                o.y = (ya + yb) * 0.5f;
                o.rot = juce::jlimit (-0.55f, 0.55f, std::atan2 (yb - ya, 18.0f));
                if (! n.gate && c.gate && f > 0.4f) { o.y -= std::sin ((f - 0.4f) / 0.6f * juce::MathConstants<float>::pi) * 8.0f; o.rot *= 0.4f; }   // off the end of the road
                if (c.gate && c.accent) o.rot -= 0.42f * (1.0f - f) * (0.6f + weight);
                o.y -= (float) (frame % 2);
                o.skid = c.gate && c.slide;
            }
            else if (glide)                                                     // down (or up) the slide on its heels
            {
                o.x = x0 + shape.dx * f;
                o.y = shape.at (juce::jlimit (0.0f, (float) getWidth() - 1.0f, o.x));
                o.skid = c.slide;
                o.rot = c.slide ? (theme == 4 ? f * juce::MathConstants<float>::twoPi : -0.26f + juce::jlimit (-0.2f, 0.3f, (y1 - y0) * 0.012f)) : 0.0f;       // (AGENT rolls)
                if (theme == 4 && c.slide) o.y -= std::sin (f * juce::MathConstants<float>::pi) * 6.0f;
            }
            else
            {
                const float dwell = c.gate ? 0.34f : 0.55f, k = juce::jlimit (0.0f, 1.0f, (f - dwell) / (1.0f - dwell));
                const float arc = std::sin (k * juce::MathConstants<float>::pi);
                if (theme == 1) { o.x = k > 0.5f ? x1 : x0; o.y = k > 0.5f ? y1 : y0; o.shear = arc * 0.5f * (k > 0.5f ? 1.0f : -1.0f); o.sx = 1.0f + 0.35f * arc; }   // STATIC cuts from one to the next
                else
                {
                    const float jump = n.gate ? (n.accent ? 19.0f : 11.0f) : 5.0f;
                    o.x = x0 + shape.dx * k;
                    o.y = y0 + (y1 - y0) * k - arc * jump * (theme == 4 ? 0.6f : 1.0f);
                    if (theme == 7 || theme == 8) o.rot = (k > 0.0f && k < 1.0f) ? juce::jlimit (-0.6f, 0.6f, (k - 0.5f) * 1.2f + (y1 - y0) * 0.01f) : 0.0f;     // leaps like a fish
                    if (theme == 0 && k > 0.0f) o.rot = 0.22f * arc * (i % 2 ? 1.0f : -1.0f);
                    if (theme == 2) o.rot = 0.12f * arc * (i % 2 ? 1.0f : -1.0f);
                }
                if (! c.gate && k <= 0.0f) o.sitting = true;
                if (c.gate && k <= 0.0f)                                        // the landing: a squash, deeper on an accent
                {
                    const float s = (c.accent ? 0.16f + 0.20f * weight : 0.10f) * (1.0f - f / dwell);
                    o.sy = 1.0f - s; o.sx = 1.0f + s * 0.8f;
                }
            }
            if (o.sitting) { o.sy = 0.90f; o.sx = 1.05f; }
            hero = o;
        }

        // the character on the line. It is drawn a second time a bar's length away, so it walks out on the right and in on the left
        void drawOnLine (juce::Graphics& g, int w, int h, int floorH)
        {
            const float k = std::floor (up * 5.0f) / 5.0f, e = k * k * (3.0f - 2.0f * k);
            const float grow = e < 1.0f ? 1.5f - 0.5f * e : (weight > 0.75f ? 1.5f : (weight > 0.45f ? 1.25f : 1.0f));      // in units of the 2x picture
            const float fx = x + (hero.x - x) * e, fy = (float) (h - floorH) + (hero.y - (float) (h - floorH)) * e - std::sin (e * juce::MathConstants<float>::pi) * 20.0f;
            const float headroom = juce::jmin (0.0f, (fy - 56.0f * grow * hero.sy) - 3.0f);                                 // never cut off at the top
            auto one = [&] (float px, float alpha)
            {
                if (px < -40.0f || px > (float) w + 40.0f) return;
                const float iw = (float) img.getWidth(), feet = (float) kPad + (float) N * 2.0f;
                auto tf = juce::AffineTransform::translation (-iw * 0.5f, -feet)
                              .scaled (hero.sx * grow, hero.sy * grow)
                              .sheared (hero.shear, 0.0f)
                              .rotated (hero.rot, 0.0f, theme == 4 && hero.skid ? -28.0f * grow : 0.0f)
                              .translated (std::round (px), std::round (fy - headroom) + 1.0f);
                g.setOpacity (alpha);
                g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
                g.drawImageTransformed (img, tf, false);
                g.setOpacity (1.0f);
            };
            if (theme == 3 && ! hero.skid)                                       // RAZOR leaves a ghost where he was
                one (fx - shape.dx * 0.55f * juce::jmin (1.0f, groove.frac * 1.4f), 0.28f);
            one (fx, 1.0f);
            if (groove.playing && e >= 1.0f)
            {
                const float span = shape.dx * (float) groove.length;
                if (groove.step == groove.length - 1 && hero.x > shape.stepX (groove.length - 1) + 1.0f) one (hero.x - span, 1.0f);
            }
        }

        // the back wall of the room: quiet, drawn once per theme
        void drawBack (juce::Graphics& g, int w, int h, juce::Colour stageBg)
        {
            const int key = theme * 100000 + w * 100 + h % 100;
            if (backKey != key || ! back.isValid())
            {
                backKey = key;
                back = juce::Image (juce::Image::RGB, juce::jmax (1, w), juce::jmax (1, h), true);
                juce::Graphics b (back);
                b.fillAll (stageBg);
                paintBack (b, w, h, stageBg);
            }
            g.drawImageAt (back, 0, 0);
        }

        void paintBack (juce::Graphics& g, int w, int h, juce::Colour stageBg)
        {
            const auto& th = kThemes[(size_t) theme];
            const juce::Colour ink (th.ink), accent (th.accent), neon (th.neon);
            const int S = 3, base = h - kPlinth - 2;
            juce::Random r (900 + theme);
            auto tone = [&] (juce::Colour c, float a) { return stageBg.interpolatedWith (c, a); };
            switch (theme)
            {
                case 0:                                                          // a brick wall, sprayed on by everyone who ever slept here
                {
                    for (int row = 0; row * 12 < base; ++row)
                        for (int cx = -(row % 2) * 15; cx < w; cx += 30)
                        {
                            if (r.nextFloat() < 0.18f) continue;
                            g.setColour (tone (accent, 0.05f + 0.05f * r.nextFloat()));
                            g.fillRect (cx, base - (row + 1) * 12, 28, 10);
                        }
                    Font::draw (g, "LOUDER", 104, 22, 3, tone (accent, 0.26f));
                    Font::draw (g, "THE FILTER MADE ME DO IT", 262, 30, 1, tone (ink, 0.30f));
                    g.setColour (tone (accent, 0.26f));
                    for (int k = 0; k < 4; ++k) { const int px = 104 + k * 30, len = 5 + r.nextInt (22); g.fillRect (px, 43, 3, len); }      // it was still wet
                    g.setColour (tone (neon, 0.22f));                            // a crossed-out face
                    for (int k = 0; k < 7; ++k) { g.fillRect (400 + k * S, 14 + k * S, S, S); g.fillRect (418 - k * S, 14 + k * S, S, S); }
                    break;
                }
                case 5:                                                          // the night road: hills, a low sun of a moon, telegraph poles
                {
                    for (int y2 = 0; y2 < 44; y2 += S) { const float d = (float) (y2 - 22) / 22.0f; const int half = (int) (30.0f * std::sqrt (juce::jmax (0.0f, 1.0f - d * d))) / S * S; if (y2 > 24 && (y2 / S) % 2) continue; g.setColour (tone (accent, 0.20f)); g.fillRect (250 - half, 24 + y2, half * 2, S); }
                    for (int px = 0; px < w; px += S)
                    {
                        const float a = 26.0f + 10.0f * std::sin ((float) px * 0.013f) + 7.0f * std::sin ((float) px * 0.037f + 1.0f), b = 14.0f + 6.0f * std::sin ((float) px * 0.022f + 2.0f);
                        g.setColour (tone (accent, 0.14f)); const int ha = ((int) a / S) * S; g.fillRect (px, base - ha, S, ha);
                        g.setColour (tone (accent, 0.24f)); const int hb = ((int) b / S) * S; g.fillRect (px, base - hb, S, hb);
                    }
                    g.setColour (tone (ink, 0.24f));
                    for (int px = 96; px < w - 60; px += 108) { g.fillRect (px, 34, S, base - 34); g.fillRect (px - 9, 38, 21, S); }
                    for (int px = 96; px < w - 168; ++px) { const float u = (float) ((px - 96) % 108) / 108.0f; g.fillRect (px, 41 + (int) (40.0f * u * (1.0f - u)), 1, 1); }
                    break;
                }
                case 6:                                                          // the sea floor: shafts of light, and the ship it pulled down
                {
                    for (int k = 0; k < 5; ++k)
                        for (int y2 = 0; y2 < base; y2 += S)
                        {
                            const int px = 60 + k * 96 - y2 / 3 / S * S;
                            if (((y2 / S) + k) % 2 == 0) { g.setColour (tone (juce::Colour (0xff2d5fe0), 0.34f * (1.0f - (float) y2 / (float) base))); g.fillRect (px, y2, 30, S); }
                        }
                    g.setColour (tone (juce::Colour (0xff2d5fe0), 0.36f));
                    static const char* const ship[] = { "...........#...........", "...........#...#.......", "......#....##..#.......", "......#...###..##......", "......##..###.###......", ".....###..#...###...#..", "......#...#...#....##..", ".#....#...#...#...###..", ".######################", "..####################.", "...#o##o##o##o##o###...", "....################..." };
                    for (int y2 = 0; y2 < 12; ++y2) for (int x2 = 0; x2 < 23; ++x2) if (ship[y2][x2] == '#') g.fillRect (190 + x2 * 5 + y2, base - 66 + y2 * 5 + x2, 5, 5);
                    for (int px = 0; px < w; px += S) { const int s2 = (int) (4.0f + 3.0f * std::sin ((float) px * 0.05f)) / S * S; g.setColour (tone (accent, 0.20f)); g.fillRect (px, base - s2, S, s2); }
                    break;
                }
                default:                                                         // a faint grid of dots
                    g.setColour (tone (ink, 0.13f));
                    for (int y2 = 10; y2 < base - 8; y2 += 12) for (int px = 10; px < w; px += 12) g.fillRect (px, y2, 2, 2);
                    break;
            }
        }

        // Each character's room: a few props pushed up against the two ends of the stage, where it never walks. Everything
        // is drawn on a 3 pixel grid in pixel-art blocks and reacts a little to the sound.
        void drawRoom (juce::Graphics& g, int w, int h, int floorH, juce::Colour paper, juce::Colour accent, juce::Colour neon) const
        {
            const int S = 3, base = h - floorH - 2;
            const float L = lvl, pulse = std::exp (-hitAge * 8.0f) * hitStr;
            const juce::Colour dark = juce::Colour (0xff17151b), dim = paper.withAlpha (0.55f);
            // a block at grid (gx, gy) counted from an anchor, gy upwards from the floor
            auto blk = [&] (int ox, int gx, int gy, int gw, int gh, juce::Colour c)
            {
                g.setColour (c);
                g.fillRect (ox + gx * S, base - (gy + gh) * S, gw * S, gh * S);
            };
            const int lx = 14, rx = w - 14 - 14 * S;                       // the left and right props are 14 blocks wide
            const bool light = kThemes[(size_t) theme].light;
            const juce::Colour wood = light ? juce::Colour (0xffb08a5a) : juce::Colour (0xff4a3a2c);

            switch (theme)
            {
                case 0:     // SKRIM: an amp with a speaker that thumps, and a poster
                {
                    blk (lx, 0, 0, 13, 15, dark);  blk (lx, 1, 1, 11, 1, dim);
                    const int cone = 3 + (int) std::lround (pulse * 1.4f + L * 1.0f);
                    const int cx = 6, cy = 6;
                    for (int y = -cone; y <= cone; ++y) for (int x = -cone; x <= cone; ++x)
                        if (x * x + y * y <= cone * cone) blk (lx, cx + x, cy + y, 1, 1, (x * x + y * y <= 2) ? accent : dim.withAlpha (0.8f));
                    blk (lx, 2, 12, 2, 1, accent); blk (lx, 5, 12, 2, 1, neon.withAlpha (0.7f)); blk (lx, 9, 12, 2, 1, dim);
                    blk (rx, 2, 7, 9, 10, dark);                                                   // a skull poster
                    blk (rx, 3, 8, 7, 8, paper.withAlpha (0.8f)); blk (rx, 4, 9, 2, 2, dark); blk (rx, 7, 9, 2, 2, dark); blk (rx, 5, 8, 3, 1, dark);
                    blk (rx, 6, 11, 1, 1, dark); blk (rx, 4, 14, 5, 1, accent);
                    break;
                }
                case 1:     // STATIC: a stack of little TVs that flicker, and a VHS pile
                {
                    for (int k = 0; k < 2; ++k)
                    {
                        const int y = k * 8;
                        blk (lx, 0, y, 12, 8, juce::Colour (0xff2a2a30)); blk (lx, 1, y + 1, 8, 6, juce::Colour (0xff071418));
                        const int snow = (int) (time * 12.0f + k * 5) % 4;
                        for (int i = 0; i < 6; ++i)
                            blk (lx, 1 + ((i * 7 + snow * 3) % 8), y + 1 + ((i * 5 + snow) % 6), 1, 1, (i + snow) % 2 ? neon.withAlpha (0.8f) : accent.withAlpha (0.8f));
                        blk (lx, 10, y + 3, 1, 1, accent);
                    }
                    blk (rx, 1, 0, 11, 2, dim); blk (rx, 2, 2, 10, 2, juce::Colour (0xff2a2a30)); blk (rx, 3, 4, 8, 2, dim);
                    blk (rx, 4, 6, 5, 1, accent);
                    const bool tick = ((int) (time * 1.5f)) % 2 == 0;                              // a blinking clock: 00:00
                    Font::draw (g, tick ? "00:00" : "00 00", w - 14 - 58, base - 13 * S - 6, 2, neon.withAlpha (0.85f));
                    break;
                }
                case 2:     // MAW: a fridge that hums with a hungry light, and a sign
                {
                    blk (lx, 0, 0, 11, 17, juce::Colour (0xffd8d2c0)); blk (lx, 0, 10, 11, 1, juce::Colour (0xff8a8a92));
                    blk (lx, 8, 11, 1, 4, juce::Colour (0xff3d2f4a)); blk (lx, 8, 2, 1, 5, juce::Colour (0xff3d2f4a));
                    const float f = 0.35f + 0.65f * pulse + 0.4f * L;
                    blk (lx, 11, 0, 1, 17, neon.withAlpha (juce::jlimit (0.0f, 0.9f, f * 0.5f)));          // light spilling from the door gap
                    Font::draw (g, "EAT", w - 14 - 51, base - 14 * S - 12, 3, accent.withAlpha (0.85f));
                    blk (rx, 5, 10, 8, 1, dim); blk (rx, 6, 0, 2, 10, dim); blk (rx, 10, 0, 2, 10, dim);   // a rack hung with ... teeth
                    for (int k = 0; k < 3; ++k) blk (rx, 7 + k * 2 - 1, 9, 1, 2, paper.withAlpha (0.9f));
                    break;
                }
                case 3:     // RAZOR: a server rack whose lights chase the level, and a neon-framed window onto a rainy skyline
                {
                    blk (lx, 0, 0, 11, 17, juce::Colour (0xff1b1830));
                    for (int k = 0; k < 4; ++k)
                    {
                        blk (lx, 1, 1 + k * 4, 9, 3, juce::Colour (0xff2e2a48));
                        for (int j = 0; j < 5; ++j)
                        {
                            const bool on = ((int) (time * (3.0f + (float) k) + (float) (j * 7 + k * 3)) % 3 == 0) || L > 0.15f * (float) (j + 1);
                            blk (lx, 2 + j * 2 - (j > 0 ? 0 : 0), 2 + k * 4, 1, 1, on ? (j % 2 ? neon : accent) : dim.withAlpha (0.35f));
                        }
                    }
                    blk (lx, 0, 17, 11, 1, accent.withAlpha (0.6f + 0.4f * pulse));
                    blk (rx, 0, 3, 13, 14, juce::Colour (0xff0b0a18));                              // the window
                    const int sky[6][2] { { 1, 5 }, { 3, 8 }, { 6, 4 }, { 8, 9 }, { 10, 6 }, { 11, 3 } };
                    for (int k = 0; k < 6; ++k)
                    {
                        blk (rx, sky[k][0], 3, 2, sky[k][1], juce::Colour (0xff2e2a48));
                        if (((int) (time * 1.2f) + k) % 3 != 0) blk (rx, sky[k][0], 3 + sky[k][1] - 2, 1, 1, k % 2 ? neon : accent);
                    }
                    for (int k = 0; k < 5; ++k)                                                    // rain
                    {
                        const float ph = std::fmod (time * 1.4f + (float) k * 0.21f, 1.0f);
                        blk (rx, 1 + k * 3, 16 - (int) (ph * 13.0f), 1, 2, paper.withAlpha (0.55f * (1.0f - ph * 0.6f)));
                    }
                    blk (rx, 0, 3, 13, 1, neon.withAlpha (0.8f)); blk (rx, 0, 16, 13, 1, neon.withAlpha (0.8f));      // the neon frame
                    blk (rx, 0, 3, 1, 14, neon.withAlpha (0.8f)); blk (rx, 12, 3, 1, 14, neon.withAlpha (0.8f));
                    break;
                }
                case 4:     // AGENT: a window with blinds and a flickering light, and a filing cabinet marked SECRET
                {
                    blk (lx, 0, 4, 12, 13, dim); blk (lx, 1, 5, 10, 11, juce::Colour (0xff0e0d12));
                    for (int y = 5; y < 16; y += 2) blk (lx, 1, y, 10, 1, neon.withAlpha (0.25f + 0.35f * pulse + 0.25f * L));       // light between the slats
                    blk (lx, 0, 4, 12, 1, paper.withAlpha (0.7f));
                    blk (rx, 1, 0, 9, 12, juce::Colour (0xff3a3a46));
                    for (int k = 0; k < 3; ++k) { blk (rx, 2, 1 + k * 4, 7, 3, juce::Colour (0xff4a4a56)); blk (rx, 5, 2 + k * 4, 2, 1, paper.withAlpha (0.8f)); }
                    Font::draw (g, "SECRET", w - 14 - 70, base - 17 * S - 2, 2, neon.withAlpha (0.8f));
                    break;
                }
                case 5:     // LUNA: a moon with stars that twinkle, and a stack of tyres with a wrench
                {
                    for (int y = -5; y <= 5; ++y) for (int x = -5; x <= 5; ++x)
                    {
                        const int d2 = x * x + y * y, e2 = (x - 3) * (x - 3) + (y - 1) * (y - 1);
                        if (d2 <= 25 && e2 > 18) blk (lx, 6 + x, 12 + y, 1, 1, juce::Colour (0xffe9e2ff));
                    }
                    const int stars[4][2] { { 1, 8 }, { 13, 15 }, { 12, 7 }, { 2, 17 } };
                    for (int k = 0; k < 4; ++k)
                        if (((int) (time * 3.0f) + k) % 3 != 0 || L > 0.4f) { blk (lx, stars[k][0], stars[k][1], 1, 1, neon); blk (lx, stars[k][0] - 1, stars[k][1], 3, 1, neon.withAlpha (0.3f)); }
                    for (int k = 0; k < 3; ++k)
                    {
                        blk (rx, 1, k * 4, 9, 4, juce::Colour (0xff222230)); blk (rx, 3, k * 4 + 1, 5, 2, juce::Colour (0xff4a4a62));
                    }
                    blk (rx, 11, 0, 1, 9, juce::Colour (0xffb8b8c8)); blk (rx, 10, 9, 3, 2, juce::Colour (0xffb8b8c8)); blk (rx, 11, 10, 1, 1, dark);
                    break;
                }
                case 6:     // KRAKEN: a porthole with bubbles, and a ship's wheel
                {
                    for (int y = -7; y <= 7; ++y) for (int x = -7; x <= 7; ++x)
                    {
                        const int d2 = x * x + y * y;
                        if (d2 <= 49) blk (lx, 7 + x, 8 + y, 1, 1, d2 >= 36 ? accent : juce::Colour (0xff0c2a78));
                    }
                    for (int k = 0; k < 3; ++k)
                    {
                        const float ph = std::fmod (time * 0.35f + (float) k * 0.33f, 1.0f);
                        blk (lx, 4 + k * 3 + (int) std::lround (std::sin (ph * 9.0f + k) * 1.0f), 3 + (int) (ph * 10.0f), 1, 1, paper.withAlpha (0.8f * (1.0f - ph)));
                    }
                    const float spin = time * 0.3f + pulse * 0.6f;                                   // the wheel
                    for (int y = -5; y <= 5; ++y) for (int x = -5; x <= 5; ++x)
                        { const int d2 = x * x + y * y; if (d2 <= 25 && d2 >= 16) blk (rx, 7 + x, 8 + y, 1, 1, wood); }
                    for (int k = 0; k < 8; ++k)
                        for (int r = 0; r <= 5; ++r)
                            blk (rx, 7 + (int) std::lround (std::cos (spin + (float) k * 0.7854f) * (float) r), 8 + (int) std::lround (std::sin (spin + (float) k * 0.7854f) * (float) r), 1, 1, r == 5 ? accent : wood);
                    break;
                }
                case 7:     // MEGALODON: swaying seaweed, and a rock with a jawbone
                {
                    for (int k = 0; k < 3; ++k)
                        for (int y = 0; y < 14; ++y)
                            blk (lx, 1 + k * 4 + (int) std::lround (std::sin (time * 1.6f + y * 0.45f + k * 2.0f) * (0.5f + y * 0.1f)), y, 2, 1, juce::Colour (0xff2faa4a).withAlpha (0.55f + 0.1f * (float) (y % 2)));
                    blk (rx, 0, 0, 13, 5, juce::Colour (0xff5a4a78)); blk (rx, 2, 5, 9, 3, juce::Colour (0xff5a4a78)); blk (rx, 4, 8, 5, 2, juce::Colour (0xff5a4a78));
                    for (int k = 0; k < 5; ++k) { blk (rx, 2 + k * 2, 10, 1, 3, paper.withAlpha (0.85f)); }       // teeth stuck in the rock
                    blk (rx, 1, 10, 11, 1, paper.withAlpha (0.4f));
                    break;
                }
                default:    // OUROBOROS: a rune circle that glows with the sound, and a stone pillar
                {
                    for (int y = -7; y <= 7; ++y) for (int x = -7; x <= 7; ++x)
                    {
                        const int d2 = x * x + y * y;
                        if (d2 <= 49 && d2 >= 40) blk (lx, 7 + x, 8 + y, 1, 1, dim);
                    }
                    for (int k = 0; k < 8; ++k)                                                      // runes that light up one after another
                    {
                        const float a = (float) k * 0.7854f;
                        const bool on = ((int) (time * 2.0f) % 8) == k || L > (float) k * 0.12f;
                        blk (lx, 7 + (int) std::lround (std::cos (a) * 4.5f), 8 + (int) std::lround (std::sin (a) * 4.5f), 1, 2, on ? neon : dim.withAlpha (0.3f));
                    }
                    blk (rx, 3, 0, 8, 2, juce::Colour (0xff4a4a56)); blk (rx, 4, 2, 6, 14, juce::Colour (0xff6a6a78)); blk (rx, 3, 16, 8, 2, juce::Colour (0xff4a4a56));
                    for (int k = 0; k < 3; ++k) blk (rx, 6, 4 + k * 4, 2, 1, neon.withAlpha (0.35f + 0.5f * pulse));
                    break;
                }
            }
        }

        static float gagLen (int theme)
        {
            static const float len[kCount] { 0.6f, 0.6f, 1.1f, 0.8f, 1.0f, 0.9f, 1.0f, 1.1f, 0.9f };
            return len[juce::jlimit (0, kCount - 1, theme)];
        }

        void rebuild() { img = render (theme, open, seed, up > 0.0f ? 2 : 3, pose, riding, (float) glowStep * 0.25f); }

        void spawnParticle()
        {
            particles.push_back ({ (up > 0.5f ? hero.x : x) + (rnd.nextFloat() * 2.0f - 1.0f) * 34.0f, (float) getHeight() * 0.55f, 1.0f });
            if (particles.size() > 8) particles.erase (particles.begin());
        }

        int theme = 0, glowStep = 0;
        bool away = false;
        bool open = false, pose = false, started = false, walking = false, riding = false, drawnRiding = false;
        unsigned seed = 1, lastNotes = 0;
        int hitCount = 0, frame = 0, facing = 1;
        float x = 0.0f, targetX = 0.0f, idleTimer = 1.0f, nextGag = 1.5f, gagT = -1.0f, walkPhase = 0.0f, walkRot = 0.0f, walkDist = 0.0f;
        float hitAge = 9.0f, hitStr = 0.7f, lvl = 0.0f, prevPeak = 0.0f, time = 0.0f, rot = 0.0f, bpm = 0.0f, shakeE = 0.0f;
        std::array<float, 56> bars {};
        std::vector<Particle> particles, puffs;
        std::vector<Bit> dust;
        Acid::Groove groove;
        Acid::Shape shape;
        Acid::Line line;
        Hero hero;
        float up = 0.0f, weight = 0.0f;                          // 0 = in front, 1 = on the line; how heavy a run of accents has made it
        bool drawnUp = false;
        int backKey = -1;
        juce::Image img, back;
        juce::Random rnd { 4242 };
    };
}
