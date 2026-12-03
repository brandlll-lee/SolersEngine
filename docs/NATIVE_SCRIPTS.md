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

It checks scene and resource creation, persistence, reload in a new process, one running frame, parse errors, and explicit failure exits. An enabled editor plugin acts as a trap for accidental editor startup.

This entry point uses native Godot objects. Solers scene transactions and asset import services still require the editor. Their independent service lifecycle is the next reconstruction stage.
