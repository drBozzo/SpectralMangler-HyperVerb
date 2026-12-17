// GeoSynth — Perlin "improved noise" 3D con seed deterministico.
// Rif.: Perlin 1985, 2002 (BIBLIOGRAFIA C1, C2). Permutazione mescolata con splitmix64 (riproducibile).
#pragma once
#include <cstdint>
#include <cmath>

namespace geo {

inline uint64_t splitmix64(uint64_t& s)
{
    uint64_t z = (s += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

class Perlin3 {
public:
    explicit Perlin3(uint32_t seed = 0) { reseed(seed); }

    void reseed(uint32_t seed)
    {
        int p[256];
        for (int i = 0; i < 256; ++i) p[i] = i;
        uint64_t s = (uint64_t)seed * 0x9E3779B97F4A7C15ull + 1;
        for (int i = 255; i > 0; --i) {
            const int j = (int)(splitmix64(s) % (uint64_t)(i + 1));
            const int t = p[i]; p[i] = p[j]; p[j] = t;
        }
        for (int i = 0; i < 512; ++i) perm[i] = p[i & 255];
    }

    // valore circa in [-1, 1]
    double operator()(double x, double y, double z) const
    {
        const double fx = std::floor(x), fy = std::floor(y), fz = std::floor(z);
        const int X = (int)fx & 255, Y = (int)fy & 255, Z = (int)fz & 255;
        x -= fx; y -= fy; z -= fz;
        const double u = fade(x), v = fade(y), w = fade(z);
        const int A = perm[X] + Y, AA = perm[A] + Z, AB = perm[A + 1] + Z;
        const int B = perm[X + 1] + Y, BA = perm[B] + Z, BB = perm[B + 1] + Z;
        return lerp(w,
            lerp(v, lerp(u, grad(perm[AA], x, y, z),         grad(perm[BA], x - 1, y, z)),
                    lerp(u, grad(perm[AB], x, y - 1, z),     grad(perm[BB], x - 1, y - 1, z))),
            lerp(v, lerp(u, grad(perm[AA + 1], x, y, z - 1), grad(perm[BA + 1], x - 1, y, z - 1)),
                    lerp(u, grad(perm[AB + 1], x, y - 1, z - 1), grad(perm[BB + 1], x - 1, y - 1, z - 1))));
    }

private:
    int perm[512];
    static double fade(double t) { return t * t * t * (t * (t * 6 - 15) + 10); }   // 6t⁵-15t⁴+10t³
    static double lerp(double t, double a, double b) { return a + t * (b - a); }
    static double grad(int h, double x, double y, double z)
    {
        h &= 15;
        const double u = h < 8 ? x : y;
        const double v = h < 4 ? y : (h == 12 || h == 14 ? x : z);
        return ((h & 1) ? -u : u) + ((h & 2) ? -v : v);
    }
};

} // namespace geo
