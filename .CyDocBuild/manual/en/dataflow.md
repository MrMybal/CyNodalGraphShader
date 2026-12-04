---
id: dataflow
title: Create a Dataflow shader
description: Build a pull-based expression graph and inspect its generated source.
section: Guides
parent: graphs
order: 21
revision: 1
---

## First graph {#first-graph}

Dataflow is the default execution mode. Pure expressions are evaluated from the values named in `outputs`; no Exec wire is needed.

```cpp
#include <CyNodalGraphShader/Generator/Generator.h>
#include <CyNodalGraphShader/Generator/Backends/SlangBackend.h>
using namespace CyNodalGraphShader;

NodeGraph graph;
auto uv = graph.input("UV", Float(2));
auto scale = graph.uniform("Tiling");
auto mapped = graph.add(Op::Multiply, Float(2), {uv, scale});
graph.outputs["OutColor"] = graph.add(Op::Sin, Float(2), {mapped});

ShaderGraphGenerator generator;
generator.backends.add(std::make_shared<SlangBackend>());
auto shader = generator.generate(graph);
if (!shader.success) {
    // Present shader.diagnostics to the user.
}
```

`UV` is a host-provided shader input; `Tiling` is a uniform parameter. The complete fragment wrapper converts this first output to float4. Use a callable module when your engine owns the entry point or needs several material outputs.

## Declare the contract {#outputs}

Output names become fields in `GraphOutput`. Use valid shader identifiers for input, uniform, function and output names. Names beginning with `cy_` are reserved for generated code.

Inputs carry a frequency annotation. Choose `Frequency::Vertex` only when the host really supplies a vertex-dependent value. Ordinary fragment inputs use `Pixel`; `uniform` establishes Uniform frequency. These annotations guide safe optimization.

## Add standard nodes {#catalogue}

Link `LibStandard`, call `registerStandardLibrary(registry)` and instantiate a `NodeDef` by its ID. Definitions supply input contracts and palette categories. The catalogue includes scalar and vector math, matrices, logic, textures, control nodes and CustomCode.

An instantiated draft node can have unconnected inputs. Connect the required pins before using it as an active root. Configure fields such as swizzles, variable references or code variants where the node requires them.

## Read the result {#result}

Check `GeneratedShader::success` before using its source. Diagnostics include a code, severity and source node ID. The result also contains the optimized IR, instruction statistics, resource bindings, uniform types and any CPU preshader work.

The generator does not compile source for a GPU driver. Pass the result to your engine's shader compiler, or use the optional [converter bridge](doc:custom-code#bridge).
