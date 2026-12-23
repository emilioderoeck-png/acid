#pragma once
#include "Parts.h"
#include "PageFilter.h"
#include "PageSeq.h"
#include "PageOsc.h"

// Which pages exist in the new look.
namespace Look
{
    struct PageSet
    {
        static bool has (int page) { return page == 0 || page == 1 || page == 4; }
        static std::unique_ptr<PageUi> make (int page, PageContext& c)
        {
            if (page == 4) return std::make_unique<SeqUi> (c);
            if (page == 0) return std::make_unique<OscUi> (c);
            return std::make_unique<FilterUi> (c);
        }
    };
}
