#pragma once
/*
 * pleroma_types.h -- Fractal type taxonomy + preset defaults.
 *
 * 27 presets across 5 families:
 *   AXIOM     -- Mandelbrot-family escape-time sets
 *   FRACTURA  -- fractured iterations (abs-value tricks)
 *   RADIX     -- root-finding (Newton, Nova)
 *   EXOTICA   -- exotic iteration systems (Phoenix, Magnet, Barnsley, Feather, Collatz)
 *   TRANSCENDENS -- logistic, memory, transcendental, and fractional powers
 *
 * Each preset carries its canonical (p1, p2, max_iter, hue_shift)
 * defaults and starting viewport. Param labels describe what the
 * two sliders mean for that preset (varies -- JULIA SEED RE/IM vs
 * CONSTANT RE/IM vs RELAXATION/DAMPING vs INERTIA RE/IM etc.).
 *
 * ARMISTICE Protocol // SOLUTOR // THE SOLVER
 * AUTHOR: Star Seeker
 */

#include <QString>
#include <cstdint>

namespace pleroma {

enum class FractalType : uint8_t {
    MANDELBROT           =  0,  /* Axiom */
    MULTIBROT_3          =  1,
    MULTIBROT_4          =  2,
    MULTIBROT_5          =  3,
    JULIA                =  4,
    MULTIJULIA_3         =  5,

    BURNING_SHIP         =  6,  /* Fractura */
    TRICORN              =  7,
    CELTIC               =  8,
    BUFFALO              =  9,
    PERP_MANDELBROT      = 10,
    PERP_BURNING_SHIP    = 11,

    NEWTON_Z3_MINUS_1    = 12,  /* Radix */
    NEWTON_Z4_MINUS_1    = 13,
    NOVA                 = 14,

    PHOENIX              = 15,  /* Exotica */
    MAGNET_I             = 16,
    MAGNET_II            = 17,
    BARNSLEY_I           = 18,
    BARNSLEY_II          = 19,
    BARNSLEY_III         = 20,
    FEATHER              = 21,
    COLLATZ              = 22,

    LAMBDA               = 23,  /* logistic in complex plane: lambda * z * (1-z) */
    MANOWAR              = 24,  /* two-step memory: z^2 + z_prev + c */
    MANDEL_SIN           = 25,  /* transcendental: sin(z) + c */
    GLYNN                = 26,  /* fractional exponent: z^1.5 + c */

