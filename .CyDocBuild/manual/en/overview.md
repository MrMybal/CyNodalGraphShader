---
id: overview
title: CyNodalGraphShader
description: Build shader graphs and integrate a modular C++20 shader compiler.
section: Guides
order: 0
revision: 1
---

## Choose your integration {#start}

CyNodalGraphShader is a C++20 library for applications that edit or compile shader graphs. Its Core owns typed nodes, semantic pins, variables and graph documents. Its Generator compiles those graphs into Slang, GLSL or HLSL. The optional editor integrates the real CyUI panels into an application-owned ImGui frame.

The host supplies graphics resources, shader compilation for its engine and the preview renderer. The library produces shader source and CPU preshader instructions; it does not create a graphics device.

- Start with [a minimal source build](doc:getting-started#minimal).
- Create a [Dataflow graph](doc:dataflow#first-graph) for materials or procedural expressions.
- Use [Imperative regions](doc:imperative#execution) for local variables, branches and loops.
- Embed [individual editor panels](doc:editor#panels) when building an authoring tool.

## Compilation pipeline {#pipeline}

```diagram
{"type":"flow","title":"From graph to shader","description":"Validation checks the active graph. Structured lowering creates SSA values and regions; optimization prepares source emission and optional CPU work.","nodes":[{"id":"graph","label":"Typed graph","x":0,"y":0},{"id":"ir","label":"Structured IR","x":260,"y":0},{"id":"opt","label":"Optimization","x":520,"y":0},{"id":"shader","label":"Shader + preshader","x":780,"y":0}],"edges":[{"from":"graph","to":"ir","label":"Validate and lower"},{"from":"ir","to":"opt","label":"Host passes"},{"from":"opt","to":"shader","label":"Emit"}]}
```

Dataflow and Imperative graphs use the same structured IR. Values have immutable IDs; ordered statements and nested regions preserve local-variable writes and effects. Generated control flow uses native branches and loops.

## Modules and license {#modules}

`Core` is independent of UI and GPU libraries. `Generator` depends on Core. Register only the backend modules that your application links. `LibStandard`, `SpecLwc`, `Contexts`, `ConverterBridge` and `UI` add optional services.

CyNodalGraphShader is licensed under MIT, Copyright (c) 2026 MrMybal CyberAlien. Optional dependencies retain their own licenses. The documentation reader uses CyDoc 0.2.0; its license is supplied in `DocData/licenses`.

Read the [integration reference](doc:reference#modules) for public headers and targets.
