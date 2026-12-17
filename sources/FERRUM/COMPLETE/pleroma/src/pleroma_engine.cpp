/*
 * pleroma_engine.cpp -- 27 fractal iteration kernels ported from
 * flower.py _iterate_point, line-by-line. Each kernel is a
 * case in a switch statement on FractalType; all return smooth escape
 * time as a double. The parallel grid compute uses the ARMISTICE worker
 * pool with optional SSAA and cooperative cancellation.
 *
 * Sacred constants (from armistice_bootstrap):
 *   F_FERRITE, H_DECAY, PHI_GOLDEN not used here -- pleroma is pure
 *   complex-plane math. Parameters are (p1, p2) per preset.
 *
 * ARMISTICE Protocol // SOLUTOR // THE SOLVER
 * AUTHOR: Star Seeker
 */

#include "pleroma_engine.h"

#include <armistice/armistice_parallel.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace pleroma {

namespace {

constexpr int kMaxGridDimension = 16384;
constexpr size_t kMaxGridPixels = 64ULL * 1024ULL * 1024ULL;

bool renderCancelled(const std::atomic_bool *cancellation) noexcept {
    return cancellation != nullptr && cancellation->load(std::memory_order_relaxed);
}

bool validGridGeometry(int width, int height, size_t &pixelCount) noexcept {
    if (width <= 0 || height <= 0 ||
        width > kMaxGridDimension || height > kMaxGridDimension) {
        return false;
    }
    const size_t w = static_cast<size_t>(width);
    const size_t h = static_cast<size_t>(height);
    if (w > std::numeric_limits<size_t>::max() / h) {
        return false;
    }
    pixelCount = w * h;
    return pixelCount <= kMaxGridPixels;
}

} // namespace

/* Smooth escape-time coloring (eliminates integer banding).
   log_power = log(degree) for a z^degree iteration. */
static inline double smoothEscape(int i, double zx2_plus_zy2, double logPower) {
    if (zx2_plus_zy2 <= 1.0) return std::max(static_cast<double>(i), 0.0);
    const double logLog = std::log(std::log(std::sqrt(zx2_plus_zy2)));
    return std::max(static_cast<double>(i) + 1.0 - logLog / logPower, 0.0);
}

