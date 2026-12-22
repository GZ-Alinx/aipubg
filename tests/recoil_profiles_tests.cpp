#include "runtime/recoil_profiles.h"
#include <cassert>
#include <cstdio>
#include <set>
#include <string>

int main()
{
    using namespace RecoilProfiles;
    assert(Count() >= 20);
    const char* hudCodes[] = { "ace32","akm","aug","famas","g36c","groza","js9","k2","m249","m416","m762","mg3","mp5k","mp9","p90","qbz","scar","tommy","ump45","uzi","vector" };
    for (const char* code : hudCodes)
    {
        const Profile* p = Find(code);
        assert(p != nullptr);
        assert(p->count > 0);
        assert(p->factor > 0.5f && p->factor < 3.0f);
        int total = 0;
        for (int i = 0; i < p->count; ++i)
        {
            const Step& s = p->steps[i];
            assert(s.delayMs <= 60000);
            assert(s.x >= -200 && s.x <= 200);
            assert(s.y >= -200 && s.y <= 200);
            total += s.delayMs;
        }
        assert(total == p->totalDurationMs);
    }
    assert(Find("m16") == nullptr);
    assert(Find("unknown") == nullptr);
    assert(Find("") == nullptr);
    assert(Find(nullptr) == nullptr);
    std::set<std::string> seen;
    for (int i = 0; i < Count(); ++i)
    {
        const Profile* p = At(i);
        assert(p && p->code && *p->code);
        assert(seen.insert(p->code).second);
    }
    std::printf("recoil_profiles: %d profiles validated\n", Count());
    return 0;
}
