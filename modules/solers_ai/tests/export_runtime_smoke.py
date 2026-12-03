#!/usr/bin/env python3
"""Export and run a game, then control its debug build through native debugger packets."""

import json
import subprocess
import sys
import tempfile
from pathlib import Path

from native_script_smoke import result, run

GAME = """extends Node3D
func _ready():
    if not ClassDB.class_exists("SolersScriptContext") or not EngineDebugger.has_capture("solers"):
        get_tree().quit(2)
        return
    if ClassDB.class_exists("SolersScriptService"):
        get_tree().quit(7)
        return
    var workspace = SceneWorkspace.open_scene("res://fixture.tscn")
    if workspace == null or workspace.get_root().name != "Fixture":
        get_tree().quit(3)
        return
    if OS.get_cmdline_user_args().has("control"):
        EngineDebugger.send_message("probe:ready", [])
        await get_tree().create_timer(15).timeout
        get_tree().quit(4)
    else:
        print(JSON.stringify({"exported": true, "debug": OS.is_debug_build(), "workspace": true, "runtime_capture": true}))
        get_tree().quit()
"""

HOST = r"""extends SceneTree
var child = -1
var stream
var packets = PacketPeerStream.new()
var thread_id = 0

func _initialize():
    execute.call_deferred()

func receive(message):
    var deadline = Time.get_ticks_msec() + 5000
    while Time.get_ticks_msec() < deadline:
        stream.poll()
        while packets.get_available_packet_count() > 0:
            var packet = packets.get_var()
            if packet[0] == message:
                thread_id = packet[1]
                return packet[2]
        await process_frame
    push_error("Missing debugger receipt: " + message)
    OS.kill(child)
    quit(5)
    return []

func call_script(id, code, timeout = 5000):
    assert(packets.put_var(["solers:run_script", thread_id, [id, 1, code, timeout]]) == OK)
    var data = await receive("solers:script_result")
    return data[0]

func execute():
    var server = TCPServer.new()
    assert(server.listen(0, "127.0.0.1") == OK)
    var executable = OS.get_cmdline_user_args()[0]
    child = OS.create_process(executable, ["--headless", "--remote-debug", "tcp://127.0.0.1:%d" % server.get_local_port(), "--ignore-error-breaks", "--", "control"])
    assert(child > 0)
    var deadline = Time.get_ticks_msec() + 5000
    while not server.is_connection_available() and Time.get_ticks_msec() < deadline:
        await process_frame
    if not server.is_connection_available():
        OS.kill(child)
        quit(6)
        return
    stream = server.take_connection()
    packets.stream_peer = stream
    await receive("probe:ready")
    var body = "extends RefCounted\nfunc run(ctx):\n\tvar box = ctx.get_subject().get_node('World/Box')\n"
    var edited = await call_script("commit", body + "\tctx.set_transform(box, Transform3D(Basis(), Vector3(7, 0, 0)))\n\treturn box.position.x\n")
    assert(edited.ok and edited.data.result == 7)
    var failed = await call_script("fail", body + "\tctx.set_transform(box, Transform3D(Basis(), Vector3(9, 0, 0)))\n\tctx.fail('ABORT', 'abort')\n")
    assert(not failed.ok and failed.recovery.restored == 1)
    var errored = await call_script("error", body + "\tctx.set_transform(box, Transform3D(Basis(), Vector3(9, 0, 0)))\n\tvar values: Array = []\n\treturn values[1]\n")
    assert(not errored.ok and errored.error.code == "SCRIPT_RUNTIME_ERROR" and errored.recovery.restored == 1)
    var inspected = await call_script("inspect", body + "\treturn box.position.x\n")
    assert(inspected.ok and inspected.data.result == 7)
    var waiting = body + "\tctx.set_transform(box, Transform3D(Basis(), Vector3(11, 0, 0)))\n\tawait ctx.wait_physics_frames(500)\n\tbox.position.x = 99\n"
    var expired = await call_script("timeout", waiting, 200)
    assert(not expired.ok and expired.error.code == "SCRIPT_TIMEOUT" and expired.recovery.restored == 1)
    packets.put_var(["solers:run_script", thread_id, ["cancel", 1, waiting, 5000]])
    await create_timer(0.05).timeout
    packets.put_var(["solers:cancel_script", thread_id, ["cancel", 1]])
    var cancelled = (await receive("solers:script_result"))[0]
    assert(not cancelled.ok and cancelled.error.code == "SCRIPT_CANCELLED" and cancelled.recovery.restored == 1)
    inspected = await call_script("verify", body + "\treturn box.position.x\n")
    assert(inspected.ok and inspected.data.result == 7)
    OS.kill(child)
    child = -1
    print(JSON.stringify({"debug_control": true, "recovery": true, "cancel": true}))
    quit()
"""


