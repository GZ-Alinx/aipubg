#pragma once

#include <cstdint>

// Per-weapon recoil pattern profiles derived from Kava4's PUBG recoil data.
// Code values match the HUD weapon codes emitted by WeaponHudBank.
namespace RecoilProfiles
{
struct Step
{
    std::int16_t x;       // raw horizontal mouse counts before factor
    std::int16_t y;       // raw vertical mouse counts before factor
    std::uint16_t delayMs; // wait before this step (relative to previous step)
};

struct Profile
{
    const char* code;
    float factor;         // Kava4 per-weapon/attachment calibration factor
    const Step* steps;
    int count;
    int totalDurationMs;
};

const Profile* Find(const char* code);
int Count();
const Profile* At(int index);
}
