# Marrow

Layered voxel body destruction on top of a physically based OpenGL 4.6 renderer, in modern C++. Every body part is built from skin, muscle and bone voxels and tracks its own health. Bullets of different calibers deal damage based on their real-world energy. The lighting (shadows, PBR, sky) is the foundation everything else sits on.

![A voxel zombie falling after a .50 BMG tears off its leg, blood spattering the floor](docs/zombie.png)

## Features

### Lighting and rendering (the base)

- [x] Fly camera, gamma correction, FXAA
- [x] glTF 2.0 model loading (`.gltf` / `.glb`): node hierarchy, base-colour and metallic-roughness textures and factors, sRGB colour / linear data textures, bounds-checked against malformed files
- [x] Shadow mapping: directional sun with a 2048² depth map, slope-scaled bias and 3×3 hardware PCF for soft edges
- [x] PBR: Cook-Torrance BRDF (GGX, Smith, Schlick Fresnel), glTF metallic-roughness factors and textures, ACES tone mapping
- [x] Procedural sky with a sun disc. The sky (without the sun, which is the shadow-casting light) is baked into the environment for image-based lighting
- [x] Image-based lighting (split-sum): the environment is baked into a cubemap, then on the GPU into a diffuse irradiance map, a GGX-prefiltered specular map with one roughness per mip, and the environment BRDF lookup table. Load any equirectangular `.hdr` with `--env`, or use the built-in procedural sky
- [x] Deferred shading: a geometry pass writes albedo/metallic, normal/roughness, emission and depth into a G-buffer; one fullscreen lighting pass rebuilds each position from depth and lights it with the shadowed sun, image-based lighting and up to 64 point lights (windowed inverse-square falloff). The muzzle flash, sparks, every round in flight and the zombie's eye are point lights, so gunfire lights up the scene
- [x] HDR and bloom: the lighting pass renders into a 16-bit float target, which runs through a bloom mip chain (13-tap downsample with a Karis average on the first pass, tent-filter upsample; Jimenez, SIGGRAPH 2014). The composite pass mixes in the bloom, applies exposure, ACES tone mapping and gamma, then FXAA smooths edges (the G-buffer rules out MSAA)

### Body destruction

