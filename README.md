# Marrow

Layered voxel body destruction on top of a physically based OpenGL 4.6 renderer, in modern C++. Every body part is built from skin, muscle and bone voxels and tracks its own health. Bullets of different calibers deal damage based on their real-world energy. The lighting (shadows, PBR, sky) is the foundation everything else sits on.

![A blocky zombie losing its head and arm](docs/zombie.png)

## Features

### Lighting and rendering (the base)

- [x] Fly camera, gamma correction, MSAA
- [x] glTF 2.0 model loading (`.gltf` / `.glb`): node hierarchy, base-colour and metallic-roughness textures and factors, sRGB colour / linear data textures, bounds-checked against malformed files
- [x] Shadow mapping: directional sun with a 2048² depth map, slope-scaled bias and 3×3 hardware PCF for soft edges
- [x] PBR: Cook-Torrance BRDF (GGX, Smith, Schlick Fresnel), glTF metallic-roughness factors and textures, ACES tone mapping
- [x] Procedural sky with a sun disc that lights the scene and shows up in reflections (analytic split-sum environment BRDF), so metals reflect the sky
- [ ] Image-based lighting from HDR environment maps
- [ ] Deferred shading
- [ ] HDR and bloom

### Body destruction

- [x] Destructible blocky zombie: click a limb to knock it off. Attached parts are kinematic [Jolt Physics](https://github.com/jrouwe/JoltPhysics) bodies that follow an idle animation; a hit part turns into a dynamic rigid body that tumbles and collides with everything else
- [x] Original procedurally generated pixel-art skin with an emissive glow mask, replaceable with your own PNG
- [x] Voxel body: each skin pixel becomes 2×2 voxels, and each part is filled in layers: a skin shell, muscle, a bone core (skull, ribcage and spine, limb bones), and vital organs inside the bone (brain, heart and lungs, gut). Only exposed faces are meshed; cut faces show the layer underneath
- [ ] Per-voxel destruction: shots carve holes through the layers, exposing muscle and bone with their own materials; loose chunks break off as physics debris
- [ ] Layer materials: each layer has its own resistance (energy a round spends to pass through) and durability (damage it takes before breaking). Bone is the strongest and shields the vital organs inside it: the brain in the head, the heart and lungs in the thorax
- [ ] Fractures and bleeding: a round stopped by bone can still fracture it, and bone and bullet fragments spray inward and cause internal bleeding that drains the part's health over time; open wounds bleed externally
- [ ] Per-body-part health (head, thorax, stomach, arms, legs) with damage weighted by the layer hit; a limb comes off when its bone is shot through or its health reaches zero
- [ ] Ballistics with four calibers: 9×19mm, 5.56×45mm, 7.62×39mm and .50 BMG. Each round carries energy based on real-world muzzle energy and spends it in every voxel it passes through, so the caliber decides how deep it goes, how wide the wound is and whether it exits

### Debug tools

- [x] [Dear ImGui](https://github.com/ocornut/imgui) debug panel that scales with the window, with one tab per tool. **Lighting**: sun angle/height/colour/intensity, sky light, shadow toggle and bias, floor and model materials. **Zombie**: cutaway view that hides the front half to show the layers, reassemble
- [ ] Ballistics tab: caliber picker and per-part health bars

## Build

Requirements: CMake 3.24+, a C++20 compiler (Visual Studio 2022 on Windows), and a GPU with OpenGL 4.6. Dependencies (GLFW, GLM, GLEW, tinygltf, Jolt Physics, Dear ImGui) are fetched automatically.

```sh
cmake -S . -B build
cmake --build build --config Release
./build/Release/marrow                          # zombie demo
./build/Release/marrow path/to/model.glb        # view any glTF 2.0 model instead
./build/Release/marrow --screenshot out.png     # render to a PNG and exit
```

### Custom skins

```sh
./build/Release/marrow --export-skin my-skin.png   # write the built-in skin as a 48x68 template
./build/Release/marrow --skin my-skin.png          # use your edited version
```

Each body part has one horizontal strip in the template, with its faces left to right: front, back, left, right, top, bottom. Fully transparent pixels glow.

## Controls

| Input | Action |
|---|---|
| Left click | Knock off the part under the cursor (click the torso to topple everything; click loose parts to kick them) |
| R | Reassemble the zombie |
| Right mouse (hold) | Look around |
| W A S D | Move |
| Q / E | Down / up |
| Esc | Quit |

Clicks and keys over the debug panel go to the panel, not the scene.

## Project layout

```
src/        C++ sources (main loop, camera, shaders, glTF model, physics wrapper, zombie, shadow map)
shaders/    GLSL shaders
assets/     Sample models
docs/       README images
```

## Credits

- [Cube](assets/models/Cube) sample model by Norbert Nopper, from the [Khronos glTF sample models](https://github.com/KhronosGroup/glTF-Sample-Models/tree/master/2.0/Cube).
- [tinygltf](https://github.com/syoyo/tinygltf) for glTF parsing and image decoding.
- [Jolt Physics](https://github.com/jrouwe/JoltPhysics) for rigid-body simulation.
- [Dear ImGui](https://github.com/ocornut/imgui) for the debug panel.
