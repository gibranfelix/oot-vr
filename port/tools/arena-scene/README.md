# ARENA scene tools

These scripts make the ARENA scene, the Coliseum, in `soh.o2r`. They use only
the Python standard library.

Read [`docs/arena-scene.md`](../../../docs/arena-scene.md) to change the
Coliseum.

| File | Purpose |
|---|---|
| `make_arena_scene.py` | Makes `scene/arena_scene.gltf`: the Coliseum. |
| `gltf_to_scene.py` | Converts a glTF file to the XML files and the PNG files of a scene. |
| `preview_scene.py` | Makes an HTML preview of a scene from the XML files that the game reads. |
| `make_test_scene.py` | Makes a small scene for the tests. |
| `gltfwrite.py` | Writes glTF buffers and PNG files. |
| `test_gltf_to_scene.py` | The host tests. |
| `scene/` | The glTF file and the textures of the Coliseum. |

Run the tests from the repository root:

```sh
python3 -m unittest discover -s port/tools/arena-scene
```
