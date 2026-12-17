// GeoSynth — griglia di Goldberg GP(3,0): 92 celle (80 esagoni + 12 pentagoni).
// Centri = vertici della geodesica icosaedrica di frequenza 3 (duale). Rif.: Goldberg 1937 (BIBLIOGRAFIA B1).
// Cella 0 = esagono centrato sul frontale (x = davanti). La griglia è solidale con l'ascoltatore.
#pragma once
#include <vector>
#include <array>
#include <cmath>
#include <algorithm>
#include <numeric>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace geo {

struct V3 { double x = 0, y = 0, z = 0; };
inline V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline V3 operator-(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline V3 operator*(V3 a, double s) { return { a.x * s, a.y * s, a.z * s }; }
inline double dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
inline double len(V3 a) { return std::sqrt(dot(a, a)); }
inline V3 normalize(V3 a) { return a * (1.0 / len(a)); }
inline double angle(V3 a, V3 b) { return std::acos(std::clamp(dot(a, b), -1.0, 1.0)); }
// Rodrigues: rotazione di v attorno all'asse unitario k
inline V3 rotateAxis(V3 v, V3 k, double a)
{
    const double c = std::cos(a), s = std::sin(a);
    return v * c + cross(k, v) * s + k * (dot(k, v) * (1.0 - c));
}

constexpr int kCells = 92;
constexpr int kMaxNeigh = 6;

struct Grid {
    V3  centre[kCells];
    int nNeigh[kCells] = {};
    int neigh[kCells][kMaxNeigh] = {};

    bool build()
    {
        const double ph = (1.0 + std::sqrt(5.0)) / 2.0;
        std::vector<V3> v = { {-1, ph, 0}, {1, ph, 0}, {-1, -ph, 0}, {1, -ph, 0},
                              {0, -1, ph}, {0, 1, ph}, {0, -1, -ph}, {0, 1, -ph},
                              {ph, 0, -1}, {ph, 0, 1}, {-ph, 0, -1}, {-ph, 0, 1} };
        for (auto& p : v) p = normalize(p);

        double e = 10.0;
        for (size_t i = 0; i < v.size(); ++i)
            for (size_t j = i + 1; j < v.size(); ++j) e = std::min(e, len(v[i] - v[j]));
        auto isEdge = [&](int a, int b) { return std::fabs(len(v[a] - v[b]) - e) < 1e-6; };

        std::vector<std::array<int, 3>> faces;
        for (int i = 0; i < 12; ++i)
            for (int j = i + 1; j < 12; ++j)
                for (int k = j + 1; k < 12; ++k)
                    if (isEdge(i, j) && isEdge(j, k) && isEdge(i, k)) faces.push_back({ i, j, k });
        if (faces.size() != 20) return false;

        std::vector<V3> pts;
        auto addPt = [&](V3 p) {
            p = normalize(p);
            for (const auto& q : pts) if (dot(p, q) > 1.0 - 1e-9) return;
            pts.push_back(p);
        };
        for (const auto& f : faces)
            for (int i = 0; i <= 3; ++i)
                for (int j = 0; j <= 3 - i; ++j) {
                    const int k = 3 - i - j;
                    addPt(v[f[0]] * i + v[f[1]] * j + v[f[2]] * k);
                }
        if ((int)pts.size() != kCells) return false;

        // il centro della faccia 0 (esagono) viene ruotato sul frontale
        const V3 fc = normalize(v[faces[0][0]] + v[faces[0][1]] + v[faces[0][2]]);
        const V3 ex { 1, 0, 0 };
        V3 ax = cross(fc, ex);
        const double s = len(ax);
        if (s > 1e-12) {
            ax = ax * (1.0 / s);
            const double a = std::atan2(s, dot(fc, ex));
            for (auto& p : pts) p = rotateAxis(p, ax, a);
        }

        // ordinamento deterministico: distanza angolare dal frontale, poi angolo attorno al frontale
        std::vector<int> idx(kCells);
        std::iota(idx.begin(), idx.end(), 0);
        auto key1 = [&](int i) { return std::lround(angle(pts[i], ex) * 1e6); };
        auto key2 = [&](int i) { return std::atan2(pts[i].z, pts[i].y); };
        std::sort(idx.begin(), idx.end(), [&](int a, int b) {
            const long ka = key1(a), kb = key1(b);
            return ka != kb ? ka < kb : key2(a) < key2(b);
        });
        for (int c = 0; c < kCells; ++c) centre[c] = pts[idx[c]];

        // adiacenza: vicine entro 1,3 × distanza minima
        double d0 = 10.0;
        for (int i = 0; i < kCells; ++i)
            for (int j = i + 1; j < kCells; ++j) d0 = std::min(d0, angle(centre[i], centre[j]));
        for (int i = 0; i < kCells; ++i) {
            int n = 0;
            for (int j = 0; j < kCells; ++j)
                if (j != i && angle(centre[i], centre[j]) < 1.3 * d0 && n < kMaxNeigh) neigh[i][n++] = j;
            nNeigh[i] = n;
        }
        return true;
    }
};

} // namespace geo
