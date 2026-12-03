#!/usr/bin/env python3
"""Verify scene capture pixels and revision conflicts with a real renderer."""

import json
import sys
import tempfile
from pathlib import Path

from native_script_smoke import result, run

PLUGIN = """@tool
extends EditorPlugin

func _enter_tree():
	if not OS.get_cmdline_args().has("--import"):
		check.call_deferred()

func check():
	while EditorInterface.get_resource_filesystem().is_scanning():
		await get_tree().process_frame
	assert(DisplayServer.get_name() != "headless")
	var root = Node3D.new()
	root.name = "World"
	var box = MeshInstance3D.new()
	box.name = "Box"
	box.mesh = BoxMesh.new()
	var material = StandardMaterial3D.new()
	material.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	material.albedo_color = Color.RED
	box.material_override = material
	root.add_child(box)
	box.owner = root
	EditorInterface.add_root_node(root)
	EditorInterface.set_main_screen_editor("3D")
	EditorInterface.save_scene_as("res://world.tscn", false)
	var reflection = SolersReflectionService.new()
	var permissions = SolersPermissionManager.new()
	permissions.set_auto_approve_all(true)
	var tools = SolersToolRegistry.new()
	tools.set_permission_manager(permissions)
	tools.set_reflection_service(reflection)
	var observation = SolersSceneObservation.new()
	tools.set_scene_observation(observation)
	tools.register_default_tools()
	var hashes = []
	for color in [Color.RED, Color.BLUE]:
		material.albedo_color = color
		EditorInterface.mark_scene_as_unsaved()
		var state = tools.call_tool("scene.inspect", {}).data.state
		var receipt = observation.capture_viewport({"target": "top_down", "source_state": state})
		while receipt.ok and receipt.data.get("status", "") == "pending":
			await get_tree().process_frame
			receipt = observation.capture_viewport(receipt.data.poll_args)
		assert(receipt.ok, str(receipt))
		var path = receipt.data.attachment.local_path
		var image = Image.load_from_file(path)
		assert(image != null and image.get_width() == 1024 and image.get_height() == 1024)
		assert(FileAccess.get_sha256(path) == receipt.data.content_sha256)
		var pixel = image.get_pixel(512, 512)
		assert(Vector3(pixel.r, pixel.g, pixel.b).distance_to(Vector3(color.r, color.g, color.b)) < 0.15, str(pixel))
		hashes.append(receipt.data.content_sha256)
	assert(hashes[0] != hashes[1])
	var state = tools.call_tool("scene.inspect", {}).data.state
	var pending = observation.capture_viewport({"target": "top_down", "source_state": state})
	assert(pending.ok and pending.data.status == "pending", str(pending))
	EditorInterface.mark_scene_as_unsaved()
	var rejected = observation.capture_viewport(pending.data.poll_args)
	while rejected.ok and rejected.data.get("status", "") == "pending":
		await get_tree().process_frame
		rejected = observation.capture_viewport(rejected.data.poll_args)
	assert(not rejected.ok and rejected.error.code == "CAPTURE_SOURCE_CHANGED", str(rejected))
	print(JSON.stringify({"renderer": RenderingServer.get_current_rendering_method(), "adapter": RenderingServer.get_video_adapter_name(), "pixels": true, "hashes": hashes, "stale_rejected": true}))
	observation.free()
	tools.free()
	permissions.free()
	reflection.free()
	get_tree().quit()
"""


def main() -> None:
    engine = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix="solers-gpu-") as directory:
        project = Path(directory)
        plugin = project / "addons" / "capture"
        plugin.mkdir(parents=True)
        (project / "project.godot").write_text(
            "config_version=5\n[debug]\nfile_logging/enable_file_logging=false\n"
            '[editor_plugins]\nenabled=PackedStringArray("res://addons/capture/plugin.cfg")\n',
            encoding="utf-8",
        )
        (plugin / "plugin.cfg").write_text('[plugin]\nname="Capture"\nscript="capture.gd"\n', encoding="utf-8")
        (plugin / "capture.gd").write_text(PLUGIN, encoding="utf-8")
        imported = run(engine, project, "", "--editor", "--import")
        assert imported.returncode == 0 and "SCRIPT ERROR" not in imported.stderr, imported.stdout + imported.stderr
        captured = run(
            engine,
            project,
            "",
            "--editor",
            "--rendering-method",
            "gl_compatibility",
            "--position",
            "-10000,-10000",
            headless=False,
        )
        print(json.dumps(result(captured)))


if __name__ == "__main__":
    main()
