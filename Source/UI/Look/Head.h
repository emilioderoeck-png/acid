#pragma once
#include "../Assistant.h"
#include "Scene.h"
#include "Letters.h"
#include <BinaryData.h>

// The character loose in the window: the same head as on the poster, from the same kind of tone map, at under half its
// size. It is engraved where it stands, with the window's own line screen, never made by scaling the finished picture.
// Everything here runs on the message thread, and only while it is out.
namespace Look
{
    class Heads
    {
    public:
        static constexpr float kScale = 0.43f;       // of the poster's size, when the character is its usual size

        struct Pose
        {
            juce::Point<float> chin;                 // logical window position of the middle of the chin
            float size = 1.0f, stretchX = 1.0f, stretchY = 1.0f, lookX = 0.0f;
            bool mirrored = false;
            uint32_t tint = 0;                       // another main colour (the biker gang), or 0
        };

        // where the head is in the map and on screen, in logical pixels, for a size of 1
        struct Shape { float width, height, mouth; };
        static Shape shape (int theme)
        {
            const auto& a = anatomy (theme);
            const float k = kScale * 550.5f / 840.0f;
            return { 330.0f * kScale * 419.5f / 640.0f, (a.chin - a.top) * k, (a.chin - a.mouth) * k };
        }

        // draws the head into its own picture (only when the pose changed) and returns it with where it goes
        const juce::Image& picture (int slot, int theme, const Pose& p, juce::Point<float>& at)
        {
            auto& cache = slots[(size_t) juce::jlimit (0, kSlots - 1, slot)];
            const float z = kScale * p.size;
            const int fw = juce::jmax (8, juce::roundToInt (839.0f * z * p.stretchX)), fh = juce::jmax (8, juce::roundToInt (1101.0f * z * p.stretchY));
            const auto& a = anatomy (theme);
            const float mx = p.mirrored ? 640.0f - a.centre : a.centre;
            const int fx = juce::roundToInt (p.chin.x * 2.0f - mx / 640.0f * (float) fw), fy = juce::roundToInt (p.chin.y * 2.0f - a.chin / 840.0f * (float) fh);
            const int look = juce::roundToInt (juce::jlimit (-1.0f, 1.0f, p.lookX) * 4.0f);
            at = { (float) (fx - 40) * 0.5f, (float) fy * 0.5f };
            if (cache.image.isValid() && cache.theme == theme && cache.mirrored == p.mirrored && cache.fx == fx && cache.fy == fy && cache.fw == fw && cache.fh == fh
                && cache.look == look && cache.tint == p.tint)
                return cache.image;

            auto* data = head (theme, p.mirrored);
            if (data == nullptr) return none;
            data->fx = (float) fx;  data->fy = (float) fy;  data->fw = (float) fw;  data->fh = (float) fh;
            const auto pal = data->pal;
            if (p.tint != 0) data->pal.c = p.tint;
            face.setCharacter (data);
            FaceState f;
            f.lookX = (float) look / 4.0f;
            if (line.w != kW) Scene::makeLine (line);
            face.prepare (f, line, 0, kH, 0, 0, kW);
            data->pal = pal;

            if (cache.image.getWidth() != fw + 80 || cache.image.getHeight() != fh)
                cache.image = juce::Image (juce::Image::ARGB, fw + 80, fh, true, juce::SoftwareImageType());
            else
                cache.image.clear (cache.image.getBounds());
            {
                juce::Image::BitmapData bits (cache.image, juce::Image::BitmapData::writeOnly);
                face.keepAt (reinterpret_cast<uint32_t*> (bits.getLinePointer (0)), bits.lineStride / 4, fw + 80, fh, fx - 40, fy);
            }
            cache.theme = theme; cache.mirrored = p.mirrored; cache.fx = fx; cache.fy = fy; cache.fw = fw; cache.fh = fh; cache.look = look; cache.tint = p.tint;
            return cache.image;
        }

        void forget() { for (auto& s : slots) s = {}; heads = {}; line = {}; }

    private:
        // in the 640 x 840 map: middle of the head, lowest point of the chin, the mouth line, the top
        struct Anatomy { float centre, chin, mouth, top; };
        static const Anatomy& anatomy (int theme)
        {
            static const Anatomy a[6] { { 305, 690, 625, 20 }, { 320, 645, 565, 175 }, { 320, 615, 505, 260 }, { 320, 715, 545, 110 }, { 320, 585, 530, 215 }, { 300, 625, 590, 10 } };
            return a[juce::jlimit (0, 5, theme)];
        }

