<div align="center">

# Marrow

**Layered voxel body destruction on a physically based OpenGL 4.6 renderer, written in modern C++.**

[![Build](https://github.com/s-seetoh/marrow-voxel-destruction/actions/workflows/build.yml/badge.svg)](https://github.com/s-seetoh/marrow-voxel-destruction/actions/workflows/build.yml)
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)
![OpenGL 4.6](https://img.shields.io/badge/OpenGL-4.6-5586A4?logo=opengl&logoColor=white)
![CMake](https://img.shields.io/badge/CMake-3.24%2B-064F8C?logo=cmake&logoColor=white)
![Platform](https://img.shields.io/badge/platform-Windows-0078D6)

**[Download for Windows](https://github.com/s-seetoh/marrow-voxel-destruction/releases/latest)**

<img src="docs/demo-destruction.gif" alt="A voxel zombie walks in, takes a 7.62 to the stomach, loses its lower leg to a .50 BMG, falls and crawls toward the camera" width="800">

</div>

Marrow simulates gunshot damage through a voxel body built in layers: skin, muscle, a skeleton modelled bone by bone, and the organs it protects. Each round carries its caliber's real-world muzzle energy and spends it voxel by voxel, so a 9mm often stops inside the body while a .50 BMG goes straight through and can take a limb with it. Damage feeds a per-zone health model with fractures, internal bleeding, dismemberment, ragdoll physics and crawling. Underneath runs a deferred PBR renderer with shadows, image-based lighting, HDR bloom and dynamic point lights.

## Contents

- [Demos](#demos)
- [Highlights](#highlights)
- [How it works](#how-it-works)
  - [Rendering pipeline](#rendering-pipeline)
  - [The body](#the-body)
  - [Ballistics](#ballistics)
  - [Health and damage](#health-and-damage)
- [Getting started](#getting-started)
- [Controls](#controls)
- [Debug tools](#debug-tools)
- [Testing](#testing)
- [Project structure](#project-structure)
- [Built with](#built-with)
- [References](#references)
- [Acknowledgements](#acknowledgements)

## Demos

### Dismemberment in slow motion

<p align="center"><img src="docs/demo-slowmo.gif" alt="Slow-motion tracers, then a .50 BMG tearing an arm away in a spray of blood" width="800"></p>

Bullets with high enough caliber dismember a limb.

### Body layers

<p align="center"><img src="docs/demo-layers.gif" alt="The camera circles the zombie while skin, muscle and organs are stripped away to the skeleton" width="800"></p>

Different layers of the body such as the skin, muscle, organs and skeleton have different physics behavior.

### Dynamic lighting

<p align="center"><img src="docs/demo-lighting.gif" alt="At dusk, muzzle flashes and tracers light the floor and the zombie" width="800"></p>

At dusk, each muzzle flash and tracer is a point light on the floor and the zombie.
## Highlights
### Destruction

- Voxel body (2×2 voxels per skin pixel) with skin, muscle, an anatomical skeleton and organs; cut faces show the layer underneath
- Projectiles at real muzzle velocity with gravity drop, walking the voxel grid and losing energy per layer
- Bone fractures that throw fragments onward, causing internal bleeding even when the round stops
- Per-zone health with blacked-out parts, damage spill-over and bleed-out
- Dismemberment, debris chunks as physics bodies, and swing-twist ragdolls with anatomical joint limits
- A zombie that walks, limps on a blacked-out leg, and crawls on its arms after it falls

### Rendering

- Deferred shading with up to 64 dynamic point lights (muzzle flash, sparks, tracers, glowing eye)
- Cook-Torrance PBR with image-based lighting (split-sum: irradiance, prefiltered specular, BRDF LUT)
- Shadow mapping with slope-scaled bias and 3×3 PCF
- HDR pipeline with physically based bloom, exposure, ACES tone mapping and FXAA
- Procedural sky or any equirectangular `.hdr` environment
- Instanced voxel particles (blood, bone chips, sparks, dust) lit like the rest of the scene
- glTF 2.0 loading, validated against malformed files

## How it works

### Rendering pipeline

```mermaid
flowchart LR
    S[Shadow pass<br/>sun depth map] --> G[Geometry pass<br/>G-buffer]
    G --> L[Lighting pass<br/>sun + shadows, IBL,<br/>point lights]
    I[IBL bake at startup<br/>irradiance, prefilter, BRDF LUT] --> L
    L --> B[Bloom<br/>13-tap down, tent up]
    B --> C[Composite<br/>exposure, ACES, gamma]
    C --> F[FXAA] --> U[Debug UI]
```

| Pass | What it does |
|---|---|
| Shadow | Renders scene depth from the sun into a 2048² map |
| Geometry | Writes albedo/metallic, normal/roughness, emission and depth into a 16-bit G-buffer |
| Lighting | One fullscreen pass rebuilds positions from depth and applies the sun, image-based lighting and point lights |
| Bloom | Six-level mip chain with a Karis-weighted first downsample to suppress fireflies |
| Composite | Mixes in bloom, applies exposure and ACES tone mapping, gamma-corrects |
| FXAA | Edge anti-aliasing, since a G-buffer rules out MSAA |

The environment is baked once at startup: the sky (or an HDR photo) is rendered into a cubemap, then convolved on the GPU into a diffuse irradiance map, a GGX-prefiltered specular map with one roughness per mip, and the split-sum BRDF lookup table.

### The body

Each body part is a voxel grid filled with four materials, plus a skeleton shaped bone by bone: a skull with eye sockets, teeth and jaw, a segmented spine, ribs, sternum, collarbones, shoulder blades and pelvis, and limb bones down to the fingers and toes. Only exposed voxel faces are meshed, and a part is re-meshed when a round changes it.

| Layer | Min. energy loss per voxel | Drag | Durability | Damage weight |
|---|---|---|---|---|
| Skin | 20 J | 3% | 30 J | ×0.5 |
| Muscle | 40 J | 6% | 60 J | ×1.0 |
| Bone | 150 J | 15% | 400 J | ×1.5 |
| Organ | 25 J | 4% | 40 J | ×3.0 |

A round loses `max(min loss, energy × drag)` in every voxel it passes, so fast, heavy rounds dump more energy per voxel. That energy also blows out a wound cavity whose size grows with the energy deposited. After each hit every part is flood-filled into connected pieces: the piece still joined at the neck, shoulder or hip stays, larger loose pieces fly off as their own physics bodies, and small bits spray as particles.

### Ballistics

| Caliber | Muzzle velocity | Muzzle energy | Typical result |
|---|---|---|---|
| 9×19mm | 360 m/s | 500 J | Often stops inside the body; a headshot is not always instantly fatal |
| 5.56×45mm | 940 m/s | 1,750 J | Passes through; blacks out limbs |
| 7.62×39mm | 715 m/s | 2,100 J | Passes through with more energy and a wider wound |
| .50 BMG | 890 m/s | 18,000 J | Cuts limbs through at the wound; hundreds of voxels per hit |

Figures are typical published values for common loads. Rounds leave a muzzle offset below and right of the eye, zeroed at 7 m, and are drawn as tracers. Run `marrow --ballistics-report` to fire every caliber into each body region and print energy in and out, voxels destroyed, fragments, debris, remaining health and bleed rates, along with checks for dismemberment, crawling and bleed-out.

### Health and damage

| Zone | Health | At zero |
|---|---|---|
| Head | 80 | Death |
| Thorax | 100 | Death |
| Stomach | 80 | Blacked out |
| Each arm | 55 | Blacked out; hangs limp, crawls weakly |
| Each leg | 70 | Blacked out; limps, falls if both are out |

Damage to a zone is the energy deposited in it, weighted by the layer it hit. Once a part is blacked out, half of whatever it can't absorb spreads evenly over every part that still has health.

Organ hits, bone fragments, open wounds and stumps all bleed, with head and torso wounds bleeding more the bigger the hole. Bleeding the head or thorax to zero kills.

A limb comes off when its bone is shot through or its joint end is destroyed. A round that deposits 2,500 J in a limb cuts it through at the wound instead, leaving a stump. Losing a leg, or both legs blacking out, drops the zombie as a ragdoll; once it settles, it crawls toward the player on whatever arms it has left.

## Getting started

### Download

Get `Marrow-<version>-win64.zip` from the [latest release](https://github.com/s-seetoh/marrow-voxel-destruction/releases/latest), unzip it anywhere and run `marrow.exe`. It needs 64-bit Windows 10 or 11 and a graphics driver with OpenGL 4.6 support; the Visual C++ runtime is included.

### Building from source

#### Prerequisites

- CMake 3.24 or newer
- A C++20 compiler (developed with Visual Studio 2022)
- A GPU and driver supporting OpenGL 4.6

All other dependencies are fetched automatically by CMake.

#### Build

```sh
git clone https://github.com/s-seetoh/marrow-voxel-destruction.git
cd marrow-voxel-destruction
cmake -S . -B build
cmake --build build --config Release
```

#### Run

```sh
./build/Release/marrow
```

| Option | Description |
|---|---|
| `path/to/model.glb` | View a glTF 2.0 model (`.gltf` / `.glb`) instead of the zombie |
| `--env file.hdr` | Light the scene with an equirectangular HDR environment |
| `--skin file.png` | Use a custom 48×68 zombie skin |
| `--export-skin file.png` | Write the built-in skin as a template to paint over, then exit |
| `--screenshot file.png` | Render a scripted scene to a PNG and exit |
| `--ballistics-report` | Print the ballistics and health test results, then exit |
| `--demo name dir` | Record a scripted clip (`destruction`, `slowmo`, `layers`, `lighting`) as PNG frames in `dir`, then exit |

To package a zip like the release one, run `cpack --config build/CPackConfig.cmake -C Release -B build/package` after a Release build. Pushing a `v*` tag does the same on GitHub Actions and publishes it as a release.

Turn recorded frames into a GIF with `python tools/make_gif.py dir out.gif` (needs Pillow).

In the skin template each body part has one horizontal strip, with its faces left to right: front, back, left, right, top, bottom. Fully transparent pixels glow.

## Controls

| Input | Action |
|---|---|
| Left click | Fire at the crosshair |
| 1 to 4 | Select caliber: 9×19mm, 5.56×45mm, 7.62×39mm, .50 BMG |
| Right mouse (hold) | Look around |
| W A S D | Move |
| Q / E | Down / up |
| R | Reassemble the zombie |
| Esc | Quit |

Clicks and key presses over the debug panel don't reach the scene.

## Debug tools

A [Dear ImGui](https://github.com/ocornut/imgui) panel scales with the window and has one tab per tool:

- Lighting: sun angle, height, colour and intensity; sky light; exposure, bloom, FXAA and point lights; shadows and bias; floor and model materials
- Ballistics: caliber, slow-motion time scale, a breakdown of the last hit, particle count
- Zombie: walk toggle, per-layer visibility (strip skin and muscle to see the skeleton and organs), reassemble

A health overlay in the top-right corner shows each zone's health, bleed rate, blacked-out or lost parts, and whether the zombie is down, dead or bled out.

## Testing

### Try it out

A two-minute tour of the main features, using the release build or your own:

1. Run `marrow.exe`. The zombie starts walking toward you. Hold the right mouse button to aim with the crosshair.
2. Press 1 for the 9mm and shoot the chest a couple of times. It keeps coming, and the health overlay in the top right shows the thorax dropping and starting to bleed.
3. Press 4 for the .50 BMG and shoot a leg. The lower leg flies off as a separate chunk, the zombie falls, and after a moment it starts crawling toward you.
4. Press R to put it back together. In the debug panel's Ballistics tab, drag Time scale down to 0.01 and fire again to watch the tracer fly and the blood spray in slow motion.
5. In the Zombie tab, untick Skin and Muscle to see the skeleton and organs, then shoot it to see the holes go through bone.
6. In the Lighting tab, drag Sky light and Intensity down until it's dark, then fire: every muzzle flash and tracer lights up the floor around it.
7. Still in the Lighting tab, set Floor metallic to 1 and Floor roughness to about 0.1 to turn the floor into a mirror for the sky.

### Automated checks

```sh
marrow --ballistics-report
```

This fires scripted shots into a fresh zombie, prints the results and exits. It doesn't pass or fail on its own; compare the output with what the current build gives:

| Section | What it checks | Current result |
|---|---|---|
| Caliber rows | Every caliber into the head, torso, an arm and a leg | The 9mm stops inside every time and leaves the head at 8/80; the rifles exit; the .50 kills through the head or torso and cuts an arm or leg through, leaving a stump and one debris chunk |
| Spill-over | A second 7.62 into a blacked-out leg | 8 HP spreads to every other zone |
| Severed limb | A 7.62 into a leg that has already come off | Total health unchanged (321 before and after) |
| Legless crawl | Both legs shot off, then 6 s of movement | Crawls 0.96 m in 4 s, and still 0.38 m with both arms blacked out |
| Debris | .50 rounds grazing a corner and going through limbs | One chunk breaks off each time |
| Bleed-out | One 7.62 through the thorax, then bleeding only | Dies after about 4 s |

For changes to rendering or animation, `marrow --screenshot out.png` renders the scripted scene used for the README to a single image, and `marrow --demo <name> <dir>` records a whole clip (see [Run](#run)) to compare frame by frame.

Every push is also built on GitHub Actions; the badge at the top shows the latest result.

## Project structure
```
src/
  main.cpp          Window, main loop, debug UI, ballistics report, demo recording
  Zombie.*          Voxel body, health, damage, debris, locomotion, ragdoll
  Ballistics.*      Calibers and projectile flight
  Particles.*       Instanced voxel particles and the lights they emit
  Physics.*         Jolt wrapper: bodies, joints, collision groups
  GBuffer.*         Deferred G-buffer
  PostFx.*          HDR target, bloom, composite, FXAA
  Ibl.*             Environment cubemap and IBL bakes
  ShadowMap.*       Sun shadow map
  Model.*           glTF 2.0 loader
  Shader.*, Camera.h
shaders/            GLSL: G-buffer, deferred lighting, IBL bakes, bloom, composite, FXAA, shadows
assets/             Sample glTF model
tools/make_gif.py   Builds the README GIFs from --demo frames
packaging/          Readme shipped in the release zip
docs/               README GIFs
```

## Built with

- [GLFW](https://www.glfw.org/): window and input
- [GLEW](https://github.com/Perlmint/glew-cmake): OpenGL loading
- [GLM](https://github.com/g-truc/glm): maths
- [Jolt Physics](https://github.com/jrouwe/JoltPhysics): rigid bodies and constraints
- [Dear ImGui](https://github.com/ocornut/imgui): debug UI
- [tinygltf](https://github.com/syoyo/tinygltf): glTF parsing and image decoding (stb_image)

## References

- B. Karis, *Real Shading in Unreal Engine 4*, SIGGRAPH 2013: split-sum IBL, GGX importance sampling, light falloff
- J. Jimenez, *Next Generation Post Processing in Call of Duty: Advanced Warfare*, SIGGRAPH 2014: bloom
- T. Lottes, *FXAA*, NVIDIA, 2009
- J. Amanatides and A. Woo, *A Fast Voxel Traversal Algorithm for Ray Tracing*, Eurographics 1987
- K. Narkowicz, *ACES Filmic Tone Mapping Curve*, 2016

## Acknowledgements

- [Cube](assets/models/Cube) sample model by Norbert Nopper, from the [Khronos glTF sample models](https://github.com/KhronosGroup/glTF-Sample-Models/tree/master/2.0/Cube)
- The zombie and its skin are original and generated procedurally in code
