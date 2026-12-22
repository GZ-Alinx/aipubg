#include "runtime/recoil_profiles.h"
#include <cassert>
#include <cstdio>
#include <set>
#include <string>

int main()
{
    using namespace RecoilProfiles;
    assert(Count() == 23);
    const char* hudCodes[] = { "ace32","akm","aug","famas","g36c","groza","js9","k2","m249","m416","m762","mg3","mp5k","mp9","p90","qbz","scar","tommy","ump45","uzi","vector","mk14","vss" };
    for (const char* code : hudCodes)
    {
        const Profile* p = Find(code);
        assert(p != nullptr);
        assert(p->count > 0);
        assert(p->factor > 0.0f && p->factor <= 0.02f);
        assert(p->source && *p->source);
        int total = 0;
        for (int i = 0; i < p->count; ++i)
        {
            const Step& s = p->steps[i];
            assert(s.delayMs <= 60000);
            assert(s.x >= -20000 && s.x <= 20000);
            assert(s.y >= -20000 && s.y <= 20000);
            total += s.delayMs;
        }
        assert(total == p->totalDurationMs);
    }
    assert(Find("m16") == nullptr);
    assert(Find("bizon") == nullptr);
    assert(Find("unknown") == nullptr);
    assert(Find("") == nullptr);
    assert(Find(nullptr) == nullptr);
    std::set<std::string> seen;
    int measured = 0, seeds = 0;
    for (int i = 0; i < Count(); ++i)
    {
        const Profile* p = At(i);
        assert(p && p->code && *p->code);
        assert(seen.insert(p->code).second);
        if (std::string(p->source) == "measured") ++measured;
        else if (std::string(p->source) == "kava4_seed") ++seeds;
    }
    assert(measured == 12);
    assert(seeds == 11);
    std::printf("recoil_profiles: %d profiles validated (%d measured, %d normalized seeds)\n", Count(), measured, seeds);
    return 0;
}
