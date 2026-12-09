# Prop materials, HP and debris

The pipeline has two independent input paths. **The GMod generator reads only `myproject/scripts/`. The IQM converter reads only the current model and its own sidecars.** Neither tool scans the other tool's input tree.

## 1. GMod scripts → global JSON and C header

Run from any working directory:

```bash
python /path/to/myproject/generate_gmod_materials.py
```

The script reads only:

```text
myproject/scripts/
├── surfaceproperties.txt
├── propdata/
│   ├── base.txt
│   ├── cs.txt
│   ├── l4d.txt
│   └── phx.txt
└── sounds/
    └── *.txt
```

It does **not** read `gmod/models/`, `.mdl`, `.phy`, `.qc`, `.iqm`, Blender output or any `models/` folder. There is no `--models-root` argument and no per-model registry.

Outputs:

- `myproject/js/props/materials.json` — surface preset names, material families and impact/break sounds;
- `myproject/js/props/propdata.json` — global propdata classes, inheritance and `BreakableModels` groups;
- `myproject/gmod_material_presets.h` — generated C sound table, included by `g_physics.c`.

The `.mdl` paths inside `BreakableModels` are converted to corresponding game-facing `.iqm` paths. The script only converts path strings; it does not check files or inspect models.

## 2. Source model → IQM + per-model CFG

Set `SOURCE_ROOT` and `OUTPUT_ROOT` in `blender_scripts/sourceio_models-iqm.py`, then run it from Blender.

For each Source 1 model, the converter reads only files belonging to that model:

- `model.mdl` — physical mass, `$surfaceprop`, embedded model `$keyvalues` / `prop_data`;
- `model.phy` — compiled VPhysics KeyValues, including repeated `break` blocks generated from `$collisiontext`;
- `model.qc` when available — source-side `$mass`, `$surfaceprop`, `$keyvalues`, and `$collisiontext`.

It does **not** read `scripts/surfaceproperties.txt`, `scripts/propdata/*.txt`, sound scripts or any global GMod database. It exports the IQM and writes a matching CFG beside it. Model-local metadata in CFG includes:

```cfg
mass 12
material_preset wood_box
propdata Wooden.Small
health 20
breakable_count 2
```

If the model's `.phy` contains multiple `break` entries, the converter writes one line per model:

```cfg
debris_model models/Gibs/wood_gib01a.iqm
debris_model models/Gibs/wood_gib01b.iqm
```

These paths come from the model's own compiled physics KeyValues, not from filename guessing. `propdata` and `material_preset` are model-specific identifiers; their global definitions are resolved at runtime from the JSON generated from `scripts/`.

## 3. Fast CFG-only update

Set in the Blender script:

```python
UPDATE_CFG_ONLY = True
```

Then run it in Blender. It scans Source 1 MDL files under `SOURCE_ROOT`, but only updates CFG files for models whose IQM already exists in `OUTPUT_ROOT`. It does not import models, export geometry, convert textures or generate shaders. It refreshes mass, surface preset, propdata class, per-model break settings and `.phy` debris references. Existing CFG lines outside the converter-managed keys are preserved.

Set `UPDATE_CFG_ONLY = False` for a normal full IQM export.

## 4. Runtime lookup

For `models/props_junk/watermelon01.iqm`:

1. `props.js` reads `models/props_junk/watermelon01.cfg`;
2. `material_preset` resolves through `materials.json` to the canonical game material and sound preset;
3. `propdata` resolves through `propdata.json` to HP and inherited `breakable_model`;
4. explicit `debris_model` lines from this model's CFG take priority; if absent, runtime uses the class's `BreakableModels` list from `propdata.json`.

There is no `models.json` and no `debris.json`. Adding a model requires only the normal IQM conversion (or `UPDATE_CFG_ONLY` for existing IQMs); rerun the GMod generator only when files under `scripts/` change.

## 5. Packaging

Every `.iqm` referenced by CFG or `propdata.json` must exist in the game's VFS / PK3. The GMod script generator creates references; the Blender converter creates IQM files. WAV files referenced by `materials.json` must also be packaged under the corresponding `sound/` paths.
