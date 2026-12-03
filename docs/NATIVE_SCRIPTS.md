# Native scripts

External agents can use the engine's existing script entry point. This path runs without the editor UI or an embedded model session.

Create a project directory with this `project.godot`:

```ini
config_version=5
```

Save `create.gd` in that directory:

```gdscript
extends SceneTree

func _initialize():
	var world = Node3D.new()
	world.name = "World"
	var scene = PackedScene.new()
	var error = scene.pack(world)
	world.free()
	if error == OK:
		error = ResourceSaver.save(scene, "res://world.tscn")
	print(JSON.stringify({"ok": error == OK, "path": "res://world.tscn", "error": error}))
	quit(0 if error == OK else 1)
```

From the repository root, run:

```powershell
$engine = (Resolve-Path .\bin\solers.windows.editor.dev.x86_64.console.exe).Path
& $engine --headless --path .\my-game --script res://create.gd
```

The script controls its JSON result and exit code. Read engine diagnostics as well as the result. Validate untrusted or generated source with `--check-only` before execution. Use the agent's process controls to stop a direct script process.

Run the integration check:

```powershell
python modules/solers_ai/tests/native_script_smoke.py $engine
```

It checks scene and resource creation, native authoring, PNG and GLB imports, stable UIDs, conflicts, reload in a new process, one running frame, parse errors, and explicit failure exits. An enabled editor plugin acts as a trap for accidental editor startup.

Use `SolersImportService.new().import_file({"path": "res://texture.png"})` to run the native importer. The result includes the resource UID, output files, and dependencies. Existing import options and UIDs are retained. Group imports report `IMPORT_GROUP_REQUIRED`.

Use `SolersScriptService.new().start_script("scene", {"target_path": "res://world.tscn", "source": source}, call_id)` for a scene transaction. The source extends `RefCounted` and defines `run(ctx)`. Modify `ctx.get_subject()` and call `ctx.mark_changed()`. Poll `poll_authority_script(result.data.poll_args)` while its status is `pending`, then call `complete_authority_script` with the same arguments. Conflicting file or editor changes reject publication.

These services run without `EditorNode` or a model session. In the editor, scene publication uses the existing editor history.

Scene authority scripts write through a task-local file scope. Declare generated files in `outputs`; their writes and UID sidecars remain staged until the subprocess exits and publication checks pass. Scene inputs, import metadata, outputs and editor revisions are checked for conflicts. An undeclared file write reports `SCRIPT_WRITE_DENIED`, including during synchronous publication callbacks. Failure, cancellation and timeout discard staged outputs. `OUTPUT_RECOVERY_REQUIRED` retains the task directory when output restoration fails.

The same write checks cover synchronous `scene.edit` callbacks. The scope is implemented in the Windows and Unix engine file APIs; this change was tested on Windows. It is not an OS sandbox. External programs, native extensions, pre-existing writable handles and deferred callbacks after editor publication are outside this guarantee. Direct `--script` execution and asset-authority scripts retain their existing permissions. Multi-file publication does not provide crash recovery.

In debug-enabled builds, GDScript execution errors report `SCRIPT_RUNTIME_ERROR` with `file`, `line` and `function`. Scene tasks discard staged changes on failure. Runtime scripts report errors from their own call stack. Warnings and a normal `null` return do not fail a task. Use `ctx.fail` for application-defined failures. A nonzero child exit rejects a successful result file, and a timeout stays terminal on later polls.

Editor scene receipts carry an opaque `revision`. Pass the receipt from `scene.inspect` to `scene.edit.expected_state` or `render.capture.source_state`. Re-read it after a conflict. Revisions change on recorded edits, undo/redo, history clearing and scene reopen; they are valid only in the issuing editor process. Script publication checks the same history revisions and the source-file hash. Native undo versions remain separate from these conflict checks. Direct object or file writes that bypass these services are outside this receipt contract.

## Shared execution

```gdscript
var runtime = SolersRuntime.new()
root.add_child(runtime)
var started = runtime.start_call("read", {"path": "res://world.tscn"}, "read-1")
if started.ok:
    var result = runtime.poll_call("read-1")
    while result.get("data", {}).get("status", "") == "pending":
        await process_frame
        result = runtime.poll_call("read-1")
    print(JSON.stringify(result))
runtime.free()
```

`list_tools()` returns the actual catalog. `get_permissions().list_pending_requests()` exposes approval requests. The host can approve or reject a request. `cancel_call(call_id)` only cancels that script's current call. A terminal result is read once; a second read reports `CALL_NOT_FOUND`. The default timeout is 30 seconds. Pass a positive millisecond timeout as the fourth `start_call` argument.

`start_rpc(args)` starts the existing authenticated local RPC transport. It shares the executor with script calls and retains its current wire protocol. `stop_rpc()` stops that listener. Adding the runtime Node to the tree polls it each frame; an unattached host must call `poll()`.

## Scene workspaces

`SceneWorkspace.create_scene(root)` takes ownership of a native node tree. Set its `res://` path and call `save()`. `SceneWorkspace.open_scene(path)` returns the existing workspace when it is already open. `get_root()` returns the live root used by the editor. Keep the workspace reference while using that root.

Workspace persistence checks the source SHA and preserves the scene UID. An external file change returns `ERR_BUSY`. Raw node edits retain native script semantics; use the existing authoring task boundary for permissions, staged publication and execution receipts. Editor history remains the owner of human undo.

## Runtime transform recovery

Use `ctx.set_transform(node, transform)` for recoverable local Node3D transform changes. The node must belong to the context subject. Each active context reserves its touched transforms. Failure, cancellation and timeout restore the original transform if it still equals the context's last write. A deleted node or a different current value produces a recovery conflict and is left unchanged.

Runtime receipts include `recovery.scope`, `recorded`, `committed`, `restored`, `conflicts` and `complete`. These fields describe context transforms only. Direct script writes, callbacks, physical simulation, audio and network effects are outside this contract. Cancellation detaches the task's script instance before recovery so its pending awaits cannot resume.

## Exported games

Debug export templates include the runtime script context and native debugger bridge. The editor-only authoring and RPC services stay in the editor build. External hosts can send runtime requests through the native remote debugger in debug builds.

Release exports run ordinary game scripts and include scene workspaces. They do not accept `--remote-debug`. Dynamic Agent scripts require debug-enabled builds with native execution diagnostics. A direct bridge request in a release build reports `SCRIPT_DIAGNOSTICS_UNAVAILABLE` before execution.

Build Windows templates and run the export check:

```powershell
python -m SCons platform=windows target=template_debug tests=no debug_symbols=no num_jobs=8 accesskit=no d3d12=no angle=no
python -m SCons platform=windows target=template_release tests=no debug_symbols=no num_jobs=8 accesskit=no d3d12=no angle=no
python -B modules/solers_ai/tests/export_runtime_smoke.py $engine bin/solers.windows.template_debug.x86_64.exe bin/solers.windows.template_release.x86_64.exe
```