        // the outline of chin and jaw: under it (shoulders, collar, spikes) the map is cut away
        static std::vector<juce::Point<float>> chinLine (int theme)
        {
            switch (theme)
            {
                case 0: return { { 0, 520 }, { 120, 520 }, { 170, 640 }, { 215, 685 }, { 270, 705 }, { 340, 700 }, { 385, 670 }, { 420, 640 }, { 460, 655 }, { 500, 520 }, { 640, 520 } };    // SKRIM
                case 3: return { { 0, 560 }, { 120, 560 }, { 180, 600 }, { 250, 620 }, { 275, 700 }, { 300, 718 }, { 340, 718 }, { 365, 690 }, { 400, 620 }, { 470, 590 }, { 540, 540 }, { 640, 540 } };  // RAZOR
                case 4: return { { 0, 520 }, { 150, 520 }, { 190, 540 }, { 250, 575 }, { 300, 592 }, { 340, 592 }, { 400, 570 }, { 470, 540 }, { 520, 515 }, { 640, 515 } };            // AGENT
                case 5: return { { 0, 480 }, { 130, 540 }, { 150, 660 }, { 200, 660 }, { 215, 625 }, { 260, 625 }, { 300, 600 }, { 380, 545 }, { 440, 510 }, { 520, 515 }, { 640, 515 } };    // LUNA
                default: return {};                                   // STATIC and MAW have no shoulders to lose
            }
        }

        CharacterData* head (int theme, bool mirrored)
        {
            auto& slot = heads[(size_t) juce::jlimit (0, 5, theme)][mirrored ? 1 : 0];
            if (slot != nullptr) return slot.get();
            const char* d = nullptr;
            int n = 0;
            switch (theme)
            {
                case 0: d = BinaryData::tall_skrim_chr;  n = BinaryData::tall_skrim_chrSize;  break;
                case 1: d = BinaryData::tall_static_chr; n = BinaryData::tall_static_chrSize; break;
                case 2: d = BinaryData::tall_maw_chr;    n = BinaryData::tall_maw_chrSize;    break;
                case 3: d = BinaryData::tall_razor_chr;  n = BinaryData::tall_razor_chrSize;  break;
                case 4: d = BinaryData::tall_agent_chr;  n = BinaryData::tall_agent_chrSize;  break;
                case 5: d = BinaryData::tall_luna_chr;   n = BinaryData::tall_luna_chrSize;   break;
                default: return nullptr;
            }
            slot = CharacterData::parse (d, (size_t) n);
            if (slot == nullptr) return nullptr;
            slot->pose (0, 0);
            auto& pix = slot->poses[0];
            const int w = slot->w, h = slot->h, planes = slot->planes;

            const auto chin = chinLine (theme);
            for (size_t i = 0; i + 1 < chin.size(); ++i)
            {
                const auto p = chin[i] * (float) w / 640.0f, q = chin[i + 1] * (float) w / 640.0f;
                for (int x = juce::jmax (0, (int) p.x); x < juce::jmin (w, (int) q.x); ++x)
                {
                    const float y = p.y + (q.y - p.y) * ((float) x - p.x) / juce::jmax (1.0f, q.x - p.x);
                    // mask and eye end at the line; the outline reaches two source pixels further and stays round it
                    for (int yy = juce::jmax (0, (int) y); yy < h; ++yy)
                        for (int k = 0; k < planes; ++k)
                            if (k != 4 || yy >= (int) y + 2) pix[(size_t) k * (size_t) (w * h) + (size_t) (yy * w + x)] = 0;
                }
            }
            if (mirrored)
                for (int y = 0; y < h * planes; ++y)
                    std::reverse (pix.begin() + y * w, pix.begin() + (y + 1) * w);
            slot->spots[0].clear();
            if (slot->eyes == CharacterData::Eyes::automatic || slot->eyes == CharacterData::Eyes::bars)
                slot->findEyes (pix.data() + 3 * (size_t) w * (size_t) h, slot->spots[0]);
            return slot.get();
        }

        static constexpr int kSlots = 8;
        struct Slot { juce::Image image; int theme = -1, fx = 0, fy = 0, fw = 0, fh = 0, look = 0; bool mirrored = false; uint32_t tint = 0; };
        std::array<Slot, kSlots> slots;
        std::array<std::array<std::unique_ptr<CharacterData>, 2>, 6> heads;
        Face face;
        Plane<uint8_t> line;
        juce::Image none;
    };
}
