#pragma once

#include <cstdint>

// Per-weapon recoil profiles for DJJ / 大将军.
// Source: pubg_derecoil measured curves + derecoil-normalized Kava4 seeds.
// See docs/recoil_patterns.md and third_party/ licenses.
namespace RecoilProfiles
{
struct Step
{
    std::int16_t x;        // hundredths of a mouse count, before profile.factor
    std::int16_t y;        // hundredths of a mouse count, before profile.factor
    std::uint16_t delayMs; // wait before this step (relative to previous step)
};

struct Profile
{
    const char* code;      // HUD weapon code (e.g. "m416")
    float factor;          // 0.01 -> raw hundredths to mouse counts
    const Step* steps;
    int count;
    int totalDurationMs;
    const char* source;    // "measured" or "kava4_seed"
};

const Profile* Find(const char* code);
int Count();
const Profile* At(int index);
}
