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

## Completed experiment: authoring isolation

Scope: test the current engine before moving scene ownership. Keep production code unchanged. Compare cached in-process drafts, deep uncached drafts, and the existing script subprocess where applicable.

- History: interleave native editor edits and agent scripts; verify undo/redo order, stale rejection, and edit/undo/branch revision reuse.
- Resources: load two scenes sharing one external material; measure object identity, memory and disk changes, UID stability, and failure behavior for draft edits.
- Reentry: run a tool-script callback from scene A that changes B; inspect both live state and project files after a failed task. Bound execution and verify cleanup. Do not introduce scene locks for the experiment.

Completion: each experiment reports measured facts and a support verdict. A reproduced isolation failure is a valid experiment result, not a supported guarantee. Keep repeatable probes in the existing test directory. Record important findings in `decisions.tsv`. Do not migrate callers until the required isolation boundary is demonstrated.

Checks: run the isolation probe and existing native smoke against the current local engine; run affected formatting checks. Remove the probe's temporary projects and processes. This unit does not publish a release or change the production engine.

```powershell
python -B modules/solers_ai/tests/authoring_isolation_probe.py $engine
# Exit 0: all measured gates pass. Exit 2: measured isolation requirements fail.
```

Measured results:

- History: native editor menu undo/redo produced `3,2,1,0,1,2,3`; ordinary stale edits and conflicting agent publication were rejected. Undo followed by a different edit reused the native version and accepted a stale `scene.edit` request. A test-local increasing sequence detected the branch; production does not use it.
- Resources: cached and shallow uncached drafts changed the live shared material after discard. Deep uncached loading isolated this fixture and retained internal aliases and the material UID. An aborted script subprocess left the live material and source files unchanged.
- Callbacks: an exported `@tool` setter in A changed B in memory and on disk in-process. In a subprocess, it preserved the editor's unsaved B in memory but rewrote B on disk before `PROBE_ABORT`; B's file UID was lost. A fresh headless process reloaded the changed B at x=91. A's file and the material stayed unchanged.
- Verdict: history gate FAIL; fixture resource gate PASS; cross-scene callback gate FAIL. The probe exits 2 intentionally. A process boundary is not a project-file sandbox. No production interception or general rollback guarantee has been established. Locked-scene contention and arbitrary tool scripts remain INCONCLUSIVE; the current engine has no workspace lock to test.

Verification: baseline Solers suite passed (29 cases / 233 assertions); native smoke and affected prek hooks passed. Repeated probes reproduced the same gate results and fresh-process state. Probe projects and engine processes were removed after each run.

Controlled file publication remains a later unit. Do not begin broad scene-owner migration until that boundary is proven.

Local artifact: SHA-256 `6B52439D2BCEFF42E6648877771CE1619B0EEA6904CC427BBAA3E66DC28235B4` for `bin/solers.windows.editor.dev.x86_64.exe`; it reports `4.7.1.stable.custom_build.2dd84babd`. This unit changes tests and records only; no fresh engine build was run.

## Current unit: scene state revisions

Goal: reject stale scene edits, script publication and editor capture requests after editing, undo/redo, branching and scene reopen. Keep native undo and saved-version behavior.

Ownership: the existing history manager advances revisions from native history signals. Receipts include its instance identity, the history revision and shared-resource history revision. History removal/recreation and clearing also invalidate receipts. All affected consumers use this owner; remove undo-version conflict checks and permissive receipt fallbacks.

Acceptance: reproduce the branch collision on the baseline; reject it after the fix. Verify ordinary conflicts, mixed native menu undo/redo, merged actions, clearing history, reopening a scene, script round-trip conflicts with unchanged target bytes, shared-resource changes and stale editor captures. Keep standalone scene/import/RPC smoke passing. File-write isolation remains outside this unit and its probe gate stays FAIL.

Delivery: migrate schemas, producers, callers and tests together. Run the J8 build with the established driver exclusions, complete Solers tests, native smoke and the isolation probe. Run publication hooks twice. Remove task-only artifacts. Commit one independently verifiable change; preserve pre-existing unrelated edits.

Results: the history gate now passes. Old requests are rejected after branching, merged actions, history clearing, explicit unsaved marking, shared-resource edits and scene reopen. A script is rejected after an edit/undo/save round trip even when the target SHA is unchanged. Native menu undo/redo still produces `3,2,1,0,1,2,3`. Stale and missing editor capture receipts are rejected before rendering. The resource fixture passes; the cross-scene file-write gate still fails and keeps the full isolation probe exit at 2.

Checks: Windows J8 build (`accesskit=no d3d12=no`), 29 Solers cases / 233 assertions, native scene/import/RPC smoke and affected hooks passed. No GPU pixel readback was tested. One initial concurrent fixture import exited during editor teardown (`EditorNode::is_cmdline_mode`); sequential probes passed twice. Its cause remains INCONCLUSIVE. Probe projects and processes were removed; existing unrelated edits and artifacts remain untouched.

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
