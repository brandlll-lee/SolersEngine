# Solers reconstruction

## Goal

External agents create, save, reload, run, and inspect games through native scripts. Reuse Godot runtime systems. Authoring must not require an embedded model session or EditorNode.

## Stages

1. Independent execution ownership and a native CLI baseline. Complete.
2. Independent authoring services, including scene commits and resource imports.
3. Runtime observation and human tools using the same services.

## Current work

1. Remove bundled terrain downloads, locks, install exceptions, tests, and packaging. Keep project addons intact. Verify the build and remaining addon contracts.
2. Register authoring services independently of the editor. Exercise scene edits, conflict checks, resource persistence, and imports from native scripts without a chat session or EditorNode.
3. Remove online generation providers and their UI after separating local imports. Verify imported resources, UIDs, and dependencies.
4. Remove embedded model loops, chat, provider setup, and their unused dependencies. Keep shared execution, diagnostics, and human inspection. Run native authoring and remaining engine tests.

Complete and commit each unit after its checks pass. Build with `./solers_build.bat accesskit=no d3d12=no`; unavailable platform drivers remain outside this verification. Preserve pre-existing edits before retiring their files.

## Stage 1

Scope: move the shared tool executor from the model session to its runtime owner. Preserve serial admission, permissions, cancellation, timeout, and terminal receipts. Exercise native `--headless --script` with real scene and resource files. Reuse existing entry points rather than add a CLI wrapper.

Affected code: `modules/solers_ai/core/solers_agent_session.*`, `modules/solers_ai/core/solers_agent_tools.cpp`, `modules/solers_ai/editor/solers_agent_runtime.*`, and relevant existing tests. Add a repeatable CLI integration check under `modules/solers_ai/tests/` and update usage docs after verification.

- [x] Build the unchanged working tree and record relevant test results.
- [x] Verify the native CLI can create a scene and resource, reload them in another process, and inspect runtime state without EditorNode.
- [x] Move executor ownership and update every caller. Remove session ownership and its obsolete getter/configuration path.
- [x] Verify session cancellation cannot cancel an external call. Verify execution, error, cancellation, timeout, and single terminal results without a model session.
- [x] Run affected tests, the complete Solers suite, and formatting checks. Review removed references.
- [x] Record exact commands, outcomes, and remaining boundaries.

Done: the runtime owns the shared executor; session teardown cannot destroy or cancel another caller's execution; native CLI integration passes with no editor or model session. Do not claim editor-bound import/transaction services are independent in this stage.

## Evidence

Use `decisions.tsv` for decisions. Resolve its historical `evidence/*` references within the [stage 1 snapshot](https://github.com/brandlll-lee/SolersEngine/tree/ad246154b38347d1916699c5b10bb0c8dc9d84db/reconstruction). Keep existing user edits intact. Commit or publish only when requested.

Stage 1 is complete. Verification commands:

```powershell
# Repository root
.\solers_build.bat accesskit=no d3d12=no
python modules/solers_ai/tests/native_script_smoke.py bin/solers.windows.editor.dev.x86_64.console.exe

# modules/solers_ai/tests/editor_layout_project
& ..\..\..\..\bin\solers.windows.editor.dev.x86_64.console.exe --headless --test '--test-case=*Solers*' --no-colors
```

- Build passed. The default build lacks AccessKit and D3D12 dependencies. ANGLE was also unavailable. These drivers are outside this verification.
- Full Solers suite: 83 cases and 795 assertions passed. Focused execution suite: 7 cases and 128 assertions passed.
- Native script integration, the documented example, and static checks passed. Original logs remain in the stage 1 snapshot.
- Session executor allocation, deletion, getter, and configuration forwarding were removed.
- Recorded build and test results include three pre-existing local edits listed in the snapshot's `evidence/baseline.json`. Those edits remain outside the reconstruction commits.
- Native `--script` already supported direct creation. This change verifies and documents that path; it does not introduce an isolated sandbox or move editor-bound authoring services. Direct scripts control their own result format and failure exits.

## Independent authoring

Native scripts register and use the engine importers, preserve import settings and UIDs, and save scene authority results without EditorNode. Scene scripts use ordinary RefCounted code.

Checks: Windows build passed with `accesskit=no d3d12=no`; native script smoke passed for PNG/GLB imports, stable UID, cross-process reload, scene editing and conflict rejection; 13 focused cases / 102 assertions passed; file checks passed. Full-suite baseline stalled in the existing editor scene subprocess, so it remains inconclusive. Group imports return `IMPORT_GROUP_REQUIRED`; they are not silently flattened.