    NUM_FRACTALS         = 27,
};

inline const char* fractalName(FractalType t) {
    switch (t) {
        case FractalType::MANDELBROT:        return "Mandelbrot";
        case FractalType::MULTIBROT_3:       return "Multibrot\xC2\xB3";       /* ³ */
        case FractalType::MULTIBROT_4:       return "Multibrot\xE2\x81\xB4";   /* ⁴ */
        case FractalType::MULTIBROT_5:       return "Multibrot\xE2\x81\xB5";   /* ⁵ */
        case FractalType::JULIA:             return "Julia";
        case FractalType::MULTIJULIA_3:      return "MultiJulia\xC2\xB3";
        case FractalType::BURNING_SHIP:      return "Burning Ship";
        case FractalType::TRICORN:           return "Tricorn";
        case FractalType::CELTIC:            return "Celtic";
        case FractalType::BUFFALO:           return "Buffalo";
        case FractalType::PERP_MANDELBROT:   return "Perp. Mandelbrot";
        case FractalType::PERP_BURNING_SHIP: return "Perp. Burning Ship";
        case FractalType::NEWTON_Z3_MINUS_1: return "Newton z\xC2\xB3-1";
        case FractalType::NEWTON_Z4_MINUS_1: return "Newton z\xE2\x81\xB4-1";
        case FractalType::NOVA:              return "Nova";
        case FractalType::PHOENIX:           return "Phoenix";
        case FractalType::MAGNET_I:          return "Magnet I";
        case FractalType::MAGNET_II:         return "Magnet II";
        case FractalType::BARNSLEY_I:        return "Barnsley I";
        case FractalType::BARNSLEY_II:       return "Barnsley II";
        case FractalType::BARNSLEY_III:      return "Barnsley III";
        case FractalType::FEATHER:           return "Feather";
        case FractalType::COLLATZ:           return "Collatz";
        case FractalType::LAMBDA:            return "Lambda";
        case FractalType::MANOWAR:           return "Manowar";
        case FractalType::MANDEL_SIN:        return "Mandel sin";
        case FractalType::GLYNN:             return "Glynn z^1.5";
        default:                             return "?";
    }
}

inline const char* fractalFamily(FractalType t) {
    const int i = static_cast<int>(t);
    if (i <=  5) return "Axiom";
    if (i <= 11) return "Fractura";
    if (i <= 14) return "Radix";
    if (i <= 22) return "Exotica";
    return "Transcendens";   /* new family: history + transcendental + fractional */
}

inline QString fractalDisplayName(FractalType t) {
    return QString("%1: %2").arg(fractalFamily(t)).arg(fractalName(t));
}

struct FractalPreset {
    double p1;
    double p2;
    int    maxIter;
    double hueShift;
    double xMin, xMax, yMin, yMax;   /* viewport */
    const char* paramLabel1;
    const char* paramLabel2;
};

/* Full preset table. Indexed by FractalType value 0..26.
   Values ported verbatim from Python pleroma.py PRESET_DEFAULTS +
   PRESET_VIEWPORTS + PARAM_LABELS. */
inline const FractalPreset& preset(FractalType t) {
    static const FractalPreset table[static_cast<int>(FractalType::NUM_FRACTALS)] = {
        /* 0  MANDELBROT        */ { 0.0,     0.0,    256, 0.00,  -2.5,  1.0, -1.25, 1.25,  "JULIA SEED RE", "JULIA SEED IM" },
        /* 1  MULTIBROT_3       */ { 0.0,     0.0,    256, 0.10,  -1.6,  1.6, -1.4,  1.4,   "JULIA SEED RE", "JULIA SEED IM" },
        /* 2  MULTIBROT_4       */ { 0.0,     0.0,    256, 0.20,  -1.5,  1.5, -1.3,  1.3,   "JULIA SEED RE", "JULIA SEED IM" },
        /* 3  MULTIBROT_5       */ { 0.0,     0.0,    256, 0.30,  -1.4,  1.4, -1.2,  1.2,   "JULIA SEED RE", "JULIA SEED IM" },
        /* 4  JULIA             */ { -0.7269, 0.1889, 256, 0.00,  -2.0,  2.0, -1.5,  1.5,   "CONSTANT RE",   "CONSTANT IM"   },
        /* 5  MULTIJULIA_3      */ { -0.5,    0.57,   256, 0.15,  -1.8,  1.8, -1.5,  1.5,   "CONSTANT RE",   "CONSTANT IM"   },
        /* 6  BURNING_SHIP      */ { 0.0,     0.0,    256, 0.33,  -2.5,  1.5, -2.0,  1.0,   "JULIA SEED RE", "JULIA SEED IM" },
        /* 7  TRICORN           */ { 0.0,     0.0,    256, 0.50,  -2.5,  1.0, -1.25, 1.25,  "JULIA SEED RE", "JULIA SEED IM" },
        /* 8  CELTIC            */ { 0.0,     0.0,    256, 0.60,  -2.5,  1.0, -1.25, 1.25,  "JULIA SEED RE", "JULIA SEED IM" },
        /* 9  BUFFALO           */ { 0.0,     0.0,    256, 0.45,  -2.5,  1.0, -1.25, 1.25,  "JULIA SEED RE", "JULIA SEED IM" },
        /* 10 PERP_MANDELBROT   */ { 0.0,     0.0,    256, 0.70,  -2.5,  1.0, -1.25, 1.25,  "JULIA SEED RE", "JULIA SEED IM" },
        /* 11 PERP_BURNING_SHIP */ { 0.0,     0.0,    256, 0.80,  -2.5,  1.5, -2.0,  1.0,   "JULIA SEED RE", "JULIA SEED IM" },
        /* 12 NEWTON_Z3         */ { 1.0,     0.0,    128, 0.66,  -3.0,  3.0, -3.0,  3.0,   "RELAXATION",    "DAMPING"       },
        /* 13 NEWTON_Z4         */ { 1.0,     0.0,    128, 0.75,  -3.0,  3.0, -3.0,  3.0,   "RELAXATION",    "DAMPING"       },
        /* 14 NOVA              */ { 1.0,     0.0,    256, 0.40,  -2.0,  2.0, -2.0,  2.0,   "RELAXATION",    "SEED OFFSET"   },
        /* 15 PHOENIX           */ { 0.5667, -0.5,    256, 0.55,  -2.0,  2.0, -1.5,  1.5,   "INERTIA RE",    "INERTIA IM"    },
        /* 16 MAGNET_I          */ { 0.0,     0.0,    256, 0.90,  -2.0,  4.0, -3.0,  3.0,   "JULIA SEED RE", "JULIA SEED IM" },
        /* 17 MAGNET_II         */ { 0.0,     0.0,    256, 0.85,   0.0,  3.0, -1.5,  1.5,   "JULIA SEED RE", "JULIA SEED IM" },
        /* 18 BARNSLEY_I        */ { 0.95,    0.80,   256, 0.25,  -2.0,  2.0, -2.0,  2.0,   "CONSTANT RE",   "CONSTANT IM"   },
        /* 19 BARNSLEY_II       */ { -0.6,    1.1,    256, 0.35,  -2.0,  2.0, -2.0,  2.0,   "CONSTANT RE",   "CONSTANT IM"   },
        /* 20 BARNSLEY_III      */ { 0.6,     1.1,    256, 0.42,  -2.0,  2.0, -2.0,  2.0,   "CONSTANT RE",   "CONSTANT IM"   },
        /* 21 FEATHER           */ { 0.0,     0.0,    256, 0.12,  -5.0,  5.0, -4.0,  4.0,   "JULIA SEED RE", "JULIA SEED IM" },
        /* 22 COLLATZ           */ { 0.0,     0.0,    128, 0.58,  -5.0,  5.0, -4.0,  4.0,   "JULIA SEED RE", "JULIA SEED IM" },
        /* 23 LAMBDA            */ { 0.0,     0.0,    256, 0.22,  -2.0,  3.0, -1.5,  1.5,   "JULIA SEED RE", "JULIA SEED IM" },
        /* 24 MANOWAR           */ { 0.0,     0.0,    256, 0.48,  -2.5,  1.5, -1.5,  1.5,   "JULIA SEED RE", "JULIA SEED IM" },
        /* 25 MANDEL_SIN        */ { 0.0,     0.0,    128, 0.15,  -3.0,  3.0, -2.5,  2.5,   "JULIA SEED RE", "JULIA SEED IM" },
        /* 26 GLYNN             */ { 0.0,     0.0,    256, 0.68,  -1.0,  0.2, -0.6,  0.6,   "JULIA SEED RE", "JULIA SEED IM" },
    };
    const int i = std::max(0, std::min(static_cast<int>(FractalType::NUM_FRACTALS) - 1,
                                       static_cast<int>(t)));
    return table[i];
}

} /* namespace pleroma */
