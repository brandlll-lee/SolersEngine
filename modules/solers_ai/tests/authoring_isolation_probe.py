#!/usr/bin/env python3
"""Measure authoring isolation gates. Exit 2 when a measured gate fails."""

import json
import sys
import tempfile
from pathlib import Path

from native_script_smoke import result, run

SETUP = """extends SceneTree

func _initialize():
	var material = StandardMaterial3D.new()
	material.albedo_color = Color.RED
	assert(ResourceSaver.save(material, "res://shared.tres") == OK)
	assert(ResourceSaver.set_uid("res://shared.tres", ResourceUID.create_id()) == OK)
	material = load("res://shared.tres")
	for scene_name in ["A", "B"]:
		var world = Node3D.new()
		world.name = scene_name
		if scene_name == "A":
			world.set_script(load("res://cascade.gd"))
		for box_name in ["Box", "OtherBox"]:
			var box = MeshInstance3D.new()
			box.name = box_name
			box.mesh = BoxMesh.new()
			box.material_override = material
			world.add_child(box)
			box.owner = world
		var packed = PackedScene.new()
		assert(packed.pack(world) == OK)
		assert(ResourceSaver.save(packed, "res://%s.tscn" % scene_name.to_lower()) == OK)
		assert(ResourceSaver.set_uid("res://%s.tscn" % scene_name.to_lower(), ResourceUID.create_id()) == OK)
		world.free()
	print(JSON.stringify({"created": true, "editor": Engine.is_editor_hint()}))
	quit()
"""

CASCADE = """@tool
extends Node3D

@export var cascade: bool = false:
	set(value):
		cascade = value
		if not value:
			return
		var peer = Engine.get_meta("probe_peer") if Engine.has_meta("probe_peer") else null
		var owned = peer == null
		if owned:
			peer = ResourceLoader.load("res://b.tscn", "PackedScene", ResourceLoader.CACHE_MODE_IGNORE_DEEP).instantiate()
		peer.position.x = 91
		var packed = PackedScene.new()
		assert(packed.pack(peer) == OK)
		ResourceSaver.save(packed, "res://b.tscn")
		if owned:
			peer.free()

@export var publish_cascade: bool = false:
	set(value):
		publish_cascade = value
		if value and Engine.is_editor_hint():
			var packed = PackedScene.new()
			var peer = Node3D.new()
			peer.name = "B"
			assert(packed.pack(peer) == OK)
			ResourceSaver.save(packed, "res://b.tscn")
			peer.free()
"""

RESOURCES = """extends SceneTree

func _initialize():
	var a = load("res://a.tscn").instantiate()
	var b = load("res://b.tscn").instantiate()
	var material = a.get_node("Box").material_override
	assert(material == b.get_node("Box").material_override)
	var digest = FileAccess.get_sha256("res://shared.tres")
	var uid = ResourceLoader.get_resource_uid("res://shared.tres")
	assert(uid != -1)
	var observations = {}
	var modes = {"cached": ResourceLoader.CACHE_MODE_REUSE, "uncached": ResourceLoader.CACHE_MODE_IGNORE, "deep_uncached": ResourceLoader.CACHE_MODE_IGNORE_DEEP}
	for mode_name in modes:
		var mode = modes[mode_name]
		var draft = ResourceLoader.load("res://a.tscn", "PackedScene", mode).instantiate()
		var draft_material = draft.get_node("Box").material_override
		var alias_preserved = draft_material == draft.get_node("OtherBox").material_override
		var shares_material = draft_material == material
		draft_material.albedo_color = Color.GREEN
		draft.free()
		observations[mode_name] = {
			"shares_live_material": shares_material,
			"live_changed_after_discard": material.albedo_color == Color.GREEN,
			"internal_alias_preserved": alias_preserved,
			"disk_unchanged": FileAccess.get_sha256("res://shared.tres") == digest,
			"uid_unchanged": ResourceLoader.get_resource_uid("res://shared.tres") == uid,
		}
		material.albedo_color = Color.RED
	a.free()
	b.free()
	print(JSON.stringify({"resources": observations}))
	quit()
"""

