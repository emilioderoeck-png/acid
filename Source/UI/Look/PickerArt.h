#pragma once
#include "Scene.h"
#include <BinaryData.h>
#include <atomic>

// The heads of the character picker: nine still pictures. They are made ahead of time, one at a time, by the screen thread
// while it has nothing to draw, so that THEME answers at once. Whoever makes them owns them until `ready` is set; after
// that the screen thread never touches them again and they belong to the message thread.
namespace Look
{
    struct PickerArt
    {
        static constexpr int kSlices = 9;

        struct Sprite
        {
            Plane<uint32_t> colour;                 // premultiplied; the alpha is the outline
            int left = 0;                           // the picture's own column where this one starts
            float lookX = 0, lookY = 0;
            int eyeTop = 0, eyeBottom = 0;
        };

        std::array<std::unique_ptr<CharacterData>, kSlices> head;
        std::array<std::unique_ptr<Sprite>, kSlices> sprite[2];        // closed, open
        Plane<uint8_t> line;
        std::atomic<bool> ready { false };
        std::atomic<int> chosen { 0 };

        static float scaleOf (bool open) { return open ? 1.25f : 0.98f; }
        // where each head has its middle (the design's numbers); KRAKEN's narrow slice sits on his right eye
        static float openCentre (int k) { static const float c[kSlices] { 372, 361, 366, 352, 366, 362, 361, 372, 342 }; return c[k]; }
        static float narrowCentre (int k) { return k == 6 ? openCentre (k) + 55.0f : openCentre (k); }

        void load()
        {
            static const struct { const char* data; int size; } kHeads[kSlices] {
                { BinaryData::tall_skrim_chr,     BinaryData::tall_skrim_chrSize },
                { BinaryData::tall_static_chr,    BinaryData::tall_static_chrSize },
                { BinaryData::tall_maw_chr,       BinaryData::tall_maw_chrSize },
                { BinaryData::tall_razor_chr,     BinaryData::tall_razor_chrSize },
                { BinaryData::tall_agent_chr,     BinaryData::tall_agent_chrSize },
                { BinaryData::tall_luna_chr,      BinaryData::tall_luna_chrSize },
                { BinaryData::tall_kraken_chr,    BinaryData::tall_kraken_chrSize },
                { BinaryData::tall_megalodon_chr, BinaryData::tall_megalodon_chrSize },
                { BinaryData::tall_ouroboros_chr, BinaryData::tall_ouroboros_chrSize } };
            for (int k = 0; k < kSlices; ++k)
                if (head[(size_t) k] == nullptr) head[(size_t) k] = CharacterData::parse (kHeads[k].data, (size_t) kHeads[k].size);
            if (line.w != kW) Scene::makeLine (line);
        }

        // one piece of the work that opening the picker needs; false when there is none left
        bool prepareNext()
        {
            if (ready.load()) return false;
            if (head[0] == nullptr) { load(); return true; }
            const int op = juce::jlimit (0, kSlices - 1, chosen.load());
            for (int k = 0; k < kSlices; ++k)
                if (sprite[0][(size_t) k] == nullptr) { headSprite (k, false, k == op ? 0.0f : k < op ? 1.0f : -1.0f, 0.0f); return true; }
            if (sprite[1][(size_t) op] == nullptr) { headSprite (op, true, 0.0f, 0.0f); return true; }
            ready.store (true);
            return false;
        }

        // head `k`, narrow or open, its eyes looking where asked
        const Sprite& headSprite (int k, bool open, float lookX, float lookY)
        {
            auto& slot = sprite[open ? 1 : 0][(size_t) k];
            auto& data = *head[(size_t) k];
            const bool fresh = slot == nullptr;
            if (open) usedOpen (k);
            if (! fresh && slot->lookX == lookX && slot->lookY == lookY) return *slot;
            const float z = scaleOf (open);
            data.fx = 40.0f;  data.fy = 0.0f;
            data.fw = std::round (839.0f * z);  data.fh = std::round (1101.0f * z);
            face.setCharacter (&data);
            if (fresh)
            {
                slot = std::make_unique<Sprite>();
                const int full = (int) data.fw + 80;
                int width = full;
                if (! open)                             // a narrow slice only ever shows the middle of the head
                {
                    const int middle = 40 + juce::roundToInt ((209.75f + narrowCentre (k) - 367.0f) * z * 2.0f);
                    slot->left = juce::jlimit (0, full - 1, middle - 270);
                    width = juce::jmin (full - slot->left, 540);
                }
                slot->colour.resize (width, juce::jmin (kH, (int) data.fh), 0u);
                data.pose (0, 0);
                if (! data.spots[0].empty())
                {
                    float top = 1.0e6f, bottom = 0.0f;
                    for (const auto& s : data.spots[0]) { top = juce::jmin (top, s.y); bottom = juce::jmax (bottom, s.y + s.h); }
                    const float sy = data.fh / (float) data.h;
                    slot->eyeTop = juce::jmax (0, (int) (top * sy) - 8);
                    slot->eyeBottom = juce::jmin (slot->colour.h, (int) (bottom * sy) + 10);
                }
            }
            FaceState f;
            f.lookX = lookX;  f.lookY = lookY;
            const int top = fresh ? 0 : slot->eyeTop, bottom = fresh ? slot->colour.h : slot->eyeBottom;
            if (bottom > top)
            {
                face.prepare (f, line, top, bottom, kH, slot->left, slot->left + slot->colour.w);
                slot->colour.fill ({ 0, top, slot->colour.w, bottom - top }, 0u);
                face.keepAt (slot->colour.row (top), slot->colour.w, slot->colour.w, bottom - top, slot->left, top);
            }
            slot->lookX = lookX;  slot->lookY = lookY;
            return *slot;
        }

    private:
        // the big pictures are only kept for the slices used last
        void usedOpen (int k)
        {
            if (! openOrder.empty() && openOrder.back() == k) return;
            openOrder.erase (std::remove (openOrder.begin(), openOrder.end(), k), openOrder.end());
            openOrder.push_back (k);
            while (openOrder.size() > 3)
            {
                sprite[1][(size_t) openOrder.front()].reset();
                openOrder.erase (openOrder.begin());
            }
        }

        std::vector<int> openOrder;
        Face face;
    };
}
