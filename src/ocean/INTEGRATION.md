# Infinite ocean for D3D12: integration notes (for the agent wiring this in)

Files: `../Shaders/Ocean.hlsl` (editable ocean shader), `../Shaders/HorizonSky.hlsl` (horizon sky shader), `OceanCPU.h` (cbuffer struct, waves, grid, LOD, culling, buoyancy).

## Assumptions - check these against the engine first
- Left-handed, Y up, units = metres.
- Camera-relative rendering for the ocean: `viewProj` = view with translation removed * projection.
- Row-major, row-vector matrices (DirectXMath `XMStoreFloat4x4`, **no transpose**).
- Linear HDR output. For a direct LDR back buffer compile with `-D OCEAN_TONEMAP`
  (it applies gamma itself, so use a UNORM RTV, not `_SRGB`).

## Compile
    dxc -T vs_6_0 -E VSMain ../Shaders/Ocean.hlsl     dxc -T ps_6_0 -E PSMain ../Shaders/Ocean.hlsl
    dxc -T vs_6_0 -E VSMain ../Shaders/HorizonSky.hlsl     dxc -T ps_6_0 -E PSMain ../Shaders/HorizonSky.hlsl

## Pipeline
- Root signature: one root CBV at b0 (visibility ALL), flag ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT.
- Input layout:
  - `{"POSITION",0,DXGI_FORMAT_R32G32_FLOAT,0,0,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0}`
  - `{"TILE",0,DXGI_FORMAT_R32G32B32A32_FLOAT,1,0,D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA,1}`
- Triangle list, R16 indices, cull back (FrontCounterClockwise = FALSE), depth test + write.
- Far plane >= 16000 m. Reversed-Z is fine (flip the compare, and set z = 0 in `VSSky`).
- Sky pass (optional): draw 3 vertices first, no vertex buffer, depth off, cull none.

## Startup
    ocean::Waves waves; waves.Generate(12.0f /*wind m/s*/, 3.6f /*wind angle rad*/, 1.0f /*height*/);
    ocean::BuildGrid(verts, indices);   // upload once to default heap

## Every frame
    ocean::OceanCB cb{};                       // fill all fields, see defaults below
    cb.cameraHeight  = float(camY - seaLevel);
    cb.waveOrigin[0] = ocean::WrapOrigin(camX);   // camX/Z: keep as double in the game
    cb.waveOrigin[1] = ocean::WrapOrigin(camZ);
    waves.Fill(timeSeconds, cb.waves);            // time as double
    ocean::SelectTiles(camX, camY - seaLevel, camZ, tiles,
                       ocean::Frustum{cb.viewProj, cb.cameraHeight});
    // upload cb + tiles to per-frame upload buffers
    cmd->DrawIndexedInstanced(indexCount, (UINT)tiles.size(), 0, 0, 0);

Size the instance buffer for 2048 tiles (32 KB per frame in flight).

## Default look (used for the preview)
| field | value |
|---|---|
| sunDir | normalise(0.25, 0.28, 0.93) |
| sunColor | 4.0, 3.3, 2.5 |
| deepColor | 0.004, 0.022, 0.036 |
| scatterColor | 0.02, 0.20, 0.18 |
| choppiness | 0.85 (keep <= 1) |
| roughness | 0.08 |
| fogDensity | 0.00025 |
| foamThreshold / foamStrength | 0.55 / 3.5 (higher threshold = more foam) |

camRight = right * tan(fovY/2) * aspect, camUp = up * tan(fovY/2), camForward = forward (sky only).

Rough sea preset: Generate(18, angle, 1.5), choppiness 1.0, foamThreshold 0.72.

## Rules when changing it
- `kWaves`, `kGeoWaves`, `kGrid` must match the `#define`s in the HLSL.
- `kLodRange = 4` is baked into the VS morph (6*size .. 8*size). Change both or cracks appear.
- Wave vectors must stay integer multiples of 2*pi/2048, or the water jumps when the origin wraps.
- `Generate` changes waves instantly. For weather transitions, blend between two sets' amplitudes.
- Buoyancy: `waves.Height(x, z, time, choppiness)` returns height relative to sea level.

## Not included yet
Underwater view, scene/object reflections, refraction, shorelines/depth fade, wakes,
environment cubemap (replace `OceanSky`), motion vectors for TAA/upscalers.

## Performance (not measured on a GPU)
Cost is mainly the PS loop (up to 48 waves per pixel) and vertex count. To cut it: lower
`OCEAN_WAVES`/`kWaves`, or bake the short waves into a scrolling normal map.

## Testing status
HLSL compiled through glslang's HLSL front end and rendered via OpenGL (software).
**Not yet compiled with DXC/FXC and not yet run in D3D12.** First check: compile with DXC.
