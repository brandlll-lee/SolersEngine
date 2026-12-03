# Solers reconstruction

## Goal

Claude / Codex → native scripts → Solers authoring services → Godot. Human tools inspect and edit the same project. Preserve permissions, cancellation, conflicts, UIDs, dependencies and real execution results.

## Completed units

1. Shared executor ownership and native CLI baseline. Commit `ad246154b38347d1916699c5b10bb0c8dc9d84db`.
2. Remove bundled terrain downloads, version lock, install exceptions and CI smoke. Commit `64c714794d`.
3. Move importer registration and scene publication outside EditorNode. Commit `2dd84babdc`.
4. Move shared execution into `SolersRuntime`; remove online asset providers, embedded model loops and chat UI. Providers and chat share the old settings/UI owner, so their removal is one buildable unit. Local importing was separated first.

## Acceptance

- Native scripts create, modify, save and reload scenes without a chat session or EditorNode.
- Native importers preserve UIDs, settings and external resource dependencies.
- The shared runtime exposes tools, approval, cancellation, timeout and terminal results to scripts and the existing local RPC transport.
- Human scene tools keep native history and conflict checks.
- Removed modules have no live callers, registrations, build steps or tests.
- User projects, installed addons, assets, credentials and pre-existing edits remain preserved.

## Verification

```powershell
.\solers_build.bat accesskit=no d3d12=no
$engine = (Resolve-Path .\bin\solers.windows.editor.dev.x86_64.console.exe).Path
& $engine --headless --test --test-case="*Solers*" --no-colors
python modules/solers_ai/tests/native_script_smoke.py $engine
prek run --from-ref 29b168421b73ea5ee12bc3bcc7202305066831cf --to-ref HEAD
```

Terrain unit: build, 5 focused cases / 38 assertions, and native CLI smoke passed. Independent authoring unit: build, 13 focused cases / 102 assertions, and native authoring/import smoke passed. The earlier full-suite baseline stalled in the old editor lifecycle. After removing that lifecycle, all 29 retained Solers cases / 233 assertions passed, including the real editor transaction contract.

Final verification and publication results are recorded in `decisions.tsv`. Historical stage 1 evidence lives in the [immutable snapshot](https://github.com/brandlll-lee/SolersEngine/tree/ad246154b38347d1916699c5b10bb0c8dc9d84db/reconstruction).

## Limits

AccessKit, D3D12, ANGLE, other operating systems and export templates are outside this local check. Group imports report `IMPORT_GROUP_REQUIRED`; their native editor workflow remains available. Some observation tools require the editor/debugger.

The three pre-existing edits to retired chat files are saved in `.git/solers-reconstruction-baseline.patch`. User project data was not migrated or removed. Automatic approval rejected deletion of obsolete local bundles, generated headers and disk inventory; these files remain outside Git.
