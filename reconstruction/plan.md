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

## Completed unit: scene state revisions

Goal: reject stale scene edits, script publication and editor capture requests after editing, undo/redo, branching and scene reopen. Keep native undo and saved-version behavior.

Ownership: the existing history manager advances revisions from native history signals. Receipts include its instance identity, the history revision and shared-resource history revision. History removal/recreation and clearing also invalidate receipts. All affected consumers use this owner; remove undo-version conflict checks and permissive receipt fallbacks.

Acceptance: reproduce the branch collision on the baseline; reject it after the fix. Verify ordinary conflicts, mixed native menu undo/redo, merged actions, clearing history, reopening a scene, script round-trip conflicts with unchanged target bytes, shared-resource changes and stale editor captures. Keep standalone scene/import/RPC smoke passing. File-write isolation remains outside this unit and its probe gate stays FAIL.

Delivery: migrate schemas, producers, callers and tests together. Run the J8 build with the established driver exclusions, complete Solers tests, native smoke and the isolation probe. Run publication hooks twice. Remove task-only artifacts. Commit one independently verifiable change; preserve pre-existing unrelated edits.

Results: the history gate now passes. Old requests are rejected after branching, merged actions, history clearing, explicit unsaved marking, shared-resource edits and scene reopen. A script is rejected after an edit/undo/save round trip even when the target SHA is unchanged. Native menu undo/redo still produces `3,2,1,0,1,2,3`. Stale and missing editor capture receipts are rejected before rendering. The resource fixture passes; the cross-scene file-write gate still fails and keeps the full isolation probe exit at 2.

Checks: Windows J8 build (`accesskit=no d3d12=no`), 29 Solers cases / 233 assertions, native scene/import/RPC smoke and affected hooks passed. No GPU pixel readback was tested. One initial concurrent fixture import exited during editor teardown (`EditorNode::is_cmdline_mode`); sequential probes passed twice. Its cause remains INCONCLUSIVE. Probe projects and processes were removed; existing unrelated edits and artifacts remain untouched.

## Completed phase: authoring execution boundaries

Scope: retain stale-receipt rejection; protect formal project files across scene-script failure, cancellation, timeout and publication; reproduce concurrent import teardown; verify actual GPU capture pixels. This phase does not complete world-state ownership migration.

Order:

1. Compare a task-local project with an engine file-access boundary using the existing callback fixture and an absolute-path write. Keep the smallest mechanism that covers measured file opens, saves, directory mutations and publication callbacks. Stage declared outputs. Preserve UIDs, dependency conflicts, approval and cancellation. OS processes and native extensions are not a security sandbox claim.
2. Reproduce import teardown with bounded concurrent imports in separate temporary projects. Fix its lifecycle owner only after locating the failing callback. Keep the reproduction as a regression check.
3. Run the capture service with the installed GPU renderer. Read the saved PNG, verify known pixels, its hash, dimensions and stale-source rejection. A pending receipt or a dummy renderer is insufficient evidence.

Acceptance: all history/resource/cross-scene gates pass; failed or cancelled writes preserve source bytes and UIDs; valid scene and declared-output publication reloads in a fresh process; bounded concurrent imports exit cleanly; GPU evidence contains the expected image. Record unsupported cases explicitly.

Delivery: independently verifiable commits with relevant build/tests and cleanup. Use this plan, append important decisions, retain reproducible tests, and preserve pre-existing edits. Run publication hooks twice and the J8 build/full Solers suite on the final commits. Do not push in this phase.

### File publication results

- A copied project isolated `res://` writes but allowed an absolute path to overwrite the source. Use an engine file-access scope for scene-authority tasks and synchronous editor publication/edit callbacks.
- Declared outputs and UID sidecars stay in the task directory. Publish only after child exit, input/output hash checks and scene-revision checks. Restore outputs on publication failure; retain recovery files if restoration fails.
- The isolation probe passes all three gates. Native undo/redo stays ordered; B stays at x=0 on disk with the same UID, while the unsaved editor B stays at x=7. Direct writes, directory mutations, UID replacement and publication callbacks are rejected. Explicit failure, timeout, cancellation and output conflicts preserve formal output files and sidecars. Fresh-process reload passes.
- Windows J8 build, 30 Solers cases / 246 assertions, native scene/import/RPC/permission/cancel/timeout smoke and affected hooks pass.
- Removed the result-file readiness shortcut: publication waits for process exit. Replaced direct declared-output writes with staging. No module became unused in this unit.
- Limits: this is an engine API boundary, not an OS sandbox. Native extensions, external programs, pre-existing writable handles, deferred callbacks after publication and multi-file crash recovery remain outside support. Unix changes are untested. Some GDScript runtime diagnostics still return successful task results; use explicit `ctx.fail` for verified rollback.
- Successful probes remove their temporary projects. Automatic approval blocked removal of the failed-run directory `solers-gpu-x9dr3qws`; it remains local. Existing unrelated edits and artifacts remain preserved.

