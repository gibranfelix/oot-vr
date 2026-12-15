# The ARENA scene: the Coliseum

ARENA has one scene, the Coliseum. It is a round arena at sunset with six
gates, twelve braziers, and six temple banners. This document tells how to
change it.

## Files

| File | Purpose |
|---|---|
| `port/tools/arena-scene/make_arena_scene.py` | Makes the Coliseum from numbers: geometry, textures, baked shadow. It writes `scene/arena_scene.gltf`. |
| `port/tools/arena-scene/gltf_to_scene.py` | Converts the glTF file to the XML files and the PNG files that the game reads. Its docstring gives the glTF features that it accepts. |
| `port/tools/arena-scene/preview_scene.py` | Makes an HTML preview from the XML files, with the four sky phases. |
| `port/tools/arena-scene/test_gltf_to_scene.py` | The host tests of the converter and of the Coliseum. |
| `port/soh/assets/custom/scenes/shared/arena_scene/` | The output of the converter. The build adds it to `soh.o2r`. Do not edit it by hand. |
| `port/soh/soh/Enhancements/arena/Arena.cpp` | The scene entry (`sArenaScenes`), the gates (`sColiseumGates`), the braziers (`sColiseumFlames`), and the sky phases (`sSkyTints`). |
| `port/soh/soh/Enhancements/arena/ArenaRules.h` | The rules without the game: waves, elite waves, gates, shop positions. Its tests are in `port/soh/tests/arena/`. |

## How the game loads the scene

- The Coliseum uses the slot of the debug scene `SCENE_TESTROOM` and the
  entrance `ENTR_TESTROOM_0`. The game has no free scene IDs.
- `OTRPlay_SpawnScene` (`z_play_otr.cpp`, marked `SOH [VR]`) asks
  `Arena_GetScenePath` for the path. The path is
  `scenes/shared/arena_scene/arena_scene`.
- Keep this path. An `oot.o2r` from a debug version has
  `scenes/shared/testroom_scene/`, and `oot.o2r` replaces resources of
  `soh.o2r` that have the same path.
- ARENA spawns the enemies, the flames, and the shop after the scene loads. Do
  not put actors in the scene.

## Change the Coliseum

1. Change `make_arena_scene.py`. Run it from `port/tools/arena-scene/`:

   ```sh
   python3 make_arena_scene.py
   ```

   It prints the values of `sColiseumGates` and `sColiseumFlames`.
2. Convert the scene from the repository root:

   ```sh
   python3 port/tools/arena-scene/gltf_to_scene.py \
       port/tools/arena-scene/scene/arena_scene.gltf \
       --name arena_scene --custom-assets port/soh/assets/custom
   ```

3. If the gates, the braziers, the size, or the start of Link changed, copy the
   new values into `Arena.cpp`.
4. Run the tests. They fail if `Arena.cpp` and the scene do not agree.

   ```sh
   python3 -m unittest discover -s port/tools/arena-scene
   ```

5. Look at the preview in a browser:

   ```sh
   python3 port/tools/arena-scene/preview_scene.py \
       port/soh/assets/custom/scenes/shared/arena_scene -o /tmp/arena_scene.html
   ```

6. Add the files with `git add -f`. The `.gitignore` of Ship of Harkinian
   ignores `*.png`.
7. Build the APK with `port/Android/build-apk.sh`, and test on the headset.

You can also open `scene/arena_scene.gltf` in Blender. Export it as glTF 2.0
with "glTF Separate", "Punctual Lights", and "Custom Properties". The next run
of `make_arena_scene.py` writes over the file, so change only one of the two.

## Rules

- **No game assets.** Use only new geometry and new textures. To show a
  texture of the game, give its path in `oot.o2r` with the material extra
  `gameTexture`. The banners show the medallions this way. The preview shows a
  white square in its place.
- **Scale.** One meter in the glTF file is 40 units in the game. Adult Link has
  a height of 68 units.
- **Collision.** Each triangle is drawn and collides. A node with a name that
  starts with `col_` only collides. A node that starts with `vis_` is only
  drawn.
- **Spawn circle.** The enemies spawn 440 units or less from the center. Keep
  this circle flat, with no collision above the floor. A test checks it.
- **Textures.** A PNG with power-of-two sides and 2048 pixels or fewer, for
  example 32 x 64.
- **Light.** One directional light lights the actors, and the converter bakes
  it into the vertex colors. A material with `KHR_materials_unlit` gets no
  light: use it for the sky and the embers.
- **Tint segments.** Each material calls segment 8 (the scene) or segment 9
  (the sky), and its color is multiplied by the primitive color of that
  segment. `Arena.cpp` sets the two segments each frame for the sky phases. If
  a segment is not set, the game crashes.
- **Separate display lists.** A node with a name that starts with `dl_` becomes
  its own display list, out of the room. The gate bars use it, because ARENA
  moves them. Model such a node at the origin. The actors use segment 8 too, so
  set the tint segments again before you draw it (`DrawGateBars`).
- **Performance.** The Coliseum has about 2,800 triangles. On the headset the
  frame time was 10.8 ms on average and 15.1 ms at the maximum. The budget at
  72 Hz is 13.9 ms. Measure it again after a large change (the `[VR] Perf` line
  of the log).

## Parts of the Coliseum

| Part | Size | Purpose |
|---|---|---|
| Floor | Radius 13 m (520 units) | The place of the fight. |
| Dais and bronze ring | Radius 6.2 m | The center. The shop stands on the dais. |
| Inner wall | Height 3.2 m, 24 sides | Its collision goes up to 12 m, so Link cannot go on the stands. |
| Gates | 6 | The enemies come out of a random gate. The bars go down into the floor. |
| Pillars and braziers | 12, one at each side of a gate | ARENA spawns a flame in each one. Each third flame is an ice flame. A Keese that flies into a flame becomes a Fire Keese or an Ice Keese. |
| Banners | 6, between the gates | One for each temple, in the color of its medallion. |
| Stands and outer wall | Up to 10.8 m | Only drawn. |
| Sky | Radius 60 m | A dome with the sun and stars. It gets no light. |

The sun is low in the west, so the west part of the floor is in shadow.

## Sky phases

The hardest enemy level of the wave selects the sky phase. The phase changes
the tint of the scene and of the sky, the color of the fog, the light of the
actors, and the music.

| Waves | Sky phase | Music |
|---|---|---|
| 1 to 3 | Sunset | Mini-boss |
| 4 to 6 | Dusk | Mini-boss |
| 7 to 9 | Night | Boss |
| 10 and more | Blood moon | Ganondorf |
