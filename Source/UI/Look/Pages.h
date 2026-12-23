#pragma once
#include "Parts.h"
#include "PageFilter.h"
#include "PageSeq.h"
#include "PageOsc.h"
#include "PageMod.h"
#include "PageFx.h"

// Which pages exist in the new look.
namespace Look
{
    struct PageSet
    {
        static bool has (int page) { return page >= 0 && page <= 4; }
        static std::unique_ptr<PageUi> make (int page, PageContext& c)
        {
            if (page == 4) return std::make_unique<SeqUi> (c);
            if (page == 0) return std::make_unique<OscUi> (c);
            if (page == 2) return std::make_unique<ModUi> (c);
            if (page == 3) return std::make_unique<FxUi> (c);
            return std::make_unique<FilterUi> (c);
        }
    };
}
