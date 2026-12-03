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
        (project / "inspect.gd").write_text(INSPECT, encoding="utf-8")
        (project / "invalid.gd").write_text("extends SceneTree\nfunc _initialize(:\n", encoding="utf-8")
        (project / "error.gd").write_text(
            'extends SceneTree\nfunc _initialize():\n\tprinterr("expected failure")\n\tquit(7)\n',
            encoding="utf-8",
        )
        created = result(run(editor, project, "res://create.gd"))
        assert created == {"created": True, "editor": False}, created
        reloaded = result(run(editor, project, "res://inspect.gd"))
        assert reloaded == {"reloaded": True, "running": True, "editor": False}, reloaded
        assert not (project / "editor_started").exists(), "An editor plugin ran during script execution"
        invalid = run(editor, project, "res://invalid.gd", "--check-only")
        assert invalid.returncode != 0, invalid.stdout + invalid.stderr
        failed = run(editor, project, "res://error.gd")
        assert failed.returncode == 7 and "expected failure" in failed.stderr, failed
        print(
            json.dumps({
                "create": created,
                "reload": reloaded,
                "parse_error_exit": invalid.returncode,
                "explicit_error_exit": failed.returncode,
            })
        )


if __name__ == "__main__":
    main()
