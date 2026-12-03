#!/usr/bin/env python3
"""Check scene ownership, native persistence and external file conflicts."""

import json
import sys
import tempfile
from pathlib import Path

from native_script_smoke import result, run

CREATE = r"""extends SceneTree
func _initialize():
    var world = Node3D.new()
    world.name = "World"
    var box = Node3D.new()
    box.name = "Box"
    world.add_child(box)
    box.owner = world
    var workspace = SceneWorkspace.create_scene(world)
    workspace.set_path("res://world.tscn")
    assert(workspace.save() == OK)
    var uid = ResourceLoader.get_resource_uid("res://world.tscn")
    assert(uid != -1)
    var same = SceneWorkspace.open_scene("res://world.tscn")
    assert(same == workspace and same.get_root() == world)
    box.position.x = 7
    assert(same.get_root().get_node("Box").position.x == 7)
    assert(workspace.save() == OK)
    assert(ResourceLoader.get_resource_uid("res://world.tscn") == uid)
    var bytes = FileAccess.get_file_as_string("res://world.tscn")
    FileAccess.open("res://world.tscn", FileAccess.WRITE).store_string(bytes + "\n; external\n")
    assert(workspace.save() == ERR_BUSY)
    assert(FileAccess.get_file_as_string("res://world.tscn").ends_with("; external\n"))
    same = null
    workspace = null
    assert(not is_instance_valid(world))
    var binary = SceneWorkspace.create_scene(Node3D.new())
    binary.set_path("res://binary.scn")
    assert(binary.save() == OK)
    var binary_uid = ResourceLoader.get_resource_uid("res://binary.scn")
    assert(binary_uid != -1)
    print(JSON.stringify({"shared_root": true, "file_conflict": true, "uid": uid, "binary_uid": binary_uid, "editor": Engine.is_editor_hint()}))
    quit()
"""

RELOAD = """extends SceneTree
func _initialize():
    var workspace = SceneWorkspace.open_scene("res://world.tscn")
    assert(workspace.get_root().get_node("Box").position.x == 7)
    assert(workspace.save() == OK)
    var binary = SceneWorkspace.open_scene("res://binary.scn")
    assert(binary.save() == OK)
    print(JSON.stringify({"reloaded": true, "uid": ResourceLoader.get_resource_uid("res://world.tscn"), "binary_uid": ResourceLoader.get_resource_uid("res://binary.scn"), "editor": Engine.is_editor_hint()}))
    quit()
"""


def main():
    engine = Path(sys.argv[1]).resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="solers-workspace-") as directory:
        project = Path(directory)
        (project / "project.godot").write_text("config_version=5\n", encoding="utf-8")
        (project / "create.gd").write_text(CREATE, encoding="utf-8")
        (project / "reload.gd").write_text(RELOAD, encoding="utf-8")
        created = result(run(engine, project, "res://create.gd"))
        reloaded = result(run(engine, project, "res://reload.gd"))
        assert not created["editor"] and not reloaded["editor"]
        assert created["uid"] == reloaded["uid"]
        assert created["binary_uid"] == reloaded["binary_uid"], (created, reloaded)
        print(json.dumps({**created, **reloaded}))


if __name__ == "__main__":
    main()
