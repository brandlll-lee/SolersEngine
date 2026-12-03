# Solers

基于 Godot 的 AI 原生游戏引擎。外部 Agent 通过原生脚本操作引擎。

[English](README.md) · [原生脚本](docs/NATIVE_SCRIPTS.md) · [架构](docs/SOLERS_ARCHITECTURE.md) · [上游同步](docs/UPSTREAM.md)

```text
Claude / Codex → 原生脚本 → Solers 创作服务 → Godot 底层
                               ↑
                          人类编辑器工具
```

使用 Node、Resource 和 SceneTree 原生 API 开发游戏。Solers 提供场景事务、资源导入、文件校验、权限和结构化执行结果。Godot 编辑器提供场景树、检查器、调试和撤销。已有项目保留原文件和插件。扩展使用 Godot 现有 GDExtension 机制接入。

## 从源码构建

Solers 正在积极开发，目前通过源码分发。请使用对应平台的标准 [Godot 4.7 构建工具链](https://docs.godotengine.org/zh-cn/4.7/engine_details/development/compiling/index.html)。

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

发行版相关依赖请参阅 Godot 官方 [Linux/BSD 构建指南](https://docs.godotengine.org/zh-cn/4.7/engine_details/development/compiling/compiling_for_linuxbsd.html)。

### macOS

```bash
scons platform=macos target=editor dev_build=yes tests=yes debug_symbols=no num_jobs=8
```


## 测试 Solers 模块

```powershell
$engine = (Resolve-Path .\bin\solers.windows.editor.dev.x86_64.console.exe).Path
& $engine --headless --test --test-case="*Solers*" --no-colors
python modules/solers_ai/tests/native_script_smoke.py $engine
```

集成测试检查无 EditorNode 的创作流程、PNG/GLB 导入、UID 持久化、场景重载、冲突、审批、取消和超时。

## 参与贡献

阅读 [AGENTS.md](AGENTS.md)、[执行计划](reconstruction/plan.md) 和 [CONTRIBUTING.md](CONTRIBUTING.md)。每次提交必须可独立验证。

## 许可证

Solers 是 [Godot Engine](https://godotengine.org) 的分支，采用 [MIT 许可证](LICENSE.txt)。署名见 [COPYRIGHT.txt](COPYRIGHT.txt)。本项目与 Godot Foundation 无关联。
