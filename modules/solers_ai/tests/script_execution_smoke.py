#!/usr/bin/env python3
"""Verify script failures preserve authoritative files and terminal outcomes."""

import json
import sys
import tempfile
from pathlib import Path

from native_script_smoke import CREATE, result, run

PROBE = """extends SceneTree

func _initialize():
    execute.call_deferred()

func execute():
    var service = SolersScriptService.new()
    var failures = 0
    var digest = FileAccess.get_sha256("res://world.tscn")
    var code = "extends RefCounted\\nfunc run(ctx):\\n\\tctx.get_subject().get_node('Box').position.x = 42\\n\\tctx.mark_changed()\\n\\tFileAccess.open('res://output.txt', FileAccess.WRITE).store_string('changed')\\n\\tFileAccess.open('res://output.txt.uid', FileAccess.WRITE).store_string('changed')\\n"
    FileAccess.open("res://output.txt", FileAccess.WRITE).store_string("original")
    FileAccess.open("res://output.txt.uid", FileAccess.WRITE).store_string("uid://b123")
    for suspended in [false, true]:
        var body = code
        if suspended:
            body += "\\tawait ctx.get_subject().get_tree().process_frame\\n"
        body += "\\tvar values: Array = []\\n\\tvar unused = values[1]\\n"
        var started = service.start_script("scene", {"target_path": "res://world.tscn", "source": body, "outputs": ["res://output.txt"]}, "failure")
        assert(started.ok, str(started))
        var reply = service.poll_authority_script(started.data.poll_args)
        while reply.get("data", {}).get("status", "") == "pending":
            await process_frame
            reply = service.poll_authority_script(started.data.poll_args)
        service.complete_authority_script(started.data.poll_args)
        assert(not reply.ok, str(reply))
        assert(reply.error.code == "SCRIPT_RUNTIME_ERROR", str(reply))
        assert(reply.error.file.ends_with("agent.gd") and reply.error.line > 0 and reply.error.function == "run", str(reply))
        assert(FileAccess.get_sha256("res://world.tscn") == digest)
        assert(FileAccess.get_file_as_string("res://output.txt") == "original")
        assert(FileAccess.get_file_as_string("res://output.txt.uid") == "uid://b123")
        failures += 1
    for body in ["\\treturn null\\n", "\\tpush_warning('warning is not failure')\\n\\treturn null\\n"]:
        var started = service.start_script("scene", {"target_path": "res://world.tscn", "source": "extends RefCounted\\nfunc run(_ctx):\\n" + body}, "success")
        assert(started.ok, str(started))
        var reply = service.poll_authority_script(started.data.poll_args)
        while reply.get("data", {}).get("status", "") == "pending":
            await process_frame
            reply = service.poll_authority_script(started.data.poll_args)
        service.complete_authority_script(started.data.poll_args)
        assert(reply.ok, str(reply))
    for timeout in [false, true]:
        var tail = "\\tvar tree = ctx.get_subject().get_tree()\\n\\tvar finalizer = SolersScriptService.new()\\n\\tvar request = get_script().resource_path.get_base_dir().path_join('request.json')\\n\\tfinalizer.finish_script_task(ctx, request)\\n"
        tail += "\\tawait tree.create_timer(10).timeout\\n" if timeout else "\\tawait tree.create_timer(0.05).timeout\\n\\ttree.quit(7)\\n\\tawait tree.process_frame\\n"
        var started = service.start_script("scene", {"target_path": "res://world.tscn", "source": code + tail, "outputs": ["res://output.txt"], "timeout_msec": 1000}, "exit")
        assert(started.ok, str(started))
        var reply = service.poll_authority_script(started.data.poll_args)
        while reply.get("data", {}).get("status", "") == "pending":
            await process_frame
            reply = service.poll_authority_script(started.data.poll_args)
        var expected = "SCRIPT_TIMEOUT" if timeout else "SCRIPT_PROCESS_FAILED"
        assert(not reply.ok and reply.error.code == expected, str(reply))
        await process_frame
        assert(service.poll_authority_script(started.data.poll_args) == reply)
        service.complete_authority_script(started.data.poll_args)
        assert(FileAccess.get_sha256("res://world.tscn") == digest)
        assert(FileAccess.get_file_as_string("res://output.txt") == "original")
        assert(FileAccess.get_file_as_string("res://output.txt.uid") == "uid://b123")
    print(JSON.stringify({"script_failures": failures, "files_preserved": true, "null_and_warning": true, "exit_and_timeout": true}))
    service.free()
    quit()
"""


def main() -> None:
    engine = Path(sys.argv[1]).resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="solers-execution-") as directory:
        project = Path(directory)
        (project / "project.godot").write_text(
            "config_version=5\n[debug]\nfile_logging/enable_file_logging=false\n", encoding="utf-8"
        )
        (project / "create.gd").write_text(CREATE, encoding="utf-8")
        (project / "probe.gd").write_text(PROBE, encoding="utf-8")
        result(run(engine, project, "res://create.gd"))
        print(json.dumps(result(run(engine, project, "res://probe.gd"))))


if __name__ == "__main__":
    main()
