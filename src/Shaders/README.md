# DOGFIGHT shader sources

This is the canonical directory for editable HLSL shader code.

| Source | Consumer |
|---|---|
| `Ocean.hlsl` | DX12 ocean pass (precompiled `ocean_vs.cso`, `ocean_ps.cso`) |
| `HorizonSky.hlsl` | DX12 horizon/sky pass (precompiled `hsky_vs.cso`, `hsky_ps.cso`) |
| `Hud.hlsl` | `src/main.cpp` HUD pipeline |
| `JetGeometry.hlsl` | `src/JetShowcase.h` aircraft geometry |
| `JetExhaust.hlsl` | `src/JetShowcase.h` plume pipeline |
| `JetCanopy.hlsl` | `src/JetShowcase.h` canopy glass |
| `Meridian.hlsl` | `src/ships/MeridianRenderer.h` ship mesh |

Build integration:
- CMake copies this source directory to `<Dogfight.exe directory>/shaders` on each Dogfight target build.
- HUD, aircraft, exhaust, canopy and ship shaders compile from those packaged source files when the game starts, using `src/ShaderLoader.h`.
- Ocean and horizon sky **currently load existing precompiled .cso files** from the same runtime directory. Editing their .hlsl source alone does not regenerate .cso yet; rebuild those binaries explicitly when editing ocean or sky HLSL.
- Runtime shader paths are resolved relative to the executable, not the process working directory.

No shader calculations, lighting values or visual effects were intentionally changed during this source relocation.