- [x] Blocky zombie whose parts are kinematic [Jolt Physics](https://github.com/jrouwe/JoltPhysics) bodies. It shambles toward the camera with swinging legs and reaching arms, turning to face you and stopping about a metre away; one blacked-out leg makes it limp and drag that leg
- [x] Original procedurally generated pixel-art skin with an emissive glow mask, replaceable with your own PNG
- [x] Voxel body: each skin pixel becomes 2×2 voxels. Under a skin shell and muscle sits a skeleton modelled bone by bone (skull with eye sockets, teeth and jaw; segmented spine; collarbones, shoulder blades, sternum, separate ribs and pelvis; upper arm and thigh bones, elbows and knees with kneecaps, paired forearm and shin bones, wrists, ankles, fingers and toes) around the organs (brain, an eyeball, heart and lungs, gut). Only exposed faces are meshed; cut faces show the layer underneath
- [x] Per-voxel destruction: rounds walk voxel by voxel through every part they cross and carve holes, exposing muscle, bone and organs with their own materials
- [x] Blacked-out parts: a limb or the stomach at zero health is blacked out. Blacked-out arms hang limp. Half of any damage a blacked-out part can't absorb, from hits or bleeding, spreads evenly over every part that still has health. A limb comes off whole when its bone is shot through or its joint end (shoulder, hip, neck) is destroyed, then tumbles away as a physics body. A limb that has come off can still be shot apart, but no longer hurts the zombie
- [x] Ragdoll and crawling: losing a leg, or both legs blacked out, makes the zombie fall; dying makes it slump. Its parts become dynamic Jolt bodies held together by swing-twist joints at the neck, shoulders and hips, each limited to an anatomical range around a rest pose of limbs hanging down and head upright (neck 35/25 degrees swing and 50 twist, shoulders 100/70 and 60, hips 70/30 and 20), with collisions between jointed neighbours filtered out. A fallen zombie that is still alive settles for 1.5 s, blends back to animation lying face down, and crawls toward you, pulling with its arms, with or without legs: each arm adds speed, a blacked-out arm only weakly, and with both arms gone it can only lie there
- [x] Debris: after every hit each part is flood-filled into connected pieces. The piece still joined at the neck, shoulder or hip stays; every other piece of 4+ voxels breaks off as its own physics body, meshed with the same skin and layer looks, and smaller bits spray as particles. A round that dumps 2500 J into a limb (in practice a .50 BMG) cuts it through at the wound, so the lower arm or leg flies off as debris and the stump stays on
- [x] Layer materials: each layer has its own resistance (energy a round spends to pass through) and durability (damage it takes before breaking). Bone is the strongest and shields the vital organs inside it: the brain in the head, the heart and lungs in the thorax
- [x] Fractures and bleeding: a round that dumps enough energy into bone shatters it, throwing bone and bullet fragments onward that tear through muscle and organs and cause internal bleeding, even when the round itself stops. Open wounds bleed externally: holes in the head and torso by how much was blown out (a 7.62 through the chest about 1.2 HP/s, a .50 several times that), limb wounds a flat 0.4 HP/s, and every limb shot or cut off leaves a stump bleeding 3 HP/s. Bleeding drains health over time
- [x] Per-zone health (head, thorax, stomach, both arms, both legs) with damage weighted by the layer hit: organs count most, then bone, muscle and skin. The head and thorax are vital: if either reaches zero, from a hit or from bleeding out, the zombie dies
- [x] Ballistics with four calibers: 9×19mm, 5.56×45mm, 7.62×39mm and .50 BMG. Each round carries energy based on real-world muzzle energy and spends it in every voxel it passes through, so the caliber decides how deep it goes, how wide the wound is and whether it exits. A 9mm usually stays inside the skull; a .50 BMG punches straight through (`--ballistics-report` prints the numbers)

### Weapons and effects

- [x] Crosshair at the centre of the screen; rounds leave a muzzle just below-right of the eye, zeroed to cross the crosshair at 7 m
- [x] Real projectiles: each round flies at its caliber's real muzzle velocity with gravity drop instead of hitting instantly, and is drawn as a glowing tracer
- [x] Particle effects: muzzle flash and sparks at the gun, blood that sprays from entry and exit wounds and splatters on the floor, bone chips that bounce, and dust and sparks where rounds hit the floor. Particles are small voxel cubes, simulated on the CPU and drawn in one instanced call through the PBR shader, so they are lit and shadowed like everything else
### Debug tools

- [x] [Dear ImGui](https://github.com/ocornut/imgui) debug panel that scales with the window, with one tab per tool. **Lighting**: sun angle/height/colour/intensity, sky light, exposure, bloom, FXAA and point lights, shadow toggle and bias, floor and model materials. **Ballistics**: caliber, time scale, last hit (energy, voxels, fragments, debris chunks), particle count. **Zombie**: walk toward camera on/off, show or hide each layer (strip skin and muscle to see the skeleton and organs), reassemble. A health overlay in the top-right corner shows each zone's health, bleed rate, and blacked-out or lost parts, and whether the zombie is down, dead or bled out
- [x] Ballistics tab: caliber picker, time scale for slow motion, and what the last round did (energy in/out, voxels destroyed)

## Build

Requirements: CMake 3.24+, a C++20 compiler (Visual Studio 2022 on Windows), and a GPU with OpenGL 4.6. Dependencies (GLFW, GLM, GLEW, tinygltf, Jolt Physics, Dear ImGui) are fetched automatically.

```sh
cmake -S . -B build
cmake --build build --config Release
./build/Release/marrow                          # zombie demo
./build/Release/marrow path/to/model.glb        # view any glTF 2.0 model instead
./build/Release/marrow --screenshot out.png     # render to a PNG and exit
./build/Release/marrow --env studio.hdr       # light the scene with an equirectangular HDR environment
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
| Left click | Fire the selected caliber at the crosshair |
| 1 - 4 | Pick the caliber: 9×19mm, 5.56×45mm, 7.62×39mm, .50 BMG |
| R | Reassemble the zombie and heal every voxel |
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
