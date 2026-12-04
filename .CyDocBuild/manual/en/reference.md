---
id: reference
title: Public integration reference
description: Find the public headers, CMake targets and ownership rules for an engine integration.
section: Reference
parent: overview
order: 50
revision: 1
---

## Modules and headers {#modules}

All C++ APIs use `CyNodalGraphShader`; editor APIs add `::UI`.

| CMake component | Public header |
|---|---|
| Core | `Graph.h`, `Types.h`, `Context.h`, `NodeRegistry.h` |
| Core documents/history | `Serialization.h`, `UndoStack.h` |
| Generator | `Generator/Generator.h`, `Generator/Ir.h` |
| BackendSlang | `Generator/Backends/SlangBackend.h` |
| BackendGlsl | `Generator/Backends/GlslBackend.h` |
| BackendHlsl | `Generator/Backends/HlslBackend.h` |
| SpecLwc | `Specs/LwcSpec.h` |
| Contexts | `Contexts/BuiltinContexts.h` |
| ConverterBridge | `Bridge/ConverterBridge.h` |
| UI | `UI/EditorSession.h`, `UI/Panels.h`, `UI/PreviewRenderer.h` |

Header paths are relative to the installed `CyNodalGraphShader/` include directory. `registerStandardLibrary(NodeRegistry&)` belongs to `LibStandard` and is declared in `NodeRegistry.h`.

## Main operations {#operations}

| Operation | Input and result |
|---|---|
| `NodeGraph::add` | Op, result PinType and argument node IDs; returns NodeId |
| `NodeGraph::connect` | Source, destination, input index and error; optionally a compatibility callback |
| `serialize` | Graph to deterministic JSON string |
| `deserialize` | JSON to destination graph; returns bool and error text |
| `CommandStack::edit` | Graph and mutation callback; records an undo transaction |
| `ShaderGraphGenerator::generate` | Graph and GenerationOptions; returns GeneratedShader |
| `PreshaderProgram::evaluate` | Named parameters to named CPU outputs; may throw on invalid inputs |
| `TypeConversionRegistry::find` | Source/destination types and optional hop limit; returns a conversion path |
| `verifyIr` | Structured IR to diagnostics |

`GeneratedShader` contains success, source, vertexSource, IR, optimization statistics, preshader, vertex hoists, bindings, uniform types and diagnostics. Inspect success and diagnostics before compiling or rendering.

## Ownership and concurrency {#ownership}

The graph owns its values and child documents. The host owns the ImGui context, GPU resources, preview renderer and external include resolution. Graphs and registries are mutable application data; do not edit them concurrently with generation.

A generator may serve concurrent read-only generations when its registered specifications and converter support that sharing. `CommandStack` and `EditorSession` belong to the editing thread. Engine-specific specification hooks and renderer callbacks must enforce their own lifetime and threading contracts.

Use [generation specifications](doc:generation#specifications) for custom contracts rather than editing emitter implementation files in a consumer project.
