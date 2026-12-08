Marrow
======

Layered voxel body destruction on a physically based OpenGL 4.6 renderer.
Source, details and demo clips: https://github.com/s-seetoh/marrow-voxel-destruction

Requirements
------------
Windows 10 or 11 (64-bit) and a graphics card whose driver supports OpenGL 4.6
(most NVIDIA, AMD and Intel GPUs from the last several years).

Running
-------
Double-click marrow.exe. Keep the shaders folder next to it.

Controls
--------
Left click          Fire at the crosshair
1 to 4              Select caliber: 9x19mm, 5.56x45mm, 7.62x39mm, .50 BMG
Right mouse (hold)  Look around
W A S D             Move
Q / E               Down / up
R                   Reassemble the zombie
Esc                 Quit

Things to try
-------------
1. Press 1 (9mm) and shoot the chest: it keeps walking, and the health
   overlay (top right) shows the thorax bleeding.
2. Press 4 (.50 BMG) and shoot a leg: the lower leg flies off, the zombie
   falls, then crawls toward you.
3. Press R to reassemble. In the Ballistics tab set Time scale to 0.01 and
   fire to watch the round and the blood spray in slow motion.
4. In the Zombie tab untick Skin and Muscle to see the skeleton and organs.
5. In the Lighting tab turn Sky light and Intensity down and fire: muzzle
   flashes and tracers light up the scene.

The debug panel (top left) has sliders for lighting, slow motion and
per-layer visibility; the overlay (top right) shows the zombie's health.

Command line
------------
marrow.exe models\Cube\Cube.gltf     view a glTF 2.0 model instead
marrow.exe --env sky.hdr             light the scene with an HDR environment
marrow.exe --ballistics-report       print the ballistics and health tests

If the window doesn't open, the console window shows the error. The most
common cause is a graphics driver without OpenGL 4.6 support.