double iteratePoint(FractalType type,
                    double cx, double cy,
                    int maxIter, double p1, double p2,
                    const std::atomic_bool *cancellation)
{
    if (maxIter <= 0 || renderCancelled(cancellation)) {
        return static_cast<double>(std::max(maxIter, 0));
    }
    switch (type) {

    /* ==================================================================
     * AXIOM -- Mandelbrot family
     * ================================================================== */

    case FractalType::MANDELBROT: {
        double zx, zy, crx, cry;
        if (p1 == 0.0 && p2 == 0.0) {
            zx = 0.0; zy = 0.0; crx = cx; cry = cy;
        } else {
            zx = cx; zy = cy; crx = p1; cry = p2;
        }
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double zx2 = zx * zx, zy2 = zy * zy;
            if (zx2 + zy2 > 256.0) return smoothEscape(i, zx2 + zy2, std::log(2.0));
            zy = 2.0 * zx * zy + cry;
            zx = zx2 - zy2 + crx;
        }
        return static_cast<double>(maxIter);
    }

    case FractalType::MULTIBROT_3: {
        double zx, zy, crx, cry;
        if (p1 == 0.0 && p2 == 0.0) { zx = 0; zy = 0; crx = cx; cry = cy; }
        else { zx = cx; zy = cy; crx = p1; cry = p2; }
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double r2 = zx * zx + zy * zy;
            if (r2 > 256.0) return smoothEscape(i, r2, std::log(3.0));
            const double zx2 = zx * zx, zy2 = zy * zy;
            const double nx = zx * zx2 - 3.0 * zx * zy2 + crx;
            const double ny = 3.0 * zx2 * zy - zy * zy2 + cry;
            zx = nx; zy = ny;
        }
        return static_cast<double>(maxIter);
    }

    case FractalType::MULTIBROT_4: {
        double zx, zy, crx, cry;
        if (p1 == 0.0 && p2 == 0.0) { zx = 0; zy = 0; crx = cx; cry = cy; }
        else { zx = cx; zy = cy; crx = p1; cry = p2; }
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double r2 = zx * zx + zy * zy;
            if (r2 > 256.0) return smoothEscape(i, r2, std::log(4.0));
            const double zx2 = zx * zx, zy2 = zy * zy;
            const double ax = zx2 - zy2;
            const double ay = 2.0 * zx * zy;
            const double nx = ax * ax - ay * ay + crx;
            const double ny = 2.0 * ax * ay + cry;
            zx = nx; zy = ny;
        }
        return static_cast<double>(maxIter);
    }

    case FractalType::MULTIBROT_5: {
        double zx, zy, crx, cry;
        if (p1 == 0.0 && p2 == 0.0) { zx = 0; zy = 0; crx = cx; cry = cy; }
        else { zx = cx; zy = cy; crx = p1; cry = p2; }
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double r2 = zx * zx + zy * zy;
            if (r2 > 256.0) return smoothEscape(i, r2, std::log(5.0));
            const double r = std::sqrt(r2);
            const double theta = std::atan2(zy, zx);
            const double r5 = r * r * r * r * r;
            const double nx = r5 * std::cos(5.0 * theta) + crx;
            const double ny = r5 * std::sin(5.0 * theta) + cry;
            zx = nx; zy = ny;
        }
        return static_cast<double>(maxIter);
    }

    case FractalType::JULIA: {
        double zx = cx, zy = cy;
        const double crx = p1, cry = p2;
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double zx2 = zx * zx, zy2 = zy * zy;
            if (zx2 + zy2 > 256.0) return smoothEscape(i, zx2 + zy2, std::log(2.0));
            zy = 2.0 * zx * zy + cry;
            zx = zx2 - zy2 + crx;
        }
        return static_cast<double>(maxIter);
    }

    case FractalType::MULTIJULIA_3: {
        double zx = cx, zy = cy;
        const double crx = p1, cry = p2;
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double r2 = zx * zx + zy * zy;
            if (r2 > 256.0) return smoothEscape(i, r2, std::log(3.0));
            const double zx2 = zx * zx, zy2 = zy * zy;
            const double nx = zx * zx2 - 3.0 * zx * zy2 + crx;
            const double ny = 3.0 * zx2 * zy - zy * zy2 + cry;
            zx = nx; zy = ny;
        }
        return static_cast<double>(maxIter);
    }

    /* ==================================================================
     * FRACTURA -- fractured iterations (abs-value tricks)
     * ================================================================== */

    case FractalType::BURNING_SHIP: {
        double zx, zy, crx, cry;
        if (p1 == 0.0 && p2 == 0.0) { zx = 0; zy = 0; crx = cx; cry = cy; }
        else { zx = cx; zy = cy; crx = p1; cry = p2; }
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double zx2 = zx * zx, zy2 = zy * zy;
            if (zx2 + zy2 > 256.0) return smoothEscape(i, zx2 + zy2, std::log(2.0));
            zy = std::fabs(2.0 * zx * zy) + cry;
            zx = zx2 - zy2 + crx;
        }
        return static_cast<double>(maxIter);
    }

    case FractalType::TRICORN: {
        double zx, zy, crx, cry;
        if (p1 == 0.0 && p2 == 0.0) { zx = 0; zy = 0; crx = cx; cry = cy; }
        else { zx = cx; zy = cy; crx = p1; cry = p2; }
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double zx2 = zx * zx, zy2 = zy * zy;
            if (zx2 + zy2 > 256.0) return smoothEscape(i, zx2 + zy2, std::log(2.0));
            zy = -2.0 * zx * zy + cry;   /* conjugate */
            zx = zx2 - zy2 + crx;
        }
        return static_cast<double>(maxIter);
    }

    case FractalType::CELTIC: {
        double zx, zy, crx, cry;
        if (p1 == 0.0 && p2 == 0.0) { zx = 0; zy = 0; crx = cx; cry = cy; }
        else { zx = cx; zy = cy; crx = p1; cry = p2; }
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double zx2 = zx * zx, zy2 = zy * zy;
            if (zx2 + zy2 > 256.0) return smoothEscape(i, zx2 + zy2, std::log(2.0));
            const double zyNew = 2.0 * zx * zy + cry;
            zx = std::fabs(zx2 - zy2) + crx;
            zy = zyNew;
        }
        return static_cast<double>(maxIter);
    }

    case FractalType::BUFFALO: {
        double zx, zy, crx, cry;
        if (p1 == 0.0 && p2 == 0.0) { zx = 0; zy = 0; crx = cx; cry = cy; }
        else { zx = cx; zy = cy; crx = p1; cry = p2; }
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double zx2 = zx * zx, zy2 = zy * zy;
            if (zx2 + zy2 > 256.0) return smoothEscape(i, zx2 + zy2, std::log(2.0));
            zy = std::fabs(2.0 * zx * zy) + cry;
            zx = std::fabs(zx2 - zy2) + crx;
        }
        return static_cast<double>(maxIter);
    }

    case FractalType::PERP_MANDELBROT: {
        double zx, zy, crx, cry;
        if (p1 == 0.0 && p2 == 0.0) { zx = 0; zy = 0; crx = cx; cry = cy; }
        else { zx = cx; zy = cy; crx = p1; cry = p2; }
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double zx2 = zx * zx, zy2 = zy * zy;
            if (zx2 + zy2 > 256.0) return smoothEscape(i, zx2 + zy2, std::log(2.0));
            zy = -2.0 * std::fabs(zx) * zy + cry;
            zx = zx2 - zy2 + crx;
        }
        return static_cast<double>(maxIter);
    }

    case FractalType::PERP_BURNING_SHIP: {
        double zx, zy, crx, cry;
        if (p1 == 0.0 && p2 == 0.0) { zx = 0; zy = 0; crx = cx; cry = cy; }
        else { zx = cx; zy = cy; crx = p1; cry = p2; }
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double zx2 = zx * zx, zy2 = zy * zy;
            if (zx2 + zy2 > 256.0) return smoothEscape(i, zx2 + zy2, std::log(2.0));
            zy = 2.0 * zx * std::fabs(zy) + cry;
            zx = zx2 - zy2 + crx;
        }
        return static_cast<double>(maxIter);
    }

    /* ==================================================================
     * RADIX -- Newton / Nova (root-finding)
     * ================================================================== */

    case FractalType::NEWTON_Z3_MINUS_1: {
        double zx = cx, zy = cy;
        const double relax = (p1 != 0.0) ? p1 : 1.0;
        const double damp = p2;
        const double tol = 1e-6;
        const double r1x = 1.0,  r1y = 0.0;
        const double r2x = -0.5, r2y = 0.8660254037844386;
        const double r3x = -0.5, r3y = -0.8660254037844386;
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double zx2 = zx * zx, zy2 = zy * zy;
            const double z2x = zx2 - zy2, z2y = 2.0 * zx * zy;
            const double z3x = z2x * zx - z2y * zy;
            const double z3y = z2x * zy + z2y * zx;
            const double fx = z3x - 1.0, fy = z3y;
            const double fpx = 3.0 * z2x, fpy = 3.0 * z2y;
            const double denom = fpx * fpx + fpy * fpy;
            if (denom < 1e-20) break;
            const double nx = (fx * fpx + fy * fpy) / denom;
            const double ny = (fy * fpx - fx * fpy) / denom;
            zx -= relax * nx + damp * ny;
            zy -= relax * ny - damp * nx;
            if ((zx - r1x) * (zx - r1x) + (zy - r1y) * (zy - r1y) < tol)
                return static_cast<double>(i);
            if ((zx - r2x) * (zx - r2x) + (zy - r2y) * (zy - r2y) < tol)
                return static_cast<double>(i) + static_cast<double>(maxIter) * 0.333;
            if ((zx - r3x) * (zx - r3x) + (zy - r3y) * (zy - r3y) < tol)
                return static_cast<double>(i) + static_cast<double>(maxIter) * 0.667;
        }
        return static_cast<double>(maxIter);
    }

    case FractalType::NEWTON_Z4_MINUS_1: {
        double zx = cx, zy = cy;
        const double relax = (p1 != 0.0) ? p1 : 1.0;
        const double damp = p2;
        const double tol = 1e-6;
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double zx2 = zx * zx, zy2 = zy * zy;
            const double r2 = zx2 + zy2;
            if (r2 < 1e-20) break;
            const double z2x = zx2 - zy2, z2y = 2.0 * zx * zy;
            const double z4x = z2x * z2x - z2y * z2y;
            const double z4y = 2.0 * z2x * z2y;
            const double fx = z4x - 1.0, fy = z4y;
            const double z3x = z2x * zx - z2y * zy;
            const double z3y = z2x * zy + z2y * zx;
            const double fpx = 4.0 * z3x, fpy = 4.0 * z3y;
            const double denom = fpx * fpx + fpy * fpy;
            if (denom < 1e-20) break;
            const double nx = (fx * fpx + fy * fpy) / denom;
            const double ny = (fy * fpx - fx * fpy) / denom;
            zx -= relax * nx + damp * ny;
            zy -= relax * ny - damp * nx;
            if ((zx - 1.0) * (zx - 1.0) + zy * zy < tol)
                return static_cast<double>(i);
            if ((zx + 1.0) * (zx + 1.0) + zy * zy < tol)
                return static_cast<double>(i) + static_cast<double>(maxIter) * 0.25;
            if (zx * zx + (zy - 1.0) * (zy - 1.0) < tol)
                return static_cast<double>(i) + static_cast<double>(maxIter) * 0.5;
            if (zx * zx + (zy + 1.0) * (zy + 1.0) < tol)
                return static_cast<double>(i) + static_cast<double>(maxIter) * 0.75;
        }
        return static_cast<double>(maxIter);
    }

    case FractalType::NOVA: {
        double zx = cx, zy = cy;
        const double relax = (p1 != 0.0) ? p1 : 1.0;
        const double seedRe = p2;
        const double tol = 1e-6;
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double zx2 = zx * zx, zy2 = zy * zy;
            const double z2x = zx2 - zy2, z2y = 2.0 * zx * zy;
            const double z3x = z2x * zx - z2y * zy;
            const double z3y = z2x * zy + z2y * zx;
            const double fx = z3x - 1.0, fy = z3y;
            const double fpx = 3.0 * z2x, fpy = 3.0 * z2y;
            const double denom = fpx * fpx + fpy * fpy;
            if (denom < 1e-20) break;
            const double nx = (fx * fpx + fy * fpy) / denom;
            const double ny = (fy * fpx - fx * fpy) / denom;
            zx = zx - relax * nx + cx + seedRe;
            zy = zy - relax * ny + cy;
            const double r2 = zx * zx + zy * zy;
            if (r2 > 256.0) return smoothEscape(i, r2, std::log(2.0));
            if (nx * nx + ny * ny < tol) return static_cast<double>(i);
        }
        return static_cast<double>(maxIter);
    }

    /* ==================================================================
     * EXOTICA
     * ================================================================== */

    case FractalType::PHOENIX: {
        double zx = cx, zy = cy;
        double zxPrev = 0.0, zyPrev = 0.0;
        const double pr = p1, pi = p2;
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double zx2 = zx * zx, zy2 = zy * zy;
            if (zx2 + zy2 > 256.0) return smoothEscape(i, zx2 + zy2, std::log(2.0));
            const double nx = zx2 - zy2 + cx + pr * zxPrev - pi * zyPrev;
            const double ny = 2.0 * zx * zy + cy + pr * zyPrev + pi * zxPrev;
            zxPrev = zx; zyPrev = zy;
            zx = nx; zy = ny;
        }
        return static_cast<double>(maxIter);
    }

    case FractalType::MAGNET_I: {
        double zx, zy, crx, cry;
        if (p1 == 0.0 && p2 == 0.0) { zx = 0; zy = 0; crx = cx; cry = cy; }
        else { zx = cx; zy = cy; crx = p1; cry = p2; }
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double zx2 = zx * zx, zy2 = zy * zy;
            if (zx2 + zy2 > 10000.0) return smoothEscape(i, zx2 + zy2, std::log(2.0));
            if ((zx - 1.0) * (zx - 1.0) + zy * zy < 1e-10)
                return static_cast<double>(maxIter);
            const double numX = zx2 - zy2 + crx - 1.0;
            const double numY = 2.0 * zx * zy + cry;
            const double denX = 2.0 * zx + crx - 2.0;
            const double denY = 2.0 * zy + cry;
            const double denom = denX * denX + denY * denY;
            if (denom < 1e-20) break;
            const double qx = (numX * denX + numY * denY) / denom;
            const double qy = (numY * denX - numX * denY) / denom;
            zx = qx * qx - qy * qy;
            zy = 2.0 * qx * qy;
        }
        return static_cast<double>(maxIter);
    }

    case FractalType::MAGNET_II: {
        double zx, zy, crx, cry;
        if (p1 == 0.0 && p2 == 0.0) { zx = 0; zy = 0; crx = cx; cry = cy; }
        else { zx = cx; zy = cy; crx = p1; cry = p2; }
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double zx2 = zx * zx, zy2 = zy * zy;
            if (zx2 + zy2 > 10000.0) return smoothEscape(i, zx2 + zy2, std::log(2.0));
            if ((zx - 1.0) * (zx - 1.0) + zy * zy < 1e-10)
                return static_cast<double>(maxIter);
            const double z3x = zx * zx2 - 3.0 * zx * zy2;
            const double z3y = 3.0 * zx2 * zy - zy * zy2;
            const double cm1x = crx - 1.0, cm1y = cry;
            const double cm2x = crx - 2.0, cm2y = cry;
            const double t1x = 3.0 * (cm1x * zx - cm1y * zy);
            const double t1y = 3.0 * (cm1x * zy + cm1y * zx);
            const double t2x = cm1x * cm2x - cm1y * cm2y;
            const double t2y = cm1x * cm2y + cm1y * cm2x;
            const double numX = z3x + t1x + t2x;
            const double numY = z3y + t1y + t2y;
            const double d1x = 3.0 * (zx2 - zy2);
            const double d1y = 3.0 * 2.0 * zx * zy;
            const double d2x = 3.0 * (cm2x * zx - cm2y * zy);
            const double d2y = 3.0 * (cm2x * zy + cm2y * zx);
            const double denX = d1x + d2x + t2x + 1.0;
            const double denY = d1y + d2y + t2y;
            const double denom = denX * denX + denY * denY;
            if (denom < 1e-20) break;
            const double qx = (numX * denX + numY * denY) / denom;
            const double qy = (numY * denX - numX * denY) / denom;
            zx = qx * qx - qy * qy;
            zy = 2.0 * qx * qy;
        }
        return static_cast<double>(maxIter);
    }

    case FractalType::BARNSLEY_I: {
        double zx = cx, zy = cy;
        double crx = p1, cry = p2;
        if (crx == 0.0 && cry == 0.0) { crx = 0.6; cry = 1.1; }
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double r2 = zx * zx + zy * zy;
            if (r2 > 256.0) return smoothEscape(i, r2, std::log(2.0));
            double nx, ny;
            if (zx >= 0.0) {
                nx = (zx - 1.0) * crx - zy * cry;
                ny = (zx - 1.0) * cry + zy * crx;
            } else {
                nx = (zx + 1.0) * crx - zy * cry;
                ny = (zx + 1.0) * cry + zy * crx;
            }
            zx = nx; zy = ny;
        }
        return static_cast<double>(maxIter);
    }

    case FractalType::BARNSLEY_II: {
        double zx = cx, zy = cy;
        double crx = p1, cry = p2;
        if (crx == 0.0 && cry == 0.0) { crx = 0.6; cry = 1.1; }
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double r2 = zx * zx + zy * zy;
            if (r2 > 256.0) return smoothEscape(i, r2, std::log(2.0));
            double nx, ny;
            if (zx * cry + zy * crx >= 0.0) {
                nx = (zx - 1.0) * crx - zy * cry;
                ny = (zx - 1.0) * cry + zy * crx;
            } else {
                nx = (zx + 1.0) * crx - zy * cry;
                ny = (zx + 1.0) * cry + zy * crx;
            }
            zx = nx; zy = ny;
        }
        return static_cast<double>(maxIter);
    }

    case FractalType::BARNSLEY_III: {
        double zx = cx, zy = cy;
        double crx = p1, cry = p2;
        if (crx == 0.0 && cry == 0.0) { crx = 0.6; cry = 1.1; }
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double r2 = zx * zx + zy * zy;
            if (r2 > 256.0) return smoothEscape(i, r2, std::log(2.0));
            double nx, ny;
            if (zx > 0.0) {
                nx = zx * zx - zy * zy - 1.0;
                ny = 2.0 * zx * zy;
            } else {
                nx = zx * zx - zy * zy - 1.0 + crx * zx;
                ny = 2.0 * zx * zy + cry * zx;
            }
            zx = nx; zy = ny;
        }
        return static_cast<double>(maxIter);
    }

    case FractalType::FEATHER: {
        double zx, zy, crx, cry;
        if (p1 == 0.0 && p2 == 0.0) { zx = 0; zy = 0; crx = cx; cry = cy; }
        else { zx = cx; zy = cy; crx = p1; cry = p2; }
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double zx2 = zx * zx, zy2 = zy * zy;
            const double r2 = zx2 + zy2;
            if (r2 > 256.0) return smoothEscape(i, r2, std::log(3.0));
            const double z3x = zx * zx2 - 3.0 * zx * zy2;
            const double z3y = 3.0 * zx2 * zy - zy * zy2;
            const double dx = zx2 - zy2 + 1.0;
            const double dy = 2.0 * zx * zy;
            const double denom = dx * dx + dy * dy;
            if (denom < 1e-20) break;
            const double nx = (z3x * dx + z3y * dy) / denom + crx;
            const double ny = (z3y * dx - z3x * dy) / denom + cry;
            zx = nx; zy = ny;
        }
        return static_cast<double>(maxIter);
    }

    case FractalType::COLLATZ: {
        double zx, zy, crx, cry;
        if (p1 == 0.0 && p2 == 0.0) { zx = cx; zy = cy; crx = 0.0; cry = 0.0; }
        else { zx = cx; zy = cy; crx = p1; cry = p2; }
        const double PI = 3.14159265358979323846;
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double r2 = zx * zx + zy * zy;
            if (r2 > 10000.0) return smoothEscape(i, r2, std::log(2.0));
            /* cos(πz): cos(πx)cosh(πy) - i·sin(πx)sinh(πy) */
            const double cpx = std::cos(PI * zx) * std::cosh(PI * zy);
            const double cpy = -std::sin(PI * zx) * std::sinh(PI * zy);
            const double t5x = 2.0 + 5.0 * zx;
            const double t5y = 5.0 * zy;
            const double pcx = t5x * cpx - t5y * cpy;
            const double pcy = t5x * cpy + t5y * cpx;
            const double t7x = 2.0 + 7.0 * zx;
            const double t7y = 7.0 * zy;
            const double nx = 0.25 * (t7x - pcx) + crx;
            const double ny = 0.25 * (t7y - pcy) + cry;
            zx = nx; zy = ny;
        }
        return static_cast<double>(maxIter);
    }

    /* ===== TRANSCENDENS ============================================
     * LAMBDA: logistic in the complex plane.  z_{n+1} = l * z * (1 - z)
     * Critical point z0 = 1/2 (Mandelbrot-style scan over lambda).
     * Julia-style: start z = (cx, cy), lambda = (p1, p2). */
    case FractalType::LAMBDA: {
        double zx, zy, lrx, lry;
        if (p1 == 0.0 && p2 == 0.0) {
            zx = 0.5; zy = 0.0; lrx = cx; lry = cy;
        } else {
            zx = cx; zy = cy; lrx = p1; lry = p2;
        }
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double r2 = zx * zx + zy * zy;
            if (r2 > 256.0) return smoothEscape(i, r2, std::log(2.0));
            /* one_minus_z = 1 - z */
            const double ox = 1.0 - zx;
            const double oy = -zy;
            /* z * (1 - z) */
            const double ax = zx * ox - zy * oy;
            const double ay = zx * oy + zy * ox;
            /* lambda * (z * (1 - z)) */
            zx = lrx * ax - lry * ay;
            zy = lrx * ay + lry * ax;
        }
        return static_cast<double>(maxIter);
    }

    /* MANOWAR: two-step memory kernel.
     *   z_{n+1} = z_n^2 + z_{n-1} + c
     * Characteristic looped filaments; c-plane scan produces a
     * "buddha-like" crawling shape with tri-lobed offspring. */
    case FractalType::MANOWAR: {
        double zx, zy, crx, cry;
        double px, py;   /* previous step */
        if (p1 == 0.0 && p2 == 0.0) {
            zx = cx; zy = cy; crx = cx; cry = cy;
            px = cx; py = cy;
        } else {
            zx = cx; zy = cy; crx = p1; cry = p2;
            px = cx; py = cy;
        }
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double r2 = zx * zx + zy * zy;
            if (r2 > 256.0) return smoothEscape(i, r2, std::log(2.0));
            const double nx = zx * zx - zy * zy + px + crx;
            const double ny = 2.0 * zx * zy + py + cry;
            px = zx; py = zy;
            zx = nx; zy = ny;
        }
        return static_cast<double>(maxIter);
    }

    /* MANDEL_SIN: transcendental kernel.
     *   z_{n+1} = sin(z_n) + c
     * sin(x + iy) = sin(x) cosh(y) + i cos(x) sinh(y)
     * Needs a much larger bailout -- sinh grows exponentially. */
    case FractalType::MANDEL_SIN: {
        double zx, zy, crx, cry;
        if (p1 == 0.0 && p2 == 0.0) { zx = cx; zy = cy; crx = cx; cry = cy; }
        else { zx = cx; zy = cy; crx = p1; cry = p2; }
        const double BAIL = 50.0;
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            if (std::fabs(zy) > BAIL) return smoothEscape(i, zy * zy, std::log(2.0));
            const double sx =  std::sin(zx) * std::cosh(zy);
            const double sy =  std::cos(zx) * std::sinh(zy);
            zx = sx + crx;
            zy = sy + cry;
        }
        return static_cast<double>(maxIter);
    }

    /* GLYNN: fractional-exponent Mandelbrot.
     *   z_{n+1} = z_n^1.5 + c
     * Polar form so the non-integer power is exact. For the classic
     * Glynn shape, set (p1, p2) near (-0.2, 0). */
    case FractalType::GLYNN: {
        double zx, zy, crx, cry;
        if (p1 == 0.0 && p2 == 0.0) { zx = 0.0; zy = 0.0; crx = cx; cry = cy; }
        else { zx = cx; zy = cy; crx = p1; cry = p2; }
        const double EXP = 1.5;
        for (int i = 0; i < maxIter && !renderCancelled(cancellation); ++i) {
            const double r2 = zx * zx + zy * zy;
            if (r2 > 256.0) return smoothEscape(i, r2, std::log(EXP));
            const double r = std::sqrt(r2);
            const double theta = std::atan2(zy, zx);
            const double rp = std::pow(r, EXP);
            zx = rp * std::cos(EXP * theta) + crx;
            zy = rp * std::sin(EXP * theta) + cry;
        }
        return static_cast<double>(maxIter);
    }

    default:
        return static_cast<double>(maxIter);
    }
}

