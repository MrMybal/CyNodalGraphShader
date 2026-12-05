---
id: custom-code
title: Custom code and shader libraries
description: Author language variants, expose external functions and optionally transpile callable code.
section: Guides
parent: generation
order: 33
revision: 2
---

## Author a node {#variants}

A CustomCode node has typed arguments named `a0`, `a1`, and so on. Its `custom.variants` map contains a function body for each supported target language.

```cpp
auto value = graph.input("Value");
auto custom = graph.add(Op::CustomCode, Float(), {value});
graph.at(custom).custom.variants[ShaderLanguage::Slang] =
    "return a0 * a0 + 0.125;";
graph.outputs["OutColor"] = custom;
```

The generator creates a wrapper and calls it with the node's arguments. Supply a target-language variant to avoid a converter dependency. For several outputs, use a custom result struct and define its type/initialization and engine output contract through a specification.

`custom.pure=false` places the node on the Imperative chain and preserves its ordered execution. Mark purity honestly: the optimizer relies on it. `custom.dependency` may supply an engine-owned include/import directive.

## Register a shader library {#libraries}

Create `ShaderFunction` descriptors with an ID, callable name, result and parameter types. Provide dependencies and/or inline bodies for each language. Add descriptors to `generator.libraries`, then call `expose(registry)` to add their functions to a node palette.

An `Op::LibraryCall` node uses the descriptor ID as its `symbol`. The generator emits the function call and the required dependency. It does not discover arbitrary source function declarations or resolve network imports.

`loadDescriptor` accepts JSON containing a `functions` array. Each entry supplies `id`, `name`, `result`, `parameters` and `dependencies`. Types use the schema-v1 array `[base, rows, cols, semantic, "customTypeId"]`. Prefer the typed C++ descriptor when maintaining host integrations.

## Optional ConverterBridge {#bridge}

Enable `CYNODALGRAPH_ENABLE_CONVERTER_BRIDGE` and supply `CYSHADERCONVERTER_DIR` or its installed CMake package. Create a `ConverterBridge` with a shared CyShaderConverter instance and assign it to `generator.converter`.

When a target-language body is absent, the bridge wraps supported numeric helpers in a shader, converts that shader and retains the callable helper. Arguments of any numeric scalar, vector or matrix type, including booleans, are accepted. Successful conversions use a bounded XXH64 cache with full-key collision checks. Complete shader source can also be passed directly to the bridge.

Conversion still depends on the available compiler backends and on preservation of the helper's callable signature. Unsupported resources, dependencies or signatures produce a diagnostic asking for a manual language variant. Converter messages are reported in the generation diagnostics and attributed to the custom node. The bridge never silently substitutes unrelated code.
