/*
 * pleroma_palette.cpp -- HSV colormap + smooth LUT application.
 *
 * ARMISTICE Protocol // SOLUTOR // THE SOLVER
 */

#include "pleroma_palette.h"

#include <armistice/armistice_parallel.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>

namespace pleroma {

namespace {

constexpr int kMaxImageDimension = 16384;
constexpr size_t kMaxImagePixels = 64ULL * 1024ULL * 1024ULL;
constexpr int kMaxColormapEntries = 1 << 20;

bool renderCancelled(const std::atomic_bool *cancellation) noexcept {
    return cancellation != nullptr && cancellation->load(std::memory_order_relaxed);
}

bool checkedPixelCount(int width, int height, size_t &pixelCount) noexcept {
    if (width <= 0 || height <= 0 ||
        width > kMaxImageDimension || height > kMaxImageDimension) {
        return false;
    }
    const size_t w = static_cast<size_t>(width);
    const size_t h = static_cast<size_t>(height);
    if (w > std::numeric_limits<size_t>::max() / h) return false;
    pixelCount = w * h;
    return pixelCount <= kMaxImagePixels;
}

double finiteUnit(double value) noexcept {
    if (!std::isfinite(value)) return 0.0;
    return std::clamp(value, 0.0, 1.0);
}

} // namespace

/* HSV -> RGB, all in [0, 1]. */
static void hsvToRgb(double h, double s, double v,
                     double &r, double &g, double &b)
{
    h -= std::floor(h);  /* wrap to [0, 1) */
    const double i  = std::floor(h * 6.0);
    const double f  = h * 6.0 - i;
    const double p  = v * (1.0 - s);
    const double q  = v * (1.0 - f * s);
    const double t  = v * (1.0 - (1.0 - f) * s);
    const int ii = static_cast<int>(i) % 6;
    switch (ii) {
        case 0: r = v; g = t; b = p; break;
        case 1: r = q; g = v; b = p; break;
        case 2: r = p; g = v; b = t; break;
        case 3: r = p; g = q; b = v; break;
        case 4: r = t; g = p; b = v; break;
        case 5: r = v; g = p; b = q; break;
        default: r = 0; g = 0; b = 0; break;
    }
}

std::vector<float> buildColormap(int size, double hueShift, QColor background) {
    if (size < 2) size = 2;
    if (size > kMaxColormapEntries || !std::isfinite(hueShift) || !background.isValid()) {
        return {};
    }
    const size_t entries = static_cast<size_t>(size) + 1U;
    if (entries > std::numeric_limits<size_t>::max() / 4U) return {};
    std::vector<float> lut(entries * 4U, 0.0f);
    const double PI = 3.14159265358979323846;

    for (int i = 0; i < size; ++i) {
        const double t   = static_cast<double>(i) / std::max(size - 1, 1);
        const double hue = hueShift + t * 4.0;   /* wrapped in hsvToRgb */
        const double sat = 0.7 + 0.3 * std::sin(t * PI);
        const double val = 0.15 + 0.85 * t;
        double r, g, b;
        hsvToRgb(hue, sat, val, r, g, b);
        const size_t idx = static_cast<size_t>(i) * 4;
        lut[idx + 0] = static_cast<float>(r);
        lut[idx + 1] = static_cast<float>(g);
        lut[idx + 2] = static_cast<float>(b);
        lut[idx + 3] = 1.0f;
    }
    /* Background entry at index size */
    const size_t bg = static_cast<size_t>(size) * 4;
    lut[bg + 0] = background.redF();
    lut[bg + 1] = background.greenF();
    lut[bg + 2] = background.blueF();
    lut[bg + 3] = 1.0f;
    return lut;
}

QImage applyColormap(const std::vector<double> &escape,
                     int width, int height,
                     const std::vector<float> &lut,
                     int maxIter,
                     const std::atomic_bool *cancellation)
{
    size_t pixelCount = 0;
    if (!checkedPixelCount(width, height, pixelCount) ||
        maxIter <= 0 || escape.size() < pixelCount ||
        lut.size() < 12U || (lut.size() % 4U) != 0U ||
        lut.size() / 4U > static_cast<size_t>(std::numeric_limits<int>::max()) ||
        renderCancelled(cancellation)) {
        return {};
    }
    const int lutSize = static_cast<int>(lut.size() / 4U) - 1;
    if (lutSize < 2) return {};

    QImage img(width, height, QImage::Format_ARGB32);
    if (img.isNull()) return {};
    uchar *const imageBits = img.bits();
    const qsizetype stride = img.bytesPerLine();
    if (imageBits == nullptr || stride < static_cast<qsizetype>(width * 4)) return {};

    const size_t bgIdx = static_cast<size_t>(lutSize) * 4;
    const uint8_t bgR = static_cast<uint8_t>(finiteUnit(lut[bgIdx + 0]) * 255.0);
    const uint8_t bgG = static_cast<uint8_t>(finiteUnit(lut[bgIdx + 1]) * 255.0);
    const uint8_t bgB = static_cast<uint8_t>(finiteUnit(lut[bgIdx + 2]) * 255.0);
    const QRgb bgPix = qRgb(bgR, bgG, bgB);
    const double maxIterD = static_cast<double>(maxIter);

    armistice::parallel_for_dynamic(0, height, [&](int row) {
        if (renderCancelled(cancellation)) return;
        QRgb *const line = reinterpret_cast<QRgb*>(
            imageBits + static_cast<qsizetype>(row) * stride);
        for (int col = 0; col < width; ++col) {
            if (renderCancelled(cancellation)) return;
            const double val = escape[static_cast<size_t>(row) * static_cast<size_t>(width) +
                                      static_cast<size_t>(col)];
            if (!std::isfinite(val) || val >= maxIterD) {
                line[col] = bgPix;
                continue;
            }
            const double t = val / maxIterD * static_cast<double>(lutSize);
            int idx = 0;
            double frac = 0.0;
            if (t >= static_cast<double>(lutSize - 1)) {
                idx = lutSize - 2;
                frac = 1.0;
            } else if (t > 0.0) {
                /* The range checks precede the conversion so a hostile
                   negative escape value cannot overflow the integer cast. */
                idx = static_cast<int>(t);
                frac = t - static_cast<double>(idx);
            }
            const size_t a = static_cast<size_t>(idx) * 4;
            const size_t b = a + 4;
            const double r = lut[a + 0] * (1.0 - frac) + lut[b + 0] * frac;
            const double g = lut[a + 1] * (1.0 - frac) + lut[b + 1] * frac;
            const double bC = lut[a + 2] * (1.0 - frac) + lut[b + 2] * frac;
            line[col] = qRgb(
                static_cast<int>(finiteUnit(r) * 255.0),
                static_cast<int>(finiteUnit(g) * 255.0),
                static_cast<int>(finiteUnit(bC) * 255.0)
            );
        }
    }, 4);
    if (renderCancelled(cancellation)) return {};
    return img;
}

} /* namespace pleroma */
