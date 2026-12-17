#pragma once
/*
 * pleroma_palette.h -- HSV colormap + smooth LUT application.
 *
 * Ports pleroma.py build_colormap + apply_colormap. The colormap is a
 * 257-entry RGBA LUT where entries 0..255 sweep HSV(hue+4t, sat, val)
 * for smooth rainbow-to-indigo gradients, and entry 256 is the
 * Stygian void background for points that didn't escape.
 *
 * ARMISTICE Protocol // SOLUTOR // THE SOLVER
 */

#include <QColor>
#include <QImage>
#include <atomic>
#include <cstdint>
#include <vector>

namespace pleroma {

/* Build an RGBA float LUT of (size + 1) entries. Entries 0..size-1 map
   a parameter t in [0, 1] to HSV((hueShift + 4t) mod 1, 0.7 + 0.3 sin(πt),
   0.15 + 0.85 t). Entry `size` is the background color for non-escaped
   points. */
std::vector<float> buildColormap(int size, double hueShift, QColor background);

/* Apply the LUT to an escape-time grid (row-major, widthxheight) with
   smooth interpolation between adjacent LUT entries. Returns a QImage
   in Format_ARGB32 ready for canvas display. The optional cancellation flag
   is polled during row-parallel publication. Invalid geometry returns a null
   image without allocating. */
QImage applyColormap(const std::vector<double> &escape,
                     int width, int height,
                     const std::vector<float> &lut,
                     int maxIter,
                     const std::atomic_bool *cancellation = nullptr);

} /* namespace pleroma */
