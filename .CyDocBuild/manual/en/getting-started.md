---
id: getting-started
title: Build and integrate the library
description: Configure a minimal build, install the package and link a C++ consumer.
section: Guides
parent: overview
order: 10
revision: 1
---

## Minimal source build {#minimal}

Use CMake 3.24 or newer, Ninja and a C++20 compiler. The configure step does not download dependencies. The minimal preset enables Core, Generator and BackendSlang without CyUI or the other optional modules.

```sh
cmake --preset minimal -DCMAKE_CXX_COMPILER=clang++
cmake --build --preset minimal
ctest --preset minimal
cmake --install build/minimal
```

On Windows, the helper selects the installed Visual Studio C++ toolchain, clang-cl and lld-link:

```powershell
./tools/Build.ps1 -Preset minimal
```

The presets enable contract tests and measurements. Outside the presets, tests are opt-in through `CYNODALGRAPH_BUILD_TESTS` and `CYNODALGRAPH_BUILD_BENCHMARKS`.

## Choose optional modules {#configuration}

`headless` enables all three emitters and the standard, LWC and context modules without the UI. `full` additionally requires local CyUI sources or a package that provides its required targets. `core` builds the graph model alone.

```sh
cmake --preset full -DCYUI_DIR=/path/to/CyUI -DCMAKE_CXX_COMPILER=clang++
cmake --build --preset full
```

Set individual `CYNODALGRAPH_ENABLE_*` switches to select languages and services. Disable `CYNODALGRAPH_ENABLE_UI` when integrating into a runtime without an editor. The ConverterBridge is disabled by default and requires an explicitly supplied CyShaderConverter package or source tree.

## Consume the installed package {#consumer}

Point `CMAKE_PREFIX_PATH` at the installation prefix and request the components your consumer uses:

```cmake
find_package(CyNodalGraphShader 1 CONFIG REQUIRED
  COMPONENTS Core Generator BackendSlang)
target_link_libraries(my_engine PRIVATE
  CyNodalGraphShader::Core
  CyNodalGraphShaderGenerator
  CyNodalGraphShader::BackendSlang)
```

`CyNodalGraphShaderGenerator` is the CMake alias for Generator. The C++ alias of the same name lives in `CyNodalGraphShader`. A component-only consumer does not need the UI dependencies of other installed components.

The installed documentation is under the package's `share/CyNodalGraphShader/Documentation` directory. Open `Documentation.html` with the complete `DocData` folder beside it.

Continue with [your first graph](doc:dataflow#first-graph).