EDITOR = """@tool
extends EditorPlugin

var tools = SolersToolRegistry.new()
var permissions = SolersPermissionManager.new()
var reflection = SolersReflectionService.new()
var scenes = SolersSceneObservation.new()
var scripts = SolersScriptService.new()

func _enter_tree():
	if not OS.get_cmdline_args().has("--script") and not OS.get_cmdline_args().has("--import"):
		_run.call_deferred()

func state():
	return tools.call_tool("scene.inspect", {}).data.state

func edit_x(value, expected = {}):
	return tools.call_tool("scene.edit", {
		"expected_state": state() if expected.is_empty() else expected,
		"operations": [{"type": "update", "node_path": "Box", "properties": {"position": Vector3(value, 0, 0)}}],
	})

func position_x():
	return EditorInterface.get_edited_scene_root().get_node("Box").position.x

func save():
	EditorInterface.save_scene_as("res://a.tscn", false)
	assert(not EditorInterface.get_unsaved_scenes().has("res://a.tscn"))

func assert_stale(receipt):
	var rejected = edit_x(9, receipt)
	assert(not rejected.ok and rejected.error.code == "STALE_SCENE_STATE", str(rejected))
	var capture = scenes.capture_viewport({"target": "editor", "source_state": receipt, "debug_draw": 0})
	assert(not capture.ok and capture.error.code == "CAPTURE_SOURCE_CONFLICT", str(capture))

func merged_move(value):
	var box = EditorInterface.get_edited_scene_root().get_node("Box")
	var manager = EditorInterface.get_editor_undo_redo()
	manager.create_action("Move box", UndoRedo.MERGE_ENDS, box)
	manager.add_do_property(box, "position", Vector3(value, 0, 0))
	manager.add_undo_property(box, "position", box.position)
	manager.commit_action()

func history_action(redo = false):
	var key = InputEventKey.new()
	key.keycode = KEY_Z
	key.ctrl_pressed = true
	key.shift_pressed = redo
	key.pressed = true
	var nodes = [get_tree().root]
	while not nodes.is_empty():
		var node = nodes.pop_back()
		if node is PopupMenu:
			for index in node.item_count:
				var shortcut = node.get_item_shortcut(index)
				if shortcut != null and shortcut.matches_event(key) and not node.is_item_disabled(index):
					node.id_pressed.emit(node.get_item_id(index))
					return
		nodes.append_array(node.get_children())
	assert(false, "The native editor history shortcut was not found")

func start(body, outputs = [], timeout_msec = 5000):
	var started = scripts.start_script("scene", {
		"target_path": "res://a.tscn",
		"source": "extends RefCounted\\nfunc run(ctx):\\n" + body,
		"timeout_msec": timeout_msec,
		"outputs": outputs,
	}, "isolation-probe")
	assert(started.ok, str(started))
	return started.data.poll_args

func finish(args):
	while true:
		var reply = scripts.poll_authority_script(args)
		if not reply.ok or reply.data.get("status", "") != "pending":
			scripts.complete_authority_script(args)
			return reply
		await get_tree().process_frame

func _run():
	await get_tree().process_frame
	while EditorInterface.get_resource_filesystem().is_scanning():
		await get_tree().process_frame
	permissions.set_auto_approve_all(true)
	tools.set_permission_manager(permissions)
	tools.set_reflection_service(reflection)
	tools.set_scene_observation(scenes)
	tools.register_default_tools()
	var workspace = SceneWorkspace.open_scene("res://a.tscn")
	var original_root = workspace.get_root()
	assert(tools.call_tool("scene.open", {"path": "res://a.tscn"}).ok)
	assert(workspace.get_root() == original_root)
	assert(workspace.get_root() == EditorInterface.get_edited_scene_root())
	var history = EditorInterface.get_editor_undo_redo().get_history_undo_redo(state().history_id)
	assert(edit_x(1).ok)
	save()
	var args = start("\\tctx.get_subject().get_node('Box').position.x = 2\\n\\tctx.mark_changed()\\n")
	var reply = await finish(args)
	assert(reply.ok, str(reply))
	assert(edit_x(3).ok)
	assert(workspace.get_root() == EditorInterface.get_edited_scene_root())
	workspace = null
	var values = [position_x()]
	for index in 3:
		history_action()
		values.append(position_x())
	for index in 3:
		history_action(true)
		values.append(position_x())
	assert(values == [3.0, 2.0, 1.0, 0.0, 1.0, 2.0, 3.0], str(values))
	var stale = state()
	assert(edit_x(4).ok)
	var rejected = edit_x(9, stale)
	assert(not rejected.ok and rejected.error.code == "STALE_SCENE_STATE", str(rejected))
	save()
	args = start("\\tctx.get_subject().get_node('Box').position.x = 8\\n\\tctx.mark_changed()\\n")
	assert(edit_x(5).ok)
	var conflicted = await finish(args)
	assert(not conflicted.ok and conflicted.error.code == "STATE_CONFLICT", str(conflicted))
	assert(position_x() == 5)
	stale = state()
	var stale_native_version = history.get_version()
	history_action()
	assert(edit_x(6).ok)
	var reused_version = history.get_version() == stale_native_version
	var changed_revision = state().revision != stale.revision
	var branch_reply = edit_x(9, stale)
	if not branch_reply.ok:
		assert(branch_reply.error.code == "STALE_SCENE_STATE", str(branch_reply))
	assert_stale(stale)
	save()
	var digest = FileAccess.get_sha256("res://a.tscn")
	args = start("\\tctx.get_subject().get_node('Box').position.x = 8\\n\\tctx.mark_changed()\\n")
	assert(edit_x(12).ok)
	history_action()
	save()
	assert(FileAccess.get_sha256("res://a.tscn") == digest)
	var round_trip = await finish(args)
	assert(not round_trip.ok and round_trip.error.code == "STATE_CONFLICT", str(round_trip))
	stale = state()
	stale_native_version = history.get_version()
	EditorInterface.get_editor_undo_redo().clear_history(state().history_id, false)
	assert(history.get_version() == stale_native_version and state().revision != stale.revision)
	assert_stale(stale)
	merged_move(13)
	stale = state()
	stale_native_version = history.get_version()
	merged_move(14)
	assert(history.get_version() == stale_native_version and state().revision != stale.revision)
	assert_stale(stale)
	var shared = load("res://shared.tres")
	stale = state()
	var manager = EditorInterface.get_editor_undo_redo()
	manager.create_action("Tint material", UndoRedo.MERGE_DISABLE, shared)
	manager.add_do_property(shared, "albedo_color", Color.BLUE)
	manager.add_undo_property(shared, "albedo_color", Color.RED)
	manager.commit_action()
	assert(state().revision != stale.revision)
	assert_stale(stale)
	history_action()
	assert(shared.albedo_color == Color.RED)
	save()
	stale = state()
	assert(EditorInterface.close_scene() == OK)
	await get_tree().process_frame
	assert(tools.call_tool("scene.open", {"path": "res://a.tscn"}).ok)
	assert(state().revision != stale.revision)
	assert_stale(stale)
	stale = state()
	EditorInterface.mark_scene_as_unsaved()
	assert(state().revision != stale.revision)
	assert_stale(stale)
	var capture = scenes.capture_viewport({"target": "editor", "source_state": state(), "debug_draw": 0})
	assert(not capture.ok and capture.error.code == "DEBUG_DRAW_TARGET_UNSUPPORTED", str(capture))
	capture = scenes.capture_viewport({"target": "editor"})
	assert(not capture.ok and capture.error.code == "CAPTURE_SOURCE_CONFLICT", str(capture))
	var incomplete = state()
	incomplete.erase("revision")
	var missing = edit_x(9, incomplete)
	assert(not missing.ok and missing.error.code == "TOOL_ARGUMENT_INVALID", str(missing))
	var history_result = {
		"menu_undo_redo_values": values,
		"ordinary_stale_rejected": not rejected.ok,
		"agent_conflict_rejected": not conflicted.ok,
		"branch_reuses_version": reused_version,
		"branch_stale_accepted": branch_reply.ok,
		"revision_changes_on_branch": changed_revision,
		"round_trip_script_rejected": not round_trip.ok,
		"cleared_history_rejected": true,
		"merged_action_rejected": true,
		"shared_resource_rejected": true,
		"reopened_scene_rejected": true,
		"stale_capture_rejected": true,
		"missing_revision_rejected": true,
		"marked_unsaved_rejected": true,
		"final_position": position_x(),
	}
	save()
	var a = EditorInterface.get_edited_scene_root()
	var scene_digest = FileAccess.get_sha256("res://a.tscn")
	var material_digest = FileAccess.get_sha256("res://shared.tres")
	var material = a.get_node("Box").material_override
	args = start("\\tctx.get_subject().get_node('Box').material_override.albedo_color = Color.GREEN\\n\\tctx.mark_changed()\\n\\tctx.fail('PROBE_ABORT', 'Abort after changing the draft material.')\\n")
	var aborted = await finish(args)
	assert(not aborted.ok and aborted.error.code == "PROBE_ABORT", str(aborted))
	var process_result = {
		"failure_reported": true,
		"live_material_unchanged": material.albedo_color == Color.RED,
		"material_file_unchanged": FileAccess.get_sha256("res://shared.tres") == material_digest,
		"scene_file_unchanged": FileAccess.get_sha256("res://a.tscn") == scene_digest,
	}
	assert(tools.call_tool("scene.open", {"path": "res://b.tscn"}).ok)
	var b = EditorInterface.get_edited_scene_root()
	EditorInterface.get_editor_undo_redo().create_action("Move peer", UndoRedo.MERGE_DISABLE, b)
	EditorInterface.get_editor_undo_redo().add_do_property(b, "position", Vector3(7, 0, 0))
	EditorInterface.get_editor_undo_redo().add_undo_property(b, "position", Vector3.ZERO)
	EditorInterface.get_editor_undo_redo().commit_action()
	assert(EditorInterface.get_unsaved_scenes().has("res://b.tscn"))
	assert(tools.call_tool("scene.open", {"path": "res://a.tscn"}).ok)
	var peer_digest = FileAccess.get_sha256("res://b.tscn")
	Engine.set_meta("probe_peer", b)
	var draft = ResourceLoader.load("res://a.tscn", "PackedScene", ResourceLoader.CACHE_MODE_IGNORE_DEEP).instantiate()
	draft.cascade = true
	draft.free()
	var in_process_peer_changed = b.position.x != 7
	var in_process_disk_changed = FileAccess.get_sha256("res://b.tscn") != peer_digest
	Engine.remove_meta("probe_peer")
	b.position = Vector3(7, 0, 0)
	var initial_peer = PackedScene.new()
	var baseline = ResourceLoader.load("res://b.tscn", "PackedScene", ResourceLoader.CACHE_MODE_IGNORE_DEEP).instantiate()
	baseline.position = Vector3.ZERO
	assert(initial_peer.pack(baseline) == OK)
	assert(ResourceSaver.save(initial_peer, "res://b.tscn") == OK)
	assert(ResourceSaver.set_uid("res://b.tscn", ResourceUID.create_id()) == OK)
	baseline.free()
	peer_digest = FileAccess.get_sha256("res://b.tscn")
	var peer_uid = ResourceLoader.get_resource_uid("res://b.tscn")
	var edit_denied = tools.call_tool("scene.edit", {
		"expected_state": state(),
		"operations": [{"type": "update", "node_path": ".", "properties": {"cascade": true}}],
	})
	assert(not edit_denied.ok and edit_denied.error.code == "SCRIPT_WRITE_DENIED", str(edit_denied))
	assert(not a.cascade)
	assert(FileAccess.get_sha256("res://b.tscn") == peer_digest)
	args = start("\\tctx.get_subject().cascade = true\\n\\tctx.mark_changed()\\n\\tctx.fail('PROBE_ABORT', 'Abort after the cross-scene callback.')\\n")
	aborted = await finish(args)
	assert(not aborted.ok and aborted.error.code == "SCRIPT_WRITE_DENIED", str(aborted))
	var denied_operations = [
		"FileAccess.open('res://b.tscn', FileAccess.WRITE)",
		"FileAccess.open(ProjectSettings.globalize_path('res://b.tscn'), FileAccess.WRITE)",
		"FileAccess.open_compressed('res://b.tscn', FileAccess.WRITE)",
		"DirAccess.rename_absolute('res://b.tscn', 'res://moved.tscn')",
		"DirAccess.remove_absolute('res://b.tscn')",
		"DirAccess.make_dir_absolute('res://unexpected')",
		"ResourceSaver.set_uid('res://b.tscn', ResourceUID.create_id())",
		"FileAccess.set_read_only_attribute('res://b.tscn', true)",
	]
	for operation in denied_operations:
		var denied = await finish(start("\\t" + operation + "\\n"))
		assert(not denied.ok and denied.error.code == "SCRIPT_WRITE_DENIED", operation + str(denied))
		assert(FileAccess.get_sha256("res://b.tscn") == peer_digest)
	var output = "res://generated.txt"
	var output_body = "\\tFileAccess.open('res://generated.txt', FileAccess.WRITE).store_string('generated')\\n"
	output_body += "\\tFileAccess.open('res://generated.txt.uid', FileAccess.WRITE).store_string('uid://b123')\\n"
	var failed_output = await finish(start(output_body + "\\tctx.fail('PROBE_ABORT', 'Abort output')\\n", [output]))
	assert(not failed_output.ok and not FileAccess.file_exists(output), str(failed_output))
	assert(not FileAccess.file_exists(output + ".uid"))
	var output_result = await finish(start(output_body, [output]))
	assert(output_result.ok and FileAccess.get_file_as_string(output) == "generated", str(output_result))
	assert(FileAccess.get_file_as_string(output + ".uid") == "uid://b123")
	args = start(output_body, [output])
	FileAccess.open(output, FileAccess.WRITE).store_string("human")
	FileAccess.open(output + ".uid", FileAccess.WRITE).store_string("uid://b456")
	var output_conflict = await finish(args)
	assert(not output_conflict.ok and output_conflict.error.code == "STATE_CONFLICT", str(output_conflict))
	assert(FileAccess.get_file_as_string(output) == "human")
	assert(FileAccess.get_file_as_string(output + ".uid") == "uid://b456")
	var publish_denied = await finish(start(output_body + "\\tctx.get_subject().publish_cascade = true\\n\\tctx.mark_changed()\\n", [output]))
	assert(not publish_denied.ok and publish_denied.error.code == "SCRIPT_WRITE_DENIED", str(publish_denied))
	assert(FileAccess.get_file_as_string(output) == "human")
	assert(FileAccess.get_file_as_string(output + ".uid") == "uid://b456")
	var timed_out = await finish(start(output_body + "\\tawait ctx.get_subject().get_tree().create_timer(10).timeout\\n", [output], 1000))
	assert(not timed_out.ok and timed_out.error.code == "SCRIPT_TIMEOUT", str(timed_out))
	assert(FileAccess.get_file_as_string(output) == "human")
	args = start(output_body + "\\tawait ctx.get_subject().get_tree().create_timer(10).timeout\\n", [output])
	var staged_output = "res://.godot/solers/script_tasks/%s/outputs/0/generated.txt" % args.task_id
	while true:
		var progress = scripts.poll_authority_script(args)
		assert(progress.ok and progress.data.get("status", "") == "pending", str(progress))
		if FileAccess.get_file_as_string(staged_output) == "generated":
			break
		await get_tree().process_frame
	scripts.complete_authority_script(args)
	assert(FileAccess.get_file_as_string(output) == "human")
	assert(FileAccess.get_file_as_string(output + ".uid") == "uid://b456")
	assert(FileAccess.get_sha256("res://a.tscn") == scene_digest)
	assert(FileAccess.get_sha256("res://b.tscn") == peer_digest)
	var disk_peer = ResourceLoader.load("res://b.tscn", "PackedScene", ResourceLoader.CACHE_MODE_IGNORE_DEEP).instantiate()
	var callback_result = {
		"in_process_live_peer_changed": in_process_peer_changed,
		"in_process_peer_file_changed": in_process_disk_changed,
		"child_failure_reported": true,
		"direct_writes_rejected": true,
		"scene_edit_callback_rejected": true,
		"outputs_staged": true,
		"publication_callback_rejected": true,
		"cancel_and_timeout_preserved_outputs": true,
		"child_live_peer_unchanged": b.position.x == 7,
		"child_peer_file_unchanged": FileAccess.get_sha256("res://b.tscn") == peer_digest,
		"child_peer_disk_position": disk_peer.position.x,
		"child_target_file_unchanged": FileAccess.get_sha256("res://a.tscn") == scene_digest,
		"peer_uid_unchanged": ResourceLoader.get_resource_uid("res://b.tscn") == peer_uid,
		"peer_uid_before": peer_uid,
		"peer_uid_after": ResourceLoader.get_resource_uid("res://b.tscn"),
		"peer_still_unsaved": EditorInterface.get_unsaved_scenes().has("res://b.tscn"),
	}
	disk_peer.free()
	print(JSON.stringify({"history": history_result, "subprocess_resources": process_result, "callbacks": callback_result}))
	tools.free()
	permissions.free()
	reflection.free()
	scenes.free()
	scripts.free()
	get_tree().quit()
"""

