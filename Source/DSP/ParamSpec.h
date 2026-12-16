#pragma once
// Picks the parameter table of the plugin being built: ACIDsquared (default) or HEARTBREAK (-DACID_HEARTBREAK=1).
// Everything that is generic (presets, morph, matrix, widgets, the host layout) is written against the names every table
// provides: enum P, P_COUNT, kSpecs, kSoundEnd, kSeqEnd, kMappable, kMapGroups, MX1_SRC, MACRO1 ...

#include "SpecCommon.h"

#if defined (ACID_HEARTBREAK) && ACID_HEARTBREAK
 #include "HbSpec.h"
#else
 #include "SynthSpec.h"
#endif
