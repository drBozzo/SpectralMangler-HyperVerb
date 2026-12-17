// GeoSynth — override per cella (SPEC §10.1): timbro, eccitatore, mute e solo.
// Salvati nello stato del plugin come testo: "c:morph:bow:body:decay:exc:mute:solo;" solo per le celle non di default.
#pragma once
#include <string>
#include <cstdio>
#include <cstdlib>
#include "Grid.h"

namespace geo {

struct CellOverride {
    float morph = 0.f, bow = 0.f, body = 0.f;   // offset sommati ai valori globali (−1…+1, poi limitati a 0…1)
    float decay = 0.f;                          // Pulse Decay × 2^(2·decay): ±2 ottave
    int   exc = 0;                              // 0 = come il globale, 1 = continuo, 2 = impulsivo
    bool  mute = false, solo = false;
    bool isDefault() const { return morph == 0.f && bow == 0.f && body == 0.f && decay == 0.f && exc == 0 && !mute && !solo; }
    bool timbral() const { return morph != 0.f || bow != 0.f || body != 0.f || decay != 0.f || exc != 0; }
};

inline std::string serializeOverrides(const CellOverride* ov)
{
    std::string s;
    char buf[96];
    for (int c = 0; c < kCells; ++c) {
        const CellOverride& o = ov[c];
        if (o.isDefault()) continue;
        std::snprintf(buf, sizeof buf, "%d:%.3f:%.3f:%.3f:%.3f:%d:%d:%d;", c, o.morph, o.bow, o.body, o.decay, o.exc, (int)o.mute, (int)o.solo);
        s += buf;
    }
    return s;
}

inline void parseOverrides(const char* str, CellOverride* ov)
{
    for (int c = 0; c < kCells; ++c) ov[c] = CellOverride {};
    if (str == nullptr) return;
    const char* p = str;
    while (*p) {
        char* e = nullptr;
        const long c = std::strtol(p, &e, 10);
        if (e == p || *e != ':') break;
        CellOverride o;
        float f[4]; long iv[3];
        p = e + 1;
        bool ok = true;
        for (int k = 0; k < 4 && ok; ++k) { f[k] = std::strtof(p, &e); ok = e != p && *e == ':'; p = e + 1; }
        for (int k = 0; k < 3 && ok; ++k) { iv[k] = std::strtol(p, &e, 10); ok = e != p && (*e == ':' || *e == ';'); p = e + 1; }
        if (!ok) break;
        o.morph = f[0]; o.bow = f[1]; o.body = f[2]; o.decay = f[3];
        o.exc = (int)iv[0]; o.mute = iv[1] != 0; o.solo = iv[2] != 0;
        if (c >= 0 && c < kCells) ov[c] = o;
    }
}

} // namespace geo
