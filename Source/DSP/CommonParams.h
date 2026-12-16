#pragma once
// Small plain-data settings shared by ACIDsquared and HEARTBREAK. No JUCE dependency.

constexpr int kNumFxSlots = 4;

struct LfoParams  { int shape = 0; float rate = 2.0f; bool sync = false; int div = 3; float depth = 0.0f; int dest = 0; };
struct DelayParams{ int time = 2; float mix = 0.0f, feedback = 0.4f, tone = 0.6f; };
struct FxSlotParams { int type = 0; float mix = 0.5f, p1 = 0.5f, p2 = 0.5f, p3 = 0.5f; };
