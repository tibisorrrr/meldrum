#pragma once
#include <cstdint>

namespace mdf
{
// Small deterministic PRNG (splitmix64 seeding + xorshift64*). It does not use <random>
// distributions, so the same seed gives the same pattern on every compiler and platform.
class Rng
{
public:
    explicit Rng (uint64_t seed = 1, uint64_t stream = 0) { reseed (seed, stream); }

    void reseed (uint64_t seed, uint64_t stream = 0)
    {
        uint64_t z = seed * 0x9E3779B97F4A7C15ull + stream * 0xD1B54A32D192ED03ull + 0x1234567ull;
        s = mix (z);
        if (s == 0)
            s = 0x2545F4914F6CDD1Dull;
        for (int i = 0; i < 4; ++i)
            next();
    }

    uint64_t next()
    {
        s ^= s >> 12;
        s ^= s << 25;
        s ^= s >> 27;
        return s * 0x2545F4914F6CDD1Dull;
    }

    double uniform() { return (double) (next() >> 11) * (1.0 / 9007199254740992.0); } // [0,1)
    bool chance (double p) { return uniform() < p; }
    int range (int lo, int hiInclusive) // inclusive
    {
        if (hiInclusive <= lo)
            return lo;
        return lo + (int) (uniform() * (double) (hiInclusive - lo + 1));
    }
    double between (double a, double b) { return a + (b - a) * uniform(); }

    static uint64_t mix (uint64_t z)
    {
        z += 0x9E3779B97F4A7C15ull;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }

    // stateless hash -> [0,1): used for deterministic per-event probability
    static double hash01 (uint64_t a, uint64_t b = 0, uint64_t c = 0)
    {
        const uint64_t h = mix (a ^ mix (b + 0x51ED27ull) ^ mix (c * 0x2545F491ull + 7));
        return (double) (h >> 11) * (1.0 / 9007199254740992.0);
    }

private:
    uint64_t s = 1;
};
} // namespace mdf
