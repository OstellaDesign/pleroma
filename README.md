<a href="https://github.com/OstellaDesign/OstellaDesign/blob/main/gradus/solutor.md"><img src="https://raw.githubusercontent.com/OstellaDesign/OstellaDesign/main/assets/gradus/solutor.png" width="72" height="72" alt="SOLUTOR · The Solver" align="right"></a>

# PLEROMA

Pleroma is a Windows studio for exploring **27 fractal types across five families**. Compare the basins of attraction in a Newton fractal, experiment with the previous-step term in Phoenix, or explore the folds of Burning Ship. Every type starts with its own viewport and two controls labeled for the equation you’re working with.

**[Download Pleroma for Windows x64](https://github.com/OstellaDesign/pleroma/releases/latest/download/pleroma.exe)** · [Release notes, source, and checksums](https://github.com/OstellaDesign/pleroma/releases/latest)

[Watch Pleroma in action](https://ostella.design/applications/pleroma/)

![Pleroma displaying a quartic Newton fractal beside its relaxation and damping controls](docs/images/pleroma-newton.png)

*Quartic Newton shows the basins of attraction for the four roots of z⁴ − 1. Studio capture from the portfolio walkthrough.*

## Run on Windows

Save `pleroma.exe` in a writable folder and open it. Press **1** to enter the studio. The executable includes Qt and keeps its settings beside the app.

The executable is unsigned. To check your download, run `Get-FileHash .\pleroma.exe -Algorithm SHA256` in PowerShell from the download folder and compare the result with [SHA256SUMS.txt](https://github.com/OstellaDesign/pleroma/releases/latest/download/SHA256SUMS.txt).

- Press **Enter** to render and **R** to reset the viewport.
- Press **Ctrl+S** to save a preset and **Ctrl+E** to export the current render.
- Press **F11** to maximize or restore the window. Drag the image to pan. The view updates as you drag and resolves when you release.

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

## Build from source

See the [Windows build guide](build.md) for dependencies, compilation, and tests.

## Gradus identity

**[SOLUTOR](https://github.com/OstellaDesign/OstellaDesign/blob/main/gradus/solutor.md) · The Solver.** Pleroma shows how a change in the starting point can make an iteration escape or converge.

## About this project

I’m a graphic designer who builds software as a hobby with AI assistance. Try it on your own setup before relying on it for important work. Bug reports and constructive feedback are welcome.

Made by **OstellaDesign**. First-party code is available under [GPL-3.0-or-later](LICENSE). [Third-party notices](third_party/index.md)
