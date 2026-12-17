// GeoSynth — armoniche sferiche reali, 7° ordine, ACN / SN3D, senza fase di Condon-Shortley (AmbiX).
// Rif.: Nachbar et al. 2011 (AmbiX); Zotter & Frank 2019. Vedi BIBLIOGRAFIA A1, A2.
#pragma once
#include <cmath>
#include <algorithm>

namespace geo {

constexpr int kOrder = 7;
constexpr int kNumSH = (kOrder + 1) * (kOrder + 1);   // 64

// Direzione come vettore unitario nel riferimento dell'ascoltatore: x = davanti, y = sinistra, z = alto.
// out[acn], acn = n(n+1) + m
inline void shSN3D(double x, double y, double z, float* out)
{
    const double ce  = std::sqrt(std::max(0.0, 1.0 - z * z));   // cos(elevazione)
    const double phi = std::atan2(y, x);                          // azimuth, positivo a sinistra

    // Legendre associati P[n][m] senza fase di Condon-Shortley, argomento sin(el) = z
    double P[kOrder + 1][kOrder + 1] = {};
    for (int m = 0; m <= kOrder; ++m) {
        double pmm = 1.0;
        for (int k = 1; k <= m; ++k) pmm *= (2.0 * k - 1.0) * ce;
        P[m][m] = pmm;
        if (m + 1 <= kOrder) P[m + 1][m] = z * (2.0 * m + 1.0) * pmm;
        for (int n = m + 2; n <= kOrder; ++n)
            P[n][m] = ((2.0 * n - 1.0) * z * P[n - 1][m] - (n + m - 1.0) * P[n - 2][m]) / (n - m);
    }

    for (int n = 0; n <= kOrder; ++n)
        for (int m = -n; m <= n; ++m) {
            const int am = m < 0 ? -m : m;
            double ratio = 1.0;                                   // (n-|m|)! / (n+|m|)!
            for (int k = n - am + 1; k <= n + am; ++k) ratio /= k;
            const double N = std::sqrt((am == 0 ? 1.0 : 2.0) * ratio);
            const double trig = m > 0 ? std::cos(m * phi) : (m < 0 ? std::sin(am * phi) : 1.0);
            out[n * n + n + m] = (float)(N * P[n][am] * trig);
        }
}

} // namespace geo
