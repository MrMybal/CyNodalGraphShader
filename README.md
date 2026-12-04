<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/en/overview">Manual</a><br>
      <a href="https://github.com/MrMybal/CyNodalGraphShader">Repository</a><br><br>
      <sub>README</sub><br><a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle"><strong>C++20<br>Shader graphs</strong></td>
    <td width="300" align="right" valign="top">
      <p><sub>Library license</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Version</sub><br><a href="VERSION.md"><strong>1.0.0</strong></a><br><strong>SOURCE EDITION</strong></p>
    </td>
  </tr>
</table>

<h1 align="center">CyNodalGraphShader</h1>

A modular C++20 library for engine and tools developers who need typed shader graphs, structured compilation and an embeddable editor. Generate Slang, GLSL or HLSL from Dataflow and Imperative graphs.

> **Source edition · 1.0.0**
>
> Build the library and select the modules your host uses. The host provides graphics resources and rendering. See the [version notes and integration limits](VERSION.md) and [issue tracker](https://github.com/MrMybal/CyNodalGraphShader/issues).

## From graph to engine

Core owns the graph, semantic pin types, variables, serialization and undo history without UI or GPU dependencies. Generator lowers the graph into structured SSA regions, verifies it, optimizes values and emits callable code or a complete shader wrapper. Register each language backend explicitly.

The optional CyUI editor supplies graph, palette, inspector, variables, code, diagnostics and preview panels inside an application-owned ImGui frame. Compose individual panels or use the tabbed workspace.

## Features

- **Execution:** pure Dataflow expressions and ordered Imperative branches, local variables, loops and effects.
- **Optimization:** bounded fixed-point folding, dominance-aware CSE, dead-code/branch removal, optional CPU preshader extraction and affine vertex hoisting. IEEE-changing algebra requires explicit permission.
- **Integration:** semantic conversions, constraints, Material/PostProcess/UI/Compute/Vfx contexts and engine-specific generation hooks.
- **Large worlds:** DoubleFloat, TileOffset and optional native FP64, subtracting relative positions before narrowing.
- **Custom code:** per-language node bodies, function libraries and an optional CyShaderConverter bridge.
- **Offline manual:** English and French reader generated with CyDoc **0.2.0**. Open `Documentation/Documentation.html` locally with its complete `DocData` folder.

---

## Installation

This edition is distributed as source. Use CMake **3.24+**, Ninja and a C++20 compiler. The Windows helper uses Visual Studio's C++ tools, clang-cl and lld-link. The configure step does not download dependencies.

```sh
git clone https://github.com/MrMybal/CyNodalGraphShader.git
cd CyNodalGraphShader
cmake --preset minimal -DCMAKE_CXX_COMPILER=clang++
cmake --build --preset minimal
ctest --preset minimal
cmake --install build/minimal
```

On Windows, run `./tools/Build.ps1 -Preset minimal` from PowerShell instead of the configure/build/test commands. The minimal preset builds Core, Generator and Slang without CyUI.

## Source, build and integration

| Preset | Modules |
|---|---|
| `core` | Graph model only |
| `minimal` | Core, Generator, Slang |
| `headless` | Three backends, standard library, LWC and contexts without UI |
| `full` | Headless modules plus the local CyUI editor |

For `full`, supply `CYUI_DIR` or a CyUI CMake package providing Core, Nodes, CodeEditor, Inspector, Viewport, Diagnostics, Diff, Curves and Commands. The Windows helper accepts `-CyUI <source-directory>` and can find a sibling `CyImgui_Interface` checkout. ConverterBridge is disabled by default; enable `CYNODALGRAPH_ENABLE_CONVERTER_BRIDGE` and supply `CYSHADERCONVERTER_DIR` to use it.

```cpp
#include <CyNodalGraphShader/Generator/Generator.h>
#include <CyNodalGraphShader/Generator/Backends/SlangBackend.h>
using namespace CyNodalGraphShader;

NodeGraph graph;
auto uv = graph.input("UV", Float(2));
auto tiling = graph.uniform("Tiling");
auto mapped = graph.add(Op::Multiply, Float(2), {uv, tiling});
graph.outputs["OutColor"] = graph.add(Op::Sin, Float(2), {mapped});

ShaderGraphGenerator generator;
generator.backends.add(std::make_shared<SlangBackend>());
auto shader = generator.generate(graph);
// Inspect shader.success and shader.diagnostics before using shader.source.
```

Install the package, point `CMAKE_PREFIX_PATH` at its prefix and link the requested components:

```cmake
find_package(CyNodalGraphShader 1 CONFIG REQUIRED
  COMPONENTS Core Generator BackendSlang)
target_link_libraries(my_engine PRIVATE
  CyNodalGraphShader::Core
  CyNodalGraphShaderGenerator
  CyNodalGraphShader::BackendSlang)
```

`CyNodalGraphShaderGenerator` aliases Generator. Optional targets are `BackendGlsl`, `BackendHlsl`, `LibStandard`, `SpecLwc`, `Contexts`, `UI` and `ConverterBridge` in the `CyNodalGraphShader::` namespace. Corresponding `CYNODALGRAPH_ENABLE_*` switches select the modules. `CYNODALGRAPH_BUILD_GENERATOR` controls Generator itself.

<details>
<summary>Shader compiler tools</summary>

The host compiles generated source. Contract suites can also compile generated shaders to SPIR-V and invoke `spirv-val` with local tools. Supply `CYNODALGRAPH_SLANGC`, `CYNODALGRAPH_GLSLANG` and `CYNODALGRAPH_SPIRV_VAL`, or `CYNODALGRAPH_SHADER_TOOLS_DIR`.

```powershell
./tools/InstallSlang.ps1 -SdkDirectory /path/to/slang-sdk
```

This copies an existing Slang SDK into the ignored build directory. `tools/BuildShaderTools.ps1 -Sources <dependency-sources>` builds glslang and SPIRV-Tools from existing sources. Neither helper downloads a compiler. Set `CYNODALGRAPH_REQUIRE_SPIRV_VALIDATION=ON` to require compiler and validator availability for every enabled backend when configuring tests.

</details>

---

## License

[MIT](LICENSE), Copyright (c) 2026 MrMybal CyberAlien. Dependency notices apply to the components selected by the host. This index does not replace their full license texts.

| Library / source | License / text | Use / scope |
|---|---|---|
| [CyUI](https://github.com/MrMybal/CyUI) | [MIT](https://github.com/MrMybal/CyUI/blob/main/LICENSE) | Optional editor; see upstream transitive notices |
| [CyShaderConverter](https://github.com/MrMybal/CyShaderConverter) | [MIT](https://github.com/MrMybal/CyShaderConverter/blob/main/LICENSE) | Optional converter bridge |
| [CyDoc 0.2.0](https://github.com/MrMybal/CyDoc) | [MIT](Documentation/DocData/licenses/CyDoc-MIT.txt) | Documentation reader and build tooling |
| [marked](https://github.com/markedjs/marked) / [PrismJS](https://github.com/PrismJS/prism) / [esbuild](https://github.com/evanw/esbuild) | [MIT](https://github.com/markedjs/marked/blob/master/LICENSE.md) / [MIT](https://github.com/PrismJS/prism/blob/master/LICENSE) / [MIT](https://github.com/evanw/esbuild/blob/main/LICENSE.md) | Documentation build dependencies |
| [Slang](https://github.com/shader-slang/slang) | [Apache-2.0 WITH LLVM-exception](https://github.com/shader-slang/slang/blob/master/LICENSE) | External compiler; optional converter backend |
| [glslang](https://github.com/KhronosGroup/glslang) | [Multiple permissive licenses](https://github.com/KhronosGroup/glslang/blob/main/LICENSE.txt) | External compiler; optional converter dependency |
| [SPIRV-Tools](https://github.com/KhronosGroup/SPIRV-Tools) | [Apache-2.0](https://github.com/KhronosGroup/SPIRV-Tools/blob/main/LICENSE) | External tooling; optional converter dependency |

## References

- [English manual](Documentation/Documentation.html#/en/overview) · [Manuel français](Documentation/Documentation.html#/fr/overview)
- [Version notes](VERSION.md) · [Issues](https://github.com/MrMybal/CyNodalGraphShader/issues)
- [Public headers](include/CyNodalGraphShader) · [Consumer CMake example](tests/Consumer)