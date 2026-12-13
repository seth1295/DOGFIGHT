# DOGFIGHT shader sources

This is the canonical directory for editable HLSL shader code.

| Source | Consumer |
|---|---|
| `Ocean.hlsl` | DX12 ocean pass, compiled at game start |
| `Wake.hlsli` | MERIDIAN bow wave, wake, hull foam, prop wash (included by `Ocean.hlsl`) |
| `Spray.hlsl` | `src/ships/MeridianSprayRenderer.h` bow spray |
| `HorizonSky.hlsl` | DX12 horizon/sky pass (precompiled `hsky_vs.cso`, `hsky_ps.cso`) |
| `Hud.hlsl` | `src/main.cpp` HUD pipeline |
| `JetGeometry.hlsl` | `src/JetShowcase.h` aircraft geometry |
| `JetExhaust.hlsl` | `src/JetShowcase.h` plume pipeline |
| `JetCanopy.hlsl` | `src/JetShowcase.h` canopy glass |
| `Meridian.hlsl` | `src/ships/MeridianRenderer.h` ship mesh and wet hull band |

Build integration:
- CMake copies this source directory to `<Dogfight.exe directory>/shaders` on each Dogfight target build.
- Ocean, HUD, aircraft, exhaust, canopy, ship and spray shaders compile from those packaged source files when the game starts, using `src/ShaderLoader.h`.
- Horizon sky **still loads precompiled .cso files** (`hsky_vs.cso`, `hsky_ps.cso`). Rebuild those explicitly when editing sky HLSL. The old `build/ocean_*.cso` files are no longer used.
- Runtime shader paths are resolved relative to the executable, not the process working directory.
