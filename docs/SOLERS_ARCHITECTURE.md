# Solers architecture

External agents own model choice, reasoning, conversation and asset acquisition. Native engine scripts own authoring.

```text
Claude / Codex
      ↓ native --script
SolersRuntime / SolersScriptService / SolersImportService
      ↓
Godot Node, Resource, SceneTree, importers, rendering, physics and audio
      ↑
Godot editor tools and UndoRedo
```

## Ownership

- `SolersRuntime` owns the registry, serial executor, permissions, observations and existing RPC/MCP adapter. Add the Node to a SceneTree or call `poll()` explicitly. It retains a terminal call until its caller reads the result. RPC and script calls share the execution slot.
- `SolersScriptService` validates source, stages scene edits, checks file and editor state, and publishes completed work. Native scripts run without EditorNode. When an editor owns the scene, publication uses its UndoRedo history.
- `SolersImportService` invokes Godot importers and preserves import settings, resource UIDs and dependencies. The importer registry is initialized independently of EditorNode. Group imports report an explicit error.
- The native Godot editor owns human scene inspection, property editing and debugging. It reads the same project resources. External edits to an open project require its normal filesystem refresh; scene transactions reject stale editor state.
- `SolersToolExecutor` owns approval, cancellation, timeout and a terminal receipt. Native script callers decide where to retain returned results. Runtime observations use the existing bounded event buffer. Process diagnostics go to standard output.

## Boundaries

Project paths, tool schemas, source hashes and permissions remain checked at their existing boundaries. A direct native script has the process user's access. The tool permission manager is not a sandbox for arbitrary GDScript.

Existing Godot project formats, resources and installed addons remain supported by the underlying engine. Project addons use normal GDExtension and EditorPlugin loading. This does not promise compatibility for removed Solers chat-specific classes.

Some observation and interactive editing tools still require a live editor/debugger. Independent creation, scene transactions and resource import use native scripts. See [Native scripts](NATIVE_SCRIPTS.md) for executable examples and [the plan](../reconstruction/plan.md) for measured verification.