### Import and GPU results

- Concurrent import check: 12 temporary projects, four workers, all exit successfully. The original teardown crash did not recur. Its cause remains INCONCLUSIVE; no import lifecycle fix is claimed.
- GPU check: NVIDIA GeForce RTX 4050 Laptop GPU, `gl_compatibility`. Red and blue captures have the expected center pixels, 1024x1024 dimensions and receipt-matched SHA-256 hashes. Changing the scene during capture rejects the pending result.
- Retain both checks in the existing test directory. Temporary projects and capture images are removed after successful runs. Other GPUs, Vulkan and D3D12 remain untested.

## Completed unit: script execution outcomes

Goal: script failures must not produce successful task receipts or publish scene changes. Preserve normal null returns, warnings, cancellation, deadlines and task identity.

Baseline: on `2ccb992d68`, an array bounds error after setting Box.x to 42 returned `ok=true` and saved x=42. A direct `call_script_task` returned success while Godot printed the same script error.

Scope: reuse native script diagnostics in the shared script context; migrate authority and runtime execution to the shared call boundary. Cover synchronous and resumed errors, nested calls, task attribution and nonzero child exit after a result is written. Keep terminal timeout results stable. Remove duplicate call/error branches and obsolete documentation in the same commit.

Acceptance: runtime errors report source, line and function; failed scene tasks preserve scene/output/UID bytes; warnings and null returns succeed; unrelated runtime tasks stay independent; a failed process cannot publish a success file; repeated timeout polls stay failed. Run the existing native, isolation and full Solers checks. Record key decisions here and in `decisions.tsv`; retain tests in the existing test directory.

Results: scene execution checks pass for synchronous and resumed errors, unchanged scene/output/UID bytes, null returns, warnings, a success file followed by exit 7, and repeated timeout polling. Runtime checks pass for synchronous errors and a resumed call into a separate helper script; a concurrent valid task succeeds. Native smoke, the three isolation gates, and 31 Solers cases / 266 assertions pass on the Windows J8 build.

Ownership: `SolersScriptContext` listens to native script diagnostics for its lifetime. A dedicated authority subprocess owns its script errors. Runtime contexts match their unique script path in the call stack. Runtime and authority callers use the same call boundary. Removed the duplicate runtime call/error branch and the obsolete diagnostic limitation from the usage guide. No module became unused.

Limits: running-game mutations are not rolled back. This check uses the debug-enabled Windows editor build; release/export builds and other operating systems remain untested. The prior import teardown failure remains INCONCLUSIVE. Test projects and subprocesses are cleaned up by the test harness.

Next unit: move one complete scene create/open/query/edit/save/reload path to an editor-independent state owner, with UI and scripts sharing its state. Do not claim state ownership migration from this execution fix.

## Phase: shared scenes and runtime recovery

Baseline: `cba1b5b65f34f8173c5961f64effedfe58694fa0`. Preserve existing local edits. Apply pstack's verifiable-unit and boundary rules.

1. Move scene-root ownership and persistence into a scene workspace. Migrate editor records and authority publication to that owner. Native scripts and human tools must reference the same root. Verify standalone create/open/edit/save/reload, file conflicts, UID retention, shared identity and editor history. Remove the replaced root/path ownership.
2. Add recovery for runtime transforms written through the script context. On failure, cancellation or timeout, restore recorded transforms only when their last written value still matches. Report deleted targets and conflicting writes. Keep arbitrary scripts and physical/audio/network state outside this recovery contract. Verify success, failure, cancellation, timeout, concurrent change and delayed execution.
3. Separate editor-only sources from the runtime module. Build and exercise Windows editor and export configurations. Verify actual exported execution. Check available hosts before claiming other-system coverage; unavailable systems remain INCONCLUSIVE. Keep module availability and runtime safety explicit.

Each unit requires focused real checks before the next starts. Run full Solers regression and existing isolation checks after integration. Retain only repeatable tests and key results. No remote push is requested for this phase.

### Scene ownership results

Standalone workspace creation, shared identity, modification, saving, UID retention, source-file conflict rejection and fresh-process reload pass. The editor adopts a pre-opened workspace and keeps its reference through agent publication. Existing native authoring smoke and all isolation gates pass. Native undo/redo still gives `3,2,1,0,1,2,3`. The full Windows suite passes: 31 cases / 266 assertions.

Removed root/path fields and disposal from editor scene records and duplicate authority disposal. Workspace references own scene roots. Human undo remains in the native history manager; this unit does not move the whole editor transaction layer.

The import teardown error recurred three times. A static documentation-cache callback runs after EditorNode disposal. Cache entry points now check their owner lifetime. The isolation check and 12 concurrent imports pass afterward. Keep the prior incident's historical verdict; this is the newly reproduced path.

### Runtime recovery results

