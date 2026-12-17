// GeoSynth — parametri, in gerarchia: [G] globali → [L] locali → [T] temporali → [W] vento → [P] esecuzione (SPEC §0)
#pragma once

namespace geo {

enum ParamId {
    // [G] globali: generazione, regole, tipi e regioni, transizioni
    kSeed, kOctaves, kScale, kRough, kRidged, kSea, kRotAz, kRotEl, kInfluence, kCoherence, kChains, kCliffs, kRuleStrength, kBoundHill, kBoundMount, kBoundSummit,
    // [L] locali: quantità dei tipi, timbro per tipo/cella, regione, eccitatore
    kLandMass, kRelief, kContrast, kTilt, kPartials, kInharmonic, kPeakOct, kPeakThresh, kPeakRef, kFundamental, kBeating, kBeatCents, kClarity, kRingRadius, kBody, kBow, kBowSpeed, kMorphology, kFusion, kExciter, kPulseProb, kPulseRate, kPulseDecay, kPulseHard,
    // [T] temporali: evoluzione, erosione, smoothness
    kEvoMode, kEvoSpeed, kEvoTime, kEvoRate, kMorph, kDrift, kTectonics, kPlates, kErosion,
    // [W] vento: secondo strumento in parallelo al terreno (SPEC §5.2)
    kWindLevel, kWind, kWindLength, kWindSize, kWindTravel, kWindSpread, kWindTurb, kWindRate, kWindColour, kWindFollow,
    // [P] esecuzione: drone, note, inviluppo, modalità MIDI
    kDrone, kDroneHz, kGain, kMix, kAttack, kRelease, kDetune, kStrike, kListen, kFocus, kModeHold, kClusterRings, kRandomCount, kRandomRadius, kRidgeLength, kIsoWidth, kBandWidth, kBandAngle,
    kNumParams
};

struct ParamDef {
    const char* name; const char* symbol; const char* unit;
    float min, max, def;
    bool integer, log, boolean;
    bool terrain;   // true = richiede il ricalcolo del terreno nel worker
};

static const ParamDef kDefs[kNumParams] = {
    // name                 symbol       unit   min    max     def   int    log    bool   terrain
    // ---- [G] globali: generazione, regole, tipi e regioni, transizioni ----
    { "G: Seed",             "seed",      "",     0,   9999,     1,  true,  false, false, true  },
    { "G: Octaves",          "octaves",   "",     1,      8,     5,  true,  false, false, true  },
    { "G: Scale",            "scale",     "",  0.25f,     4,     2, false, true,  false, true  },
    { "G: Roughness",        "rough",     "",     0,      1,   0.5f, false, false, false, true  },
    { "G: Ridged",           "ridged",    "",     0,      1,   0.4f, false, false, false, true  },
    { "G: Sea Level",        "sea",       "",     0,  0.95f, 0.35f, false, false, false, true  },
    { "G: Rotate Az",        "rot_az",    "deg", -180,  180,     0, false, false, false, true  },
    { "G: Rotate El",        "rot_el",    "deg",  -90,   90,     0, false, false, false, true  },
    { "G: Noise Influence",  "rule_inf",  "",     0,      1,  0.5f, false, false, false, true  },
    { "G: Coherence",        "coher",     "",     0,      1,  0.6f, false, false, false, true  },
    { "G: Chains",           "chains",    "",     0,      1,  0.5f, false, false, false, true  },
    { "G: Cliffs",           "cliffs",    "",     0,      1,  0.3f, false, false, false, true  },
    { "G: Rule Strength",    "rule_str",  "",     0,      1,  0.5f, false, false, false, true  },
    { "G: Plain|Hill",       "b_hill",    "",     0,      1, 0.25f, false, false, false, true  },
    { "G: Hill|Mountain",    "b_mount",   "",     0,      1,  0.5f, false, false, false, true  },
    { "G: Mountain|Summit",  "b_summit",  "",     0,      1,  0.8f, false, false, false, true  },
    // ---- [L] locali: quantità dei tipi, timbro per tipo/cella, regione, eccitatore ----
    { "L: Land Mass",        "land",      "",     0,      1,  0.7f, false, false, false, true  },
    { "L: Relief",           "relief",    "",     0,      1,  0.5f, false, false, false, true  },
    { "L: Height Contrast",  "contrast",  "",   0.5f,     4,     2, false, true,  false, true  },
    { "L: Slope->Tilt",      "tilt",      "",     0,      1,  0.7f, false, false, false, true  },
    { "L: Partials",         "partials",  "",     1,     32,    16,  true,  false, false, true  },
    { "L: Inharmonic",       "inharm",    "",     0,      1,     0,  true,  false, true,  true  },
    { "L: Peak Octaves",     "peak_oct",  "oct", 0.5f,    6,     3, false, false, false, true  },
    { "L: Peak Threshold",   "peak_thr",  "",     0,   0.2f, 0.02f, false, false, false, true  },
    { "L: Peak Centre",      "peak_ref",  "",     0,      1,     0, false, false, false, true  },
    { "L: Fundamental",      "fund",      "",     0,      1,     0, false, false, false, true  },
    { "L: Beating",          "beating",   "",     0,      1,  0.5f, false, false, false, true  },
    { "L: Beat Detune",      "beat_ct",   "ct",   0,     40,     8, false, false, false, true  },
    { "L: Clarity Curve",    "clarity",   "",  0.25f,     4,     1, false, true,  false, false },
    { "L: Ring Radius",      "ring_r",    "",   0.05f,    1,  0.5f, false, false, false, true  },
    { "L: Body",             "body",      "",     0,      1, 0.15f, false, false, false, false },   // wavetable diretta (colore)
    { "L: Bow",              "bow",       "",     0,      1,  0.5f, false, false, false, false },   // droni: 0 intonato (BLIT), 1 strofinato
    { "L: Bow Speed",        "bow_speed", "Hz",   5,    500,    60, false, true,  false, false },   // velocità dell'archetto sull'anello
    { "L: Morphology",       "morph_res", "",     0,      1,  0.5f, false, false, false, true  },   // modi della superficie vs picchi (SPEC §5.4)
    { "L: Region Fusion",    "fusion",    "",     0,      1,  0.6f, false, false, false, true  },
    { "L: Exciter",          "exciter",   "",     0,      2,     0,  true,  false, false, true  },   // 0 Continuous, 1 Pulse, 2 Random
    { "L: Pulse Probability","pulse_p",   "",     0,      1,  0.5f, false, false, false, true  },
    { "L: Pulse Rate",       "pulse_hz",  "Hz", 0.05f,   20,  0.5f, false, true,  false, false },   // colpi per regione
    { "L: Pulse Decay",      "pulse_dec", "s",  0.02f,    4,  0.5f, false, true,  false, false },
    { "L: Pulse Hardness",   "pulse_hard","ms", 0.2f,    30,     1, false, true,  false, false },   // durata del martelletto
    // ---- [T] temporali: evoluzione, erosione, smoothness ----
    { "T: Evo Clock",        "evo_mode",  "",     0,      2,     0,  true,  false, false, false },   // 0 Live, 1 Project, 2 Manual
    { "T: Evo Speed",        "evo_speed", "x",    0,     10,     0, false, false, false, false },   // 0 = congelato
    { "T: Evo Time",         "evo_time",  "s",    0,   3600,     0, false, false, false, false },   // tau in Manual
    { "T: Evo Update",       "evo_rate",  "Hz",   1,     30,    10, false, false, false, false },
    { "T: Smoothness",       "morph",     "s",  0.05f,   10,   1.5f, false, true,  false, false },   // glide delle parziali
    { "T: Drift",            "drift",     "",     0,      1,  0.3f, false, false, false, true  },
    { "T: Tectonics",        "tecton",    "",     0,      1,  0.5f, false, false, false, true  },
    { "T: Plates",           "plates",    "",     2,     16,     7,  true,  false, false, true  },
    { "T: Erosion",          "erosion",   "",     0,      1,  0.3f, false, false, false, true  },
    // ---- [W] vento: fondo + raffiche che nascono, viaggiano e muoiono; il terreno modula solo lentamente ----
    { "W: Calm",             "wind_lvl",  "",     0,      1,  0.2f, false, false, false, false },   // fondo rispetto al picco delle raffiche (non è un volume)
    { "W: Gustiness",        "wind",      "",     0,      1,  0.5f, false, false, false, false },   // tasso di nascita (2 raffiche/s a 1)
    { "W: Gust Length",      "wind_len",  "s",  0.5f,    20,     4, false, true,  false, false },   // vita media della raffica
    { "W: Gust Size",        "wind_size", "deg", 10,     90,    35, false, false, false, false },   // larghezza sulla sfera
    { "W: Travel",           "wind_trav", "deg/s",-90,   90,    15, false, false, false, false },   // velocità del vento zonale (segno = verso)
    { "W: Spread",           "wind_spr",  "",     0,      1,  0.3f, false, false, false, false },   // deviazione dalla direzione zonale
    { "W: Turbulence",       "wind_turb", "",     0,      1,  0.3f, false, false, false, false },   // fluttuazione lenta per cella
    { "W: Turb Rate",        "wind_rate", "Hz", 0.02f,    2,  0.3f, false, true,  false, false },
    { "W: Colour",           "wind_col",  "oct",  -2,     2,     0, false, false, false, false },   // sposta il centro spettrale
    { "W: Terrain Follow",   "wind_fol",  "s",  0.5f,    30,     6, false, true,  false, false },   // glide di esposizione/colore dal terreno
    // ---- [P] esecuzione: drone, note, inviluppo, modalità MIDI ----
    { "P: Drone",            "drone",     "",     0,      1,     0,  true,  false, true,  false },
    { "P: Drone Freq",       "drone_hz",  "Hz",  20,   2000,   110, false, true,  false, false },
    { "P: Gain",             "gain",      "dB", -60,     12,     0, false, false, false, false },   // volume generale (terreno + vento)
    { "P: Mix",              "mix",       "",     0,      1,  0.5f, false, false, false, false },   // 0 = solo terreno, 1 = solo vento
    { "P: Attack",           "attack",    "ms",   1,   5000,    30, false, true,  false, false },
    { "P: Release",          "release",   "ms",   1,  10000,   400, false, true,  false, false },
    { "P: Detune",           "detune",    "ct",   0,     30,     8, false, false, false, false },
    { "P: Strike",           "strike",    "",     0,      1,  0.3f, false, false, false, false },
    { "P: Listen",           "listen",    "",     0,      2,     0,  true,  false, false, false },   // 0 Global (selezione MIDI), 1 Region, 2 Cell
    { "P: Focus Cell",       "focus",     "",     0,     91,     0,  true,  false, false, false },   // cella scelta col mouse (e la sua regione)
    { "P: Mode Hold",        "mode_hold", "",     0,      1,     0,  true,  false, true,  false },
    { "P: Cluster Rings",    "cl_rings",  "",     1,      5,     1,  true,  false, false, false },
    { "P: Random Count",     "rnd_count", "",     1,     40,     8,  true,  false, false, false },
    { "P: Random Radius",    "rnd_rad",   "deg", 10,    180,    90, false, false, false, false },
    { "P: Ridge Length",     "ridge_len", "",     2,     30,     8,  true,  false, false, false },
    { "P: Isoline Width",    "iso_w",     "",  0.01f,  0.5f,  0.1f, false, false, false, false },
    { "P: Band Width",       "band_w",    "deg",  5,     60,    15, false, false, false, false },
    { "P: Band Angle",       "band_ang",  "deg", -90,    90,     0, false, false, false, false },
};

} // namespace geo
