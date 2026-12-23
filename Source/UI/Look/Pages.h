#pragma once
#include "Parts.h"
#include "PageFilter.h"

// Which pages exist in the new look.
namespace Look
{
    struct PageSet
    {
        static bool has (int page) { return page == 1; }
        static std::unique_ptr<PageUi> make (int, PageContext& c) { return std::make_unique<FilterUi> (c); }
    };
}
