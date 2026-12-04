---
id: generation
title: Generate and bind shader code
description: Select an emitter, choose a callable module and supply engine resource bindings.
section: Guides
parent: overview
order: 30
revision: 1
---

## Register an emitter {#backends}

Link and register `SlangBackend`, `GlslBackend` or `HlslBackend`, then set `GenerationOptions::language` to the corresponding `ShaderLanguage`. A backend that is not registered produces a diagnostic. Linking one backend does not require the other two.

`BackendOptions` selects the stage, entry point, function name and language profile. GLSL supports Vulkan 450/460 and OpenGL 330/450/460. HLSL exposes SM5.0, SM6.0 and SM6.6 settings. Choose operations and device features that the selected target supports.

## Callable module or complete shader {#modules}

```cpp
GenerationOptions options;
options.language = ShaderLanguage::Slang;
options.backend.mode = EmissionMode::CallableModule;
options.backend.functionName = "EvalMaterial";
auto shader = generator.generate(graph, options);
```

The callable form supplies `GraphInput`, `GraphOutput` and a function. Include or import it from an engine-owned shader. This is the preferred contract for multiple material outputs and custom vertex/fragment interfaces.

The complete form adds a standalone entry wrapper. Fragment and vertex wrappers convert the first output field to float4. A multi-output engine should map the returned structure explicitly through its own entry point or template.

## Resource contract {#bindings}

`bindings` describes resources; `uniformTypes` describes declared uniform fields, including extracted preshader outputs. The standard resources are float4 textures, separate samplers, rgba32f storage images and uint atomic buffers. OpenGL 330 uses combined samplers.

The host supplies resource objects and buffer uploads. Obtain binary offsets and alignment from the engine's shader compiler/reflection; these descriptions are not a universal layout shared by std140, HLSL cbuffers and custom structs.

## Compute entry point {#compute}

Set `backend.stage = ShaderStage::Compute` and choose `workgroupSize`. The standard wrapper writes float4 results to `cy_result`, using:

```text
(id.z * DispatchExtent.y + id.y) * DispatchExtent.x + id.x
```

Supply the uint3 uniform `DispatchExtent` with the total dispatched thread extent and allocate the corresponding buffer. The wrapper does not discard edge threads before evaluating the graph, since an early exit could invalidate group barriers. Use a callable module and guard memory accesses when dispatching a partially occupied domain.

## Host specifications {#specifications}

Append `ICodegenSpec` instances to `options.specs`. A specification can name custom types, provide `zeroValue`, lower operations, add a conditional preamble, remap bindings and supply `ISpecialLoweringPass` objects before or after optimization.

`shaderTemplate` accepts `{{preamble}}`, `{{declarations}}`, `{{function}}` and `{{entry}}`. Keep required helpers conditional on the live IR. Passes must preserve structured control flow and dominance; `verifyIr` diagnoses invalid value uses.
