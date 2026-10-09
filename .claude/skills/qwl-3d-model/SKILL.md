---
name: qwl-3d-model
description: Add a live 3D model (a relic / trophy, or any static object) to the QWLeague UI from a Meshy export, or fix how one looks in the client. Use when the user has a Meshy zip in Downloads, asks to add / replace / improve a 3D model in the UI or the trophy room, or a UI model renders wrong (dark, scrambled, flat, wrong colours).
---

# Adding a 3D model to the QWLeague UI

The system is documented in `QWLEAGUE.md`, section "3D models". Read it first.
In short:
- `src/qwleague/engine/qwl_model3d.c` / `.h` render a static `.md3` live into an offscreen picture.
- `UI_Model()` in `qwl_ui.c` is the only call a page makes.
- `tools/qwl_model3d.py` turns a Meshy export into the files the client reads.

## Steps

1. **Get the export.** The user downloads Meshy's *textured FBX* zip: the `.fbx` plus colour, metallic, roughness and normal PNGs. The plain FBX has no UVs or textures, so ask for the textured one.

2. **Build and install it:**
   ```sh
   tools/qwl_model3d.py "/mnt/c/Users/<user>/Downloads/<meshy>.zip" <name> [--dir relics] [--tris 150000] [--size 2048]
   ```
   - Takes about 15 s with a GPU.
   - Writes `qw/progs/<dir>/<name>.md3`, `.png`, `_norm.png` and `_spec.png` into the game folder and `dist/qwleague/`.
   - Keeps the zip's files in `D:\qwl-models\source\<dir>\<name>\`.
   - Defaults are right for a centre-stage object. Use fewer triangles (`--tris 50000`) only for small or many-at-once models.

3. **Use it in the UI:**
   - **A relic:** add it to `relic_defs` in `src/qwleague/pages/qwl_page_profile_relics.c` with `model = true`. Its id is `<name>`.
   - **Anything else:** call `UI_Model(fx, fy, h, "progs/<dir>/<name>.md3", yaw, pitch, zoom, light, lit, frame, alpha)` (`frame` 0 for a still model). If it returns false (classic renderer, missing file), draw a picture instead.

4. **Rebuild and check.**
   - UI-only change: `tools/qwl_dev.sh watch` picks it up live.
   - Engine change (`qwl_model3d.c`, shaders, registrations): rebuild the exe.
   - The user may run the dev client from another session. Then build without starting it: `cmake --build --preset mingw64-x64-cross-release --target ezquake-hot qwl_ui`, and copy `ezquake-hot.exe` and `qwl_ui.dll` into the game folder only when it isn't running.

5. **Verify in the real client, not Blender.**
   - Run `QWL_SHOT_ONLY=relics tools/qwl_dev.sh shot` with `QWL_SHOT_ARGS` set to a 2560x1440 window, crop the model and look at it.
   - Check it turned too, not just from the front: set the start yaw in `Relics_ViewReset` temporarily, shoot again, then revert.
   - If a shot shows the wrong page, retake it.

## Rules

- **Don't touch the game.** No existing game model, map, texture or game code changes. Models go in their own `progs/<dir>/` folder. Engine-side code stays in `qwl_model3d.c` plus the one-line registrations marked `QWLeague 3D models`.
- **Map formats:** PNG only, and actually PNG. A packed FBX image saved with `.save()` keeps its JPEG bytes, so re-encode the pixels, as `qwl_md3.py` and the build script do.

## When it looks wrong

| Symptom | Cause |
|---|---|
| Scrambled colour patches | The texture was shrunk by `gl_picmip` or point-sampled by `gl_texturemode`. `QWLM_Texture` loads with `TEX_NOSCALE | TEX_NO_TEXTUREMODE`; keep it. |
| Black, untextured | The texture didn't load. Check the PNG is a real PNG and the MD3 surface's shader path matches `progs/<dir>/<name>`. |
| Lighting swings dark as it turns, glow colours smear onto metal | The samplers aren't bound (normal and shine read the colour texture). They're set on every draw; keep that. |
| Dark chipped spots on thin edges | A bad normal bake (rays missed). The build script bakes with unlimited ray distance into a bare material; never into an image the material reads, or Blender skips it as circular. |
| Detailed but flat / matte compared with Meshy's preview | The shader is a simple studio light, with no environment reflections. Tune `src/glsl/qwl_model.fragment.glsl`, and compare against a screenshot of Meshy's preview from the user. |
| Faceted, soft edges | Too few triangles: raise `--tris`. |
