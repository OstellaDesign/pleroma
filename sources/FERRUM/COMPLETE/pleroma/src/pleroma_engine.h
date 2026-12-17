#pragma once
/*
 * pleroma_engine.h -- 27-way fractal iteration dispatcher + parallel
 * grid compute with optional supersampling anti-aliasing (SSAA).
 *
 * Ports pleroma.py _iterate_point + compute_fractal verbatim. The
 * iteration kernel is a single switch statement on FractalType; each
 * branch computes smooth escape-time for one point (cx, cy) with
 * preset parameters (p1, p2).
 *
 * ARMISTICE Protocol // SOLUTOR // THE SOLVER
 */

#include "pleroma_types.h"

#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace pleroma {

/* Compute smooth escape-time for a single point. Returns a double in
   [0, maxIter]: < maxIter means escaped, == maxIter means didn't. */
double iteratePoint(FractalType type,
                    double cx, double cy,
                    int maxIter, double p1, double p2,
                    const std::atomic_bool *cancellation = nullptr);

/* Compute a full escape-time grid for the given viewport. Returns a
   row-major height*width double vector. Uses the dependency-free ARMISTICE
   thread pool for row-parallel compute. SSAA: aaLevel > 1 averages
   aaLevel*aaLevel sub-samples per pixel (quadratic cost). A cancellation
   flag is polled inside both the grid and point-iteration loops. */
std::vector<double> computeFractal(FractalType type,
                                   double xMin, double xMax,
                                   double yMin, double yMax,
                                   int width, int height,
                                   int maxIter, double p1, double p2,
                                   int aaLevel = 1,
                                   const std::atomic_bool *cancellation = nullptr);

} /* namespace pleroma */