Context-owned local Node3D transform writes commit on success. Explicit failure, native script errors, cancellation and timeout restore recorded transforms. Repeated writes restore the first value. Concurrent contexts cannot reserve the same transform. External transform changes and deleted targets report incomplete recovery and remain untouched. Cancellation detaches the script instance and clears pending native awaits before restoration.

Baseline recovery test failed seven assertions. After implementation, 32 Solers cases / 304 assertions pass. Script execution smoke still proves source/output/UID preservation and terminal outcomes. Replaced the timeout/cancel cleanup branches with shared terminal settlement.

Support is limited to `ctx.set_transform`. Direct node writes, callback side effects, physical history, audio and network operations are not rolled back. A synchronous script that blocks the main thread still requires stopping its game process.

### Export and integration results

Windows debug and release templates build with the runtime context and debugger bridge. Editor-only authoring and RPC sources remain outside template builds. Runtime and authoring execution now call the shared context boundary; removed the runtime dependency on the editor-only script service and its duplicate call implementation.

Actual debug and release exports start and load a workspace from their packed project. The exported debug game accepts native debugger requests. Successful transforms persist; explicit failure, native script errors, timeout and cancellation restore recorded transforms. A later query confirms the committed value. Release runs ordinary game scripts and rejects remote debugging. Dynamic Agent scripts require debug-enabled diagnostics; release bridge requests reject before execution.

The workspace regression exposed a binary `.scn` UID change after saving in a new process. Runtime UID lookup now uses the native format loaders when the UID map lacks the path. Removed the workspace's text-format-specific fallback. Text and binary scene UIDs remain stable across process restart and save. The runtime timeout fixture now allows compilation before testing an elapsed deadline; its former 1 ms deadline could expire before the first write under build load.

Integration checks pass: Windows J8 editor build, 32 Solers cases / 304 assertions, standalone workspace lifecycle, native authoring/import/RPC smoke, script failure outcomes, all three isolation gates and 12 imports with four workers. GPU capture again passes real red/blue pixel, hash and stale-receipt checks on the RTX 4050 compatibility renderer. Affected publication hooks pass.

Other operating systems remain INCONCLUSIVE. Only Docker's WSL distribution is present and its engine is unavailable; no Linux or macOS runtime was tested. No cross-platform or MCP performance advantage is claimed. Human undo remains editor-owned. Recovery covers context-owned Node3D transforms only.

Temporary test projects and processes are removed by the harnesses. Verified template executables remain available in `bin`. Automatic approval rejected removal of 4,979 template intermediate objects/libraries (3,288,661,471 bytes), plus four small linker artifacts. They remain local and outside Git. Existing user changes, evidence and backups remain preserved. No remote push is requested.

## Verification

```powershell
.\solers_build.bat accesskit=no d3d12=no
$engine = (Resolve-Path .\bin\solers.windows.editor.dev.x86_64.console.exe).Path
& $engine --headless --test --test-case="*Solers*" --no-colors
python modules/solers_ai/tests/native_script_smoke.py $engine
python -B modules/solers_ai/tests/authoring_isolation_probe.py $engine
python -B modules/solers_ai/tests/script_execution_smoke.py $engine
python -B modules/solers_ai/tests/scene_workspace_smoke.py $engine
python -B modules/solers_ai/tests/import_lifecycle_smoke.py $engine
python -B modules/solers_ai/tests/gpu_capture_smoke.py $engine
python -B modules/solers_ai/tests/export_runtime_smoke.py $engine bin/solers.windows.template_debug.x86_64.exe bin/solers.windows.template_release.x86_64.exe
prek run --from-ref cba1b5b65f34f8173c5961f64effedfe58694fa0 --to-ref HEAD
```

Terrain unit: build, 5 focused cases / 38 assertions, and native CLI smoke passed. Independent authoring unit: build, 13 focused cases / 102 assertions, and native authoring/import smoke passed. The earlier full-suite baseline stalled in the old editor lifecycle. After removing that lifecycle, all 29 retained Solers cases / 233 assertions passed, including the real editor transaction contract.

Final verification and publication results are recorded in `decisions.tsv`. Historical stage 1 evidence lives in the [immutable snapshot](https://github.com/brandlll-lee/SolersEngine/tree/ad246154b38347d1916699c5b10bb0c8dc9d84db/reconstruction).

## Limits

AccessKit, D3D12, ANGLE and other operating systems are outside this local check. Windows debug/release exports are verified. Group imports report `IMPORT_GROUP_REQUIRED`; their native editor workflow remains available. Runtime Agent scripts require a debug-enabled game build. Some observation tools require the editor/debugger.

The three pre-existing edits to retired chat files are saved in `.git/solers-reconstruction-baseline.patch`. User project data was not migrated or removed. Automatic approval rejected deletion of obsolete local bundles, generated headers and disk inventory; these files remain outside Git.
