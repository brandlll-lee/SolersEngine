#!/usr/bin/env python3
"""Exercise native script authoring in separate engine processes."""

import json
import subprocess
import sys
import tempfile
from pathlib import Path

CREATE = """extends SceneTree

func _initialize():
	var world = Node3D.new()
	world.name = "World"
	var mesh = MeshInstance3D.new()
	mesh.name = "Box"
	mesh.position = Vector3(1, 2, 3)
	mesh.mesh = BoxMesh.new()
	var material = StandardMaterial3D.new()
	material.albedo_color = Color(0.25, 0.5, 0.75)
	if ResourceSaver.save(material, "res://box.tres") != OK:
		quit(1)
		return
	mesh.material_override = load("res://box.tres")
	world.add_child(mesh)
	mesh.owner = world
	var scene = PackedScene.new()
	var packed = scene.pack(world)
	world.free()
	if packed != OK or ResourceSaver.save(scene, "res://world.tscn") != OK:
		quit(1)
		return
	print(JSON.stringify({"created": true, "editor": Engine.is_editor_hint()}))
	quit()
"""

INSPECT = """extends SceneTree

func _initialize():
	var scene = load("res://world.tscn") as PackedScene
	if scene == null:
		quit(1)
		return
	var world = scene.instantiate()
	root.add_child(world)
	var box = world.get_node("Box") as MeshInstance3D
	var valid = box != null and box.owner == world and box.position == Vector3(1, 2, 3)
	valid = valid and box.mesh is BoxMesh
	valid = valid and box.material_override.resource_path == "res://box.tres"
	valid = valid and box.material_override.albedo_color.is_equal_approx(Color(0.25, 0.5, 0.75))
	await process_frame
	print(JSON.stringify({"reloaded": valid, "running": world.is_inside_tree(), "editor": Engine.is_editor_hint()}))
	quit(0 if valid else 1)
"""

AUTHOR = """extends SceneTree

func _initialize():
	_run.call_deferred()

func _run():
	var importer = SolersImportService.new()
	var image = Image.create(8, 8, false, Image.FORMAT_RGBA8)
	image.fill(Color.RED)
	assert(image.save_png("res://texture.png") == OK)
	var imported = importer.import_file({"path": "res://texture.png"})
	assert(imported.ok, str(imported))
	var model = importer.import_file({"path": "res://model.glb"})
	assert(model.ok and load("res://model.glb") is PackedScene, str(model))
	var uid = imported.data.uid
	var repeated = importer.import_file({"path": "res://texture.png"})
	assert(repeated.ok and repeated.data.uid == uid, str(repeated))
	assert(load("res://texture.png") is Texture2D)
	var rejected = importer.import_file({"path": "res://texture.png", "expected_sha256": "stale"})
	assert(not rejected.ok and rejected.error.code == "STATE_CONFLICT")
	var service = SolersScriptService.new()
	var code = "extends RefCounted\\nfunc run(ctx):\\n\\tctx.get_subject().get_node(\\\"Box\\\").position.x = 9\\n\\tctx.mark_changed()\\n\\treturn {\\\"edited\\\": true}\\n"
	var started = service.start_script("scene", {"target_path": "res://world.tscn", "source": code}, "native-edit")
	assert(started.ok, str(started))
	var args = started.data.poll_args
	var result = service.poll_authority_script(args)
	while result.get("data", {}).get("status", "") == "pending":
		await process_frame
		result = service.poll_authority_script(args)
	assert(result.ok and result.data.saved, str(result))
	service.complete_authority_script(args)
	var scene = ResourceLoader.load("res://world.tscn", "", ResourceLoader.CACHE_MODE_IGNORE_DEEP)
	var world = scene.instantiate()
	assert(world.get_node("Box").position.x == 9)
	world.free()
	started = service.start_script("scene", {"target_path": "res://world.tscn", "source": code}, "native-conflict")
	assert(started.ok, str(started))
	var content = FileAccess.get_file_as_string("res://world.tscn")
	FileAccess.open("res://world.tscn", FileAccess.WRITE).store_string(content + "\\n; external edit\\n")
	args = started.data.poll_args
	result = service.poll_authority_script(args)
	while result.get("data", {}).get("status", "") == "pending":
		await process_frame
		result = service.poll_authority_script(args)
	assert(not result.ok and result.error.code == "STATE_CONFLICT", str(result))
	service.complete_authority_script(args)
	print(JSON.stringify({"imported": true, "edited": true, "conflict": true, "uid": uid, "editor": Engine.is_editor_hint()}))
	quit()
"""