def main() -> None:
    editor, debug, release = (Path(value).resolve(strict=True) for value in sys.argv[1:4])
    platform = {"win32": "Windows Desktop", "linux": "Linux"}[sys.platform]
    suffix = ".exe" if sys.platform == "win32" else ""
    with tempfile.TemporaryDirectory(prefix="solers-export-") as directory:
        project = Path(directory)
        (project / "project.godot").write_text(
            'config_version=5\n[application]\nrun/main_scene="res://main.tscn"\n'
            '[rendering]\nrenderer/rendering_method="gl_compatibility"\n',
            encoding="utf-8",
        )
        (project / "main.gd").write_text(GAME, encoding="utf-8")
        (project / "host.gd").write_text(HOST, encoding="utf-8")
        (project / "main.tscn").write_text(
            '[gd_scene load_steps=2 format=3]\n[ext_resource type="Script" path="res://main.gd" id="1"]\n'
            '[node name="World" type="Node3D"]\nscript = ExtResource("1")\n[node name="Box" type="Node3D" parent="."]\n',
            encoding="utf-8",
        )
        (project / "fixture.tscn").write_text(
            '[gd_scene format=3]\n[node name="Fixture" type="Node3D"]\n', encoding="utf-8"
        )
        (project / "export_presets.cfg").write_text(
            f'[preset.0]\nname="Probe"\nplatform="{platform}"\nexport_filter="all_resources"\n'
            'include_filter=""\nexclude_filter=""\n'
            "[preset.0.options]\n"
            f"custom_template/debug={json.dumps(debug.as_posix())}\ncustom_template/release={json.dumps(release.as_posix())}\n",
            encoding="utf-8",
        )
        imported = run(editor, project, "", "--editor", "--import")
        assert imported.returncode == 0 and "ERROR:" not in imported.stderr, imported.stdout + imported.stderr
        checks = {}
        for mode in ("debug", "release"):
            output = project / mode / ("game" + suffix)
            output.parent.mkdir()
            exported = run(editor, project, "", "--editor", f"--export-{mode}", "Probe", str(output))
            assert exported.returncode == 0 and output.is_file(), exported.stdout + exported.stderr
            checks[mode] = result(
                subprocess.run(
                    [str(output), "--headless"],
                    cwd=output.parent,
                    capture_output=True,
                    text=True,
                    encoding="utf-8",
                    timeout=30,
                    check=False,
                )
            )
            assert checks[mode]["debug"] == (mode == "debug")
            if mode == "release":
                rejected = subprocess.run(
                    [str(output), "--headless", "--remote-debug", "tcp://127.0.0.1:1"],
                    cwd=output.parent,
                    capture_output=True,
                    text=True,
                    encoding="utf-8",
                    timeout=30,
                    check=False,
                )
                assert rejected.returncode != 0 and "compiled without debug" in rejected.stderr
                checks[mode]["remote_debug_rejected"] = True
        checks["control"] = result(
            run(editor, project, "res://host.gd", "--", str(project / "debug" / ("game" + suffix)))
        )
        print(json.dumps(checks))


if __name__ == "__main__":
    main()
