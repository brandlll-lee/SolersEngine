#!/usr/bin/env python3
"""Check concurrent import startup and teardown in independent projects."""

import json
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from native_script_smoke import run


def main() -> None:
    engine = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix="solers-import-") as directory:
        projects = []
        for index in range(12):
            project = Path(directory) / str(index)
            project.mkdir()
            (project / "project.godot").write_text(
                "config_version=5\n[debug]\nfile_logging/enable_file_logging=false\n", encoding="utf-8"
            )
            (project / "tool.gd").write_text("@tool\nextends Node3D\n", encoding="utf-8")
            projects.append(project)
        with ThreadPoolExecutor(max_workers=4) as workers:
            results = list(workers.map(lambda project: run(engine, project, "", "--editor", "--import"), projects))
        failures = [
            {"exit": result.returncode, "stderr": result.stderr}
            for result in results
            if result.returncode or "ERROR:" in result.stderr
        ]
        print(json.dumps({"imports": len(results), "concurrency": 4, "failures": failures}))
        assert not failures, failures


if __name__ == "__main__":
    main()
