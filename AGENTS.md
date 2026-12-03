# Solers

## Direction

- Build for external agents such as Claude and Codex. Native scripts create, edit, save, run, and verify games.
- Reuse Godot rendering, physics, audio, Node, Resource, and SceneTree. Make authoring services run independently of the editor UI.
- Human tools use the same services to inspect, edit, and take control. Keep one authoritative world state.
- External agents own models, conversations, and asset acquisition. Engine services own imports, UIDs, resource dependencies, and execution. Use native GDExtension for project extensions.

## Workflow

- Read affected code, callers, build steps, and tests first. Verify behavior when docs conflict with code. Preserve user changes.
- Plan multi-stage work with scope, dependencies, completion criteria, and checks. Execute simple changes directly.
- Capture a baseline before changes. Test the riskiest unknown first. Compare small prototypes for unresolved designs; keep settled decisions.
- Complete one verifiable unit at a time: hypothesis → minimal change → real check → retain or revert only your change.
- Keep each commit independently verifiable. Include its checks and evidence.
- Migrate callers and remove replaced implementations in the same change. Adding editor APIs alone does not complete the refactor.
- Preserve boundary validation, permissions, cancellation, timeouts, conflict checks, and execution evidence. Inspect mixed responsibilities before deletion.
- Implement only the current task. Reuse existing code. Add abstractions only when needed. Prevent recurring errors with tests or types.

## Cleanup gate

- Every change must remove code and modules it makes unused. Check callers, registrations, build files, dependencies, tests, configuration, assets, and docs. Complete cleanup before the next unit.
- Once code is confirmed unused, delete it completely in the same change. Remove obsolete APIs, modules, wrappers, and compatibility paths. Do not defer cleanup or retain code for possible future use. Preserve behavior required by active callers.
- Verify that removed symbols and modules have no remaining references. Run affected build and behavior checks. A unit is incomplete until its cleanup passes these checks.
- Before handoff, delete task-generated files that no longer serve delivery, verification, or active development. Check temporary files, obsolete builds, duplicate caches, and redundant logs. Keep only necessary artifacts and evidence. Verify deletion targets and preserve user data.

## Records

Paths are relative to this repository:

- `reconstruction/plan.md`: One execution plan. Keep scope, dependencies, acceptance checks, reproducible commands, key results, and validation gaps here.
- `reconstruction/decisions.tsv`: Important decisions and checkpoints only. Tab-separated columns: `ts phase decision why evidence result`. Append corrections; preserve earlier rows.
- Keep repeatable tests and scripts in existing test directories.

Commit raw evidence only when review needs it. Keep routine logs and machine inventories local; delete them when no longer needed.

Before removing committed evidence, link its references to an immutable commit and verify they resolve. Exclude secrets and private data. Avoid duplicate reports.

## Verification

- Windows build: `./solers_build.bat`. Tests: “Test the Solers Module” in `README.md`. Publication checks: `CONTRIBUTING.md`.
- Check real behavior. For authoring changes, verify creation, saving, reloading, running, and observation. Compilation alone is insufficient.
- `--headless --editor` still starts the editor. It does not prove independence from `EditorNode`.
- Report checks performed and gaps. Mark uncertain results `INCONCLUSIVE`. Stop when completion criteria pass.

References: [pstack](https://github.com/cursor/plugins/tree/main/pstack) · [AGENTS.md](https://agents.md/)
