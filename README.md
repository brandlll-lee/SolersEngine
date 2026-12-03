# Solers

An AI-native game engine built on Godot. External agents operate native scripts.

[简体中文](README.zh-CN.md) · [Native scripts](docs/NATIVE_SCRIPTS.md) · [Architecture](docs/SOLERS_ARCHITECTURE.md) · [Upstream](docs/UPSTREAM.md)

```text
Claude / Codex → native scripts → Solers authoring services → Godot
                                      ↑
                              human editor tools
```

Use native Node, Resource and SceneTree APIs to create games. Solers adds scene transactions, resource importing, file validation, permissions and structured execution results. The Godot editor supplies scene trees, inspectors, debugging and UndoRedo. Existing projects retain their files and addons. Extension installation uses Godot's existing GDExtension system.

| Location | Responsibility |
| --- | --- |
| `modules/solers_ai/core` | Runtime ownership, execution, permissions, contracts and result limits. |
| `modules/solers_ai/tools` | Scene, script, import, resource and observation services. |
| `modules/solers_ai/protocol` | Existing local RPC and MCP-compatible transport. |
| `modules/solers_ai/tests` | Native engine contracts and script integration. |

## Build from Source

Solers is under active development and is currently distributed from source.
Use the standard
[Godot 4.7 build toolchain](https://docs.godotengine.org/en/4.7/engine_details/development/compiling/index.html)
for your platform.

```bash
git clone https://github.com/brandlll-lee/SolersEngine.git
cd SolersEngine
```

### Windows

```powershell
.\solers_build.bat
.\bin\solers.windows.editor.dev.x86_64.exe
```

### Linux/BSD

```bash
scons platform=linuxbsd target=editor dev_build=yes tests=yes debug_symbols=no num_jobs=8
./bin/solers.linuxbsd.editor.dev.x86_64
```

See the official
[Linux/BSD build guide](https://docs.godotengine.org/en/4.7/engine_details/development/compiling/compiling_for_linuxbsd.html)
for distribution-specific dependencies.

### macOS

```bash
scons platform=macos target=editor dev_build=yes tests=yes debug_symbols=no num_jobs=8
```


## Test the Solers Module

```powershell
$engine = (Resolve-Path .\bin\solers.windows.editor.dev.x86_64.console.exe).Path
& $engine --headless --test --test-case="*Solers*" --no-colors
python modules/solers_ai/tests/native_script_smoke.py $engine
```

The integration check verifies authoring without EditorNode, PNG/GLB imports, UID persistence, scene reload, conflicts, approvals, cancellation and timeout.

## Contributing

Read [AGENTS.md](AGENTS.md), the [execution plan](reconstruction/plan.md), and [CONTRIBUTING.md](CONTRIBUTING.md). Keep each change independently verifiable.

## License

Solers is a fork of [Godot Engine](https://godotengine.org) under the [MIT license](LICENSE.txt). See [COPYRIGHT.txt](COPYRIGHT.txt) for attribution. Solers is not affiliated with the Godot Foundation.
