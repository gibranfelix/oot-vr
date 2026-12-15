# ARENA scene tools

These scripts make the ARENA scene in `soh.o2r` from a glTF file. They use
only the Python standard library.

| File | Purpose |
|---|---|
| `gltf_to_scene.py` | Converts a glTF file to the XML files and the PNG textures of a scene. |
| `make_arena_scene.py` | Makes `scene/arena_scene.gltf`: the Coliseum. |
| `make_test_scene.py` | Makes a small test scene for the tests: a floor, four walls, and one light. |
| `preview_scene.py` | Makes an HTML preview of a scene from the XML files that the game reads. |
| `gltfwrite.py` | Writes glTF buffers and PNG files for the scripts that make scenes, and for the tests. |
| `test_gltf_to_scene.py` | The host tests of the converter and of the Coliseum. |
| `scene/` | The glTF file and the textures of the Coliseum. |

## The Coliseum

The ARENA scene is a round coliseum at sunset. All of its geometry and
textures come from numbers in `make_arena_scene.py`.

| Part | Size | Purpose |
|---|---|---|
| Floor | Radius 13 m (520 units) | The place of the fight. Enemies spawn 11 m (440 units) or less from the center. |
| Dais and bronze ring | Radius 6.2 m | Shows the center to the player. The shop stands on the dais. |
| Inner wall | Height 3.2 m, 24 sides | Closes the floor. Its collision goes up to 12 m, so that Link cannot go on the stands. |
| Gates | 6 | The enemies come out of a random gate (`sColiseumGates` in `Arena.cpp`). The bars are the display list `arena_scene_dl_gate_bars_dl`, out of the room. ARENA draws them in each gate, and moves them down into the floor when an enemy comes out. |
| Pillars and braziers | 12, one at each side of a gate | ARENA spawns a flame in each brazier (`sColiseumFlames` in `Arena.cpp`). Each third flame is blue, an ice flame. A Keese that flies into a flame becomes a Fire Keese or an Ice Keese. |
| Banners | 6, between the gates | One for each temple, in the color of its medallion. They help the player to know the direction. |
| Stands and outer wall | Up to 10.8 m | Only drawn. |
| Sky | Radius 60 m | A dome with sunset colors, the sun, and stars. It gets no light. |

The sun is low in the west. The script bakes the shadow of the walls and the
stands into the vertex colors, so the west part of the floor is dark.

The medallion on each banner is the texture of the game in `oot.o2r`, for
example `textures/icon_item_24_static/gQuestIconMedallionForestTex`. The scene
has only the path. The HTML preview shows a white square in its place.

The light changes with the waves. Each material of the scene calls segment 8
(the scene) or segment 9 (the sky), and multiplies its color by the primitive
color of that segment. `Arena.cpp` sets the two segments each frame:

| Waves | Hardest enemy level | Sky phase |
|---|---|---|
| 1 to 3 | 1 | Sunset |
| 4 to 6 | 2 | Dusk |
| 7 to 9 | 3 | Night |
| 10 and more | 4 | Blood moon |

Each sky phase also changes the music, and the fog takes the color of the
sky. Embers go up from the braziers.

## Change the scene

1. Change `make_arena_scene.py` and run it. Or open `scene/arena_scene.gltf`
   in Blender and change the scene.
2. Export the scene as glTF 2.0. Select "glTF Separate", so that the textures
   are PNG files. Select "Punctual Lights" and "Custom Properties".
3. Run the converter from the repository root:

   ```sh
   python3 port/tools/arena-scene/gltf_to_scene.py \
       port/tools/arena-scene/scene/arena_scene.gltf \
       --name arena_scene --custom-assets port/soh/assets/custom
   ```

4. Make a preview, and open the HTML file in a browser:

   ```sh
   python3 port/tools/arena-scene/preview_scene.py \
       port/soh/assets/custom/scenes/shared/arena_scene -o /tmp/arena_scene.html
   ```

5. Add the files with `git add -f`. The `.gitignore` of Ship of Harkinian
   ignores `*.png`.
6. Build the APK with `port/Android/build-apk.sh`. The build adds the files to
   `soh.o2r`.
7. If the size, the spawn point, or the braziers change, change the entry of
   the Coliseum in `sArenaScenes` and `sColiseumFlames`
   (`port/soh/soh/Enhancements/arena/Arena.cpp`). `make_arena_scene.py` prints
   the positions of the flames.

Use only new geometry and new textures. Do not use data from the game.

## Rules for the glTF file

- One meter in Blender is 40 units in the game. Adult Link has a height of 68
  units.
- Each position must stay between -819 m and 819 m.
- Each triangle is drawn and collides. A node with a name that starts with
  `col_` only collides. A node with a name that starts with `vis_` is only
  drawn.
- A texture is a PNG file. Its width and its height are powers of two. Its
  width times its height is 2048 pixels or fewer, for example 32 x 64.
- A texture of 32 pixels can repeat fewer than 32 times across one triangle.
- A material can have the extras `tintSegment` (8 to 15) and `gameTexture`
  (`path`, `width`, `height`) of an RGBA32 texture in `oot.o2r`. Read the
  documentation at the top of `gltf_to_scene.py`.
- A material with the extension `KHR_materials_unlit` gets no light. In
  Blender, use the "Background" shader. Use it for the sky and for things that
  glow.
- One directional light lights Link and the enemies. The converter also adds
  it to the vertex colors of the scene. An intensity above 1 counts as 1.
- A node with the name `spawn` gives the start position and the direction of
  Link.
- The extras of the Blender scene can set `ambient` and `fogColor` (red,
  green, and blue from 0 to 1), `fogNear`, and `fogFar`.

## Tests

Run the tests from the repository root:

```sh
python3 -m unittest discover -s port/tools/arena-scene
```