std::vector<double> computeFractal(FractalType type,
                                   double xMin, double xMax,
                                   double yMin, double yMax,
                                   int width, int height,
                                   int maxIter, double p1, double p2,
                                   int aaLevel,
                                   const std::atomic_bool *cancellation)
{
    size_t pixelCount = 0;
    const double xSpan = xMax - xMin;
    const double ySpan = yMax - yMin;
    if (!validGridGeometry(width, height, pixelCount) ||
        maxIter <= 0 || aaLevel <= 0 || aaLevel > 16 ||
        !std::isfinite(xMin) || !std::isfinite(xMax) ||
        !std::isfinite(yMin) || !std::isfinite(yMax) ||
        !std::isfinite(p1) || !std::isfinite(p2) ||
        !(xMin < xMax) || !(yMin < yMax) ||
        !std::isfinite(xSpan) || !std::isfinite(ySpan) ||
        std::fabs(xSpan) > std::numeric_limits<double>::max() /
                               static_cast<double>(width) ||
        std::fabs(ySpan) > std::numeric_limits<double>::max() /
                               static_cast<double>(height) ||
        renderCancelled(cancellation)) {
        return {};
    }

    std::vector<double> result(pixelCount);
    const double sampleCount = static_cast<double>(aaLevel) * static_cast<double>(aaLevel);
    const double invAA2 = 1.0 / sampleCount;

    armistice::parallel_for_dynamic(0, height, [&](int row) {
        if (renderCancelled(cancellation)) return;
        for (int col = 0; col < width; ++col) {
            if (renderCancelled(cancellation)) return;
            double total = 0.0;
            for (int sy = 0; sy < aaLevel; ++sy) {
                if (renderCancelled(cancellation)) return;
                for (int sx = 0; sx < aaLevel; ++sx) {
                    if (renderCancelled(cancellation)) return;
                    const double subRow = row + (sy + 0.5) / aaLevel;
                    const double subCol = col + (sx + 0.5) / aaLevel;
                    const double cy = yMin + ySpan * subRow / height;
                    const double cx = xMin + xSpan * subCol / width;
                    total += iteratePoint(type, cx, cy, maxIter, p1, p2, cancellation);
                }
            }
            result[static_cast<size_t>(row) * static_cast<size_t>(width) +
                   static_cast<size_t>(col)] = total * invAA2;
        }
    }, 8);
    if (renderCancelled(cancellation)) return {};
    return result;
}

} /* namespace pleroma */
