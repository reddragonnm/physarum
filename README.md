# Physarum (Slime Mold Simulation)

A GPU-accelerated Physarum polycephalum simulation written in C++ using the SDL3 GPU API and Metal compute shaders on macOS.

## Demo

![Physarum demo](demo/output.gif)

If your viewer doesn't render the video inline, you can open it at [`demo/output.mp4`](demo/output.mp4).

## What it does

- Runs 3,000,000 autonomous agents at 60 FPS entirely on the GPU via compute shaders.
- Uses three-sensor steering: each agent samples the trail map ahead, left, and right (`sensorAngleSpacing = 30°`, `sensorOffsetDst = 35 px`, 3×3 area) and steers toward the strongest pheromone concentration, using a hash-based pseudo-random value as a tie-breaker.
- Handles trail diffusion and evaporation in a second compute pass (`processTrail`) with a 3×3 box blur across two ping-pong textures (`texA` and `texB`) to avoid read/write race conditions.
- Skips the graphics pipeline entirely—the final trail texture is copied straight to the swapchain using `SDL_BlitGPUTexture`.
- Spawns agents uniformly inside a 300 px radius circle around the centre of the 1280×720 canvas, all initially facing inward.
- Starts and pauses with the Space key.
- Logs average frame time and FPS every 120 frames via `SDL_Log`.

## Performance

- Increasing the `main0` threadgroup size from `16×1×1` to `256×1×1` (matching Apple Silicon's 32-thread SIMD-group width with fewer wasted lanes and less scheduling overhead) lets the simulation run 3,000,000 agents smoothly at 60 FPS with the exact same parameters.
- At 8,000,000 agents, both `128` and `256` threads per group run at ~23 FPS as the kernel becomes memory-bandwidth bound from the 27 texture reads per agent.

## How it works

### Host (`main.cpp`)

Uses SDL3 with `SDL_MAIN_USE_CALLBACKS` (`SDL_AppInit`, `SDL_AppIterate`, `SDL_AppEvent`, `SDL_AppQuit`) targeting the Metal backend (`SDL_GPU_SHADERFORMAT_MSL`). On startup it uploads the initial agent array into a read/write GPU storage buffer via a transfer buffer, and creates two 1280×720 `R8G8B8A8_UNORM` textures (`texA` and `texB`).

Each active frame dispatches both compute pipelines, blits the output texture to the resizable window, and swaps `texA` and `texB`.

### Compute shaders (`shaders/compute.metal`)

- `main0` (threadcount `256×1×1`): handles sensing, steering, movement, boundary clamping with a random bounce, and depositing trails onto `texA`.
- `processTrail` (threadcount `8×8×1`): reads `texA`, computes a 3×3 box blur, blends with `mix()` using `diffuseSpeed * deltaTime`, subtracts `evaporateSpeed * deltaTime`, and writes to `texB`.

## Current parameters

| Parameter            | Value        | Description                                |
| :------------------- | :----------- | :----------------------------------------- |
| Resolution           | `1280 × 720` | Simulation texture and default window size |
| `numAgents`          | `3,000,000`  | Total number of simulated agents           |
| `computeThreads`     | `256`        | Threads per group for the agent pass       |
| `agentCircleSize`    | `300.0f`     | Initial spawn circle radius                |
| `moveSpeed`          | `50.0f`      | Movement speed in pixels/sec               |
| `turnSpeed`          | `15.0f`      | Steering turn rate multiplier              |
| `sensorAngleSpacing` | `30°`        | Angle offset for left and right sensors    |
| `sensorOffsetDst`    | `35.0f`      | Distance ahead to sample the trail map     |
| `sensorSize`         | `1`          | Sensor sampling radius (3×3 grid)          |
| `diffuseSpeed`       | `3.0f`       | Blur blend rate                            |
| `evaporateSpeed`     | `0.5f`       | Trail decay rate per second                |

## Controls

- `Space` — start or pause the simulation
- Close window — quit

## Requirements and running

- macOS (Metal backend)
- SDL3
- A C++20 compiler (for designated initializers)

Make sure `shaders/compute.metal` is in the working directory you launch the executable from:

```bash
./physarum
```

## Credits

Inspired by Sebastian Lague's video [Coding Adventure: Ant and Slime Simulations](https://www.youtube.com/watch?v=X-iSQQgOd1A), and based on the original paper by Jeff Jones (2010), "Characteristics of pattern formation and evolution in approximations of Physarum transport networks", _Artificial Life_, 16(2), 127–153.
