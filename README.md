# PLEROMA

PLEROMA is a Windows studio for exploring **27 fractal types across five families**. Compare the basins of attraction in a Newton fractal, experiment with the previous-step term in Phoenix, or explore the folds of Burning Ship. Every type starts with its own viewport and two controls labeled for the equation you’re working with.

[Watch Pleroma in action](https://ostella.design/applications/pleroma/)

![Pleroma displaying a quartic Newton fractal beside its relaxation and damping controls](docs/images/pleroma-newton.png)

*Quartic Newton shows the basins of attraction for the four roots of z⁴ − 1. Studio capture from the portfolio walkthrough.*

## The fractal catalog

| Family | Built-in types |
| --- | --- |
| Axiom | Mandelbrot, Multibrot³, Multibrot⁴, Multibrot⁵, Julia, MultiJulia³ |
| Fractura | Burning Ship, Tricorn, Celtic, Buffalo, Perp. Mandelbrot, Perp. Burning Ship |
| Radix | Newton z³ − 1, Newton z⁴ − 1, Nova |
| Exotica | Phoenix, Magnet I, Magnet II, Barnsley I, Barnsley II, Barnsley III, Feather, Collatz |
| Transcendens | Lambda, Manowar, Mandel sin, Glynn z¹·⁵ |

Drag to pan and scroll to zoom around the pointer. Adjust the equation’s parameters, hue, and iteration limit as the viewport updates. Save the equation, parameter values, and viewport bounds in a JSON preset or export the resolved image as a PNG.

![Pleroma displaying a Phoenix fractal beside its real and imaginary inertia controls](docs/images/pleroma-phoenix.png)

*Phoenix uses both the current iterate and the previous one. Its controls change the real and imaginary inertia values. Studio capture from the portfolio walkthrough.*

[Fractal catalog and default parameters](sources/FERRUM/COMPLETE/pleroma/src/pleroma_types.h) · [Iteration kernels](sources/FERRUM/COMPLETE/pleroma/src/pleroma_engine.cpp)

## Run on Windows

Download `pleroma.exe` for Windows x64 from the [preview release](https://github.com/OstellaDesign/pleroma/releases/tag/v0.1.8). Open it from a writable folder and press **1** to enter the studio. The executable includes Qt and keeps its portable settings beside the app.

- Press **Enter** to render and **R** to reset the viewport.
- Press **Ctrl+S** to save a preset and **Ctrl+E** to export the current render.
- Press **F11** to maximize or restore the window. Drag the image to pan. The view updates as you drag and resolves when you release.

See the [build guide](build.md) for static Qt source, Windows build instructions, and tests.

## Gradus identity

**SOLUTOR · The Solver.** Pleroma belongs here because it makes the behavior of an equation visible. Explore where an iteration escapes or converges, then see how that result changes with the starting point and the parameters. [Explore the Gradus identities](https://github.com/OstellaDesign#gradus-identities)

## About this project

I’m a graphic designer by trade. I build software for fun in my spare time, and this is a hobby project I vibe-coded with AI assistance. I’m learning as I go, so expect the occasional bug or rough edge. Give it a try on your own setup before relying on it for important work. Bug reports and constructive feedback are welcome, and I’ll get to them as time allows.

Made by OstellaDesign. The first-party code uses [GPL-3.0-or-later](LICENSE). [Third-party notices](third_party/index.md)