VERIFY_IMPORT = """extends SceneTree

func _initialize():
	var config = ConfigFile.new()
	assert(config.load("res://texture.png.import") == OK)
	var uid = config.get_value("remap", "uid")
	assert(ResourceLoader.load(uid) is Texture2D)
	var world = load("res://world.tscn").instantiate()
	assert(world.get_node("Box").position.x == 9)
	world.free()
	print(JSON.stringify({"reloaded": true, "uid": uid, "editor": Engine.is_editor_hint()}))
	quit()
"""


EDITOR_TRAP = """@tool
extends EditorPlugin

func _enter_tree():
	FileAccess.open("res://editor_started", FileAccess.WRITE).store_string("started")
"""


def run(editor: Path, project: Path, script: str, *options: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [str(editor), "--headless", "--path", str(project), "--script", script, *options],
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=30,
        check=False,
    )


def result(process: subprocess.CompletedProcess[str]) -> dict[str, object]:
    assert process.returncode == 0, process.stdout + process.stderr
    assert "SCRIPT ERROR" not in process.stderr, process.stderr
    rows: list[dict[str, object]] = [json.loads(line) for line in process.stdout.splitlines() if line.startswith("{")]
    assert len(rows) == 1, process.stdout
    return rows[0]


def main() -> None:
    editor = Path(sys.argv[1]).resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="solers-native-script-") as directory:
        project = Path(directory)
        plugin = project / "addons" / "probe"
        plugin.mkdir(parents=True)
        (project / "project.godot").write_text(
            'config_version=5\n[editor_plugins]\nenabled=PackedStringArray("res://addons/probe/plugin.cfg")\n',
            encoding="utf-8",
        )
        (plugin / "plugin.cfg").write_text('[plugin]\nname="Probe"\nscript="probe.gd"\n', encoding="utf-8")
        (plugin / "probe.gd").write_text(EDITOR_TRAP, encoding="utf-8")
        (project / "create.gd").write_text(CREATE, encoding="utf-8")
        (project / "model.glb").write_bytes(
            (Path(__file__).resolve().parents[3] / "tests/data/models/suzanne.glb").read_bytes()
        )
        (project / "inspect.gd").write_text(INSPECT, encoding="utf-8")
        (project / "author.gd").write_text(AUTHOR, encoding="utf-8")
        (project / "verify_import.gd").write_text(VERIFY_IMPORT, encoding="utf-8")
        (project / "invalid.gd").write_text("extends SceneTree\nfunc _initialize(:\n", encoding="utf-8")
        (project / "error.gd").write_text(
            'extends SceneTree\nfunc _initialize():\n\tprinterr("expected failure")\n\tquit(7)\n',
            encoding="utf-8",
        )
        created = result(run(editor, project, "res://create.gd"))
        assert created == {"created": True, "editor": False}, created
        reloaded = result(run(editor, project, "res://inspect.gd"))
        assert reloaded == {"reloaded": True, "running": True, "editor": False}, reloaded
        authoring = result(run(editor, project, "res://author.gd"))
        assert authoring["imported"] and authoring["edited"] and authoring["conflict"] and not authoring["editor"]
        persisted = result(run(editor, project, "res://verify_import.gd"))
        assert persisted == {"reloaded": True, "uid": authoring["uid"], "editor": False}, persisted
        assert not (project / "editor_started").exists(), "An editor plugin ran during script execution"
        invalid = run(editor, project, "res://invalid.gd", "--check-only")
        assert invalid.returncode != 0, invalid.stdout + invalid.stderr
        failed = run(editor, project, "res://error.gd")
        assert failed.returncode == 7 and "expected failure" in failed.stderr, failed
        print(
            json.dumps({
                "create": created,
                "reload": reloaded,
                "authoring": authoring,
                "parse_error_exit": invalid.returncode,
                "explicit_error_exit": failed.returncode,
            })
        )


if __name__ == "__main__":
    main()