VERIFY = """extends SceneTree

func _initialize():
	var a = load("res://a.tscn").instantiate()
	var b = load("res://b.tscn").instantiate()
	print(JSON.stringify({
		"a_box_position": a.get_node("Box").position.x,
		"b_position": b.position.x,
		"material_red": a.get_node("Box").material_override.albedo_color == Color.RED,
		"editor": Engine.is_editor_hint(),
	}))
	a.free()
	b.free()
	quit()
"""


def main() -> None:
    editor = Path(sys.argv[1]).resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="solers-isolation-") as directory:
        project = Path(directory)
        plugin = project / "addons" / "probe"
        plugin.mkdir(parents=True)
        (project / "project.godot").write_text(
            "config_version=5\n[debug]\nfile_logging/enable_file_logging=false\n"
            '[editor_plugins]\nenabled=PackedStringArray("res://addons/probe/plugin.cfg")\n',
            encoding="utf-8",
        )
        (plugin / "plugin.cfg").write_text('[plugin]\nname="Probe"\nscript="probe.gd"\n', encoding="utf-8")
        (plugin / "probe.gd").write_text(EDITOR, encoding="utf-8")
        (project / "cascade.gd").write_text(CASCADE, encoding="utf-8")
        (project / "setup.gd").write_text(SETUP, encoding="utf-8")
        (project / "resources.gd").write_text(RESOURCES, encoding="utf-8")
        (project / "verify.gd").write_text(VERIFY, encoding="utf-8")
        assert result(run(editor, project, "res://setup.gd")) == {"created": True, "editor": False}
        imported = run(editor, project, "", "--editor", "--import")
        assert imported.returncode == 0 and "SCRIPT ERROR" not in imported.stderr, imported.stdout + imported.stderr
        resources = result(run(editor, project, "res://resources.gd"))["resources"]
        measured = run(editor, project, "", "--editor")
        observations = result(measured)
        assert "ERROR:" not in measured.stderr, measured.stderr
        persisted = result(run(editor, project, "res://verify.gd"))
        assert persisted["a_box_position"] == observations["history"]["final_position"], persisted
        assert persisted["b_position"] == observations["callbacks"]["child_peer_disk_position"], persisted
        assert persisted["material_red"] and not persisted["editor"], persisted
        observations["fresh_process"] = persisted
        observations["resources"] = resources
        deep = resources["deep_uncached"]
        observations["gates"] = {
            "history": not observations["history"]["branch_stale_accepted"]
            and all(
                observations["history"][key]
                for key in [
                    "revision_changes_on_branch",
                    "round_trip_script_rejected",
                    "cleared_history_rejected",
                    "merged_action_rejected",
                    "shared_resource_rejected",
                    "reopened_scene_rejected",
                    "stale_capture_rejected",
                    "missing_revision_rejected",
                    "marked_unsaved_rejected",
                ]
            ),
            "draft_resources": all(observations["subprocess_resources"].values())
            and not deep["shares_live_material"]
            and not deep["live_changed_after_discard"]
            and deep["internal_alias_preserved"]
            and deep["disk_unchanged"]
            and deep["uid_unchanged"],
            "cross_scene_callback": all(
                observations["callbacks"][key]
                for key in [
                    "child_live_peer_unchanged",
                    "direct_writes_rejected",
                    "scene_edit_callback_rejected",
                    "outputs_staged",
                    "publication_callback_rejected",
                    "cancel_and_timeout_preserved_outputs",
                    "child_peer_file_unchanged",
                    "child_target_file_unchanged",
                    "peer_uid_unchanged",
                ]
            ),
        }
        observations["all_gates_passed"] = all(observations["gates"].values())
        print(json.dumps(observations, ensure_ascii=False))
        status = 0 if observations["all_gates_passed"] else 2
    raise SystemExit(status)


if __name__ == "__main__":
    main()
