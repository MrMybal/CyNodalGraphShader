---
id: optimization
title: Optimize GPU and CPU work
description: Choose an optimization profile, evaluate a preshader and connect vertex varyings.
section: Guides
parent: generation
order: 31
revision: 1
---

## Choose a profile {#profiles}

| Profile | Behavior |
|---|---|
| `O0_Debug` | Preserve explicit intermediate values for inspection |
| `O1_Fast` | Constant folding, algebraic identities, dead code/branch removal and dominance-aware CSE |
| `O2_Aggressive` | O1 work plus optional CPU preshader extraction and vertex hoisting |

Rewrites run to a fixed point with a bounded pass count. Texture reads with identical resources and sampling arguments can share a result when dominance and effects permit it. Effects prevent unsafe resource-read reuse.

`allowUnsafeAlgebra` authorizes transformations that can change NaN, signed-zero or rounding behavior, including multiplication-by-zero identities and FMA/rsqrt rewrites. Leave it disabled when these distinctions matter.

## Evaluate a preshader {#preshader}

Pure Uniform expressions can be evaluated once on the CPU instead of for every GPU invocation. The compiler extracts supported numeric operations into `GeneratedShader::preshader` and replaces their boundary values with uniform fields.

```cpp
std::map<std::string, Value> parameters{
    {"Time", Value(time)}, {"Speed", Value(speed)}
};
auto outputs = shader.preshader.evaluate(parameters);
// Upload the named outputs together with the shader's other uniforms.
```

Supply every parameter used by the extracted program. Missing values, incompatible shapes and undefined operations are reported as exceptions. Guarded expressions remain on the GPU so extraction does not evaluate a branch's invalid sqrt/log/division domain unconditionally.

The CPU evaluator rounds values to their declared type. GPU intrinsic precision can differ from the CPU math library; this mechanism does not promise identical bits on every graphics device.

## Move affine work to the vertex stage {#vertex}

Enable `enableVertexHoisting` and label genuine vertex inputs with `Frequency::Vertex`. The optimizer selects affine float expressions that preserve interpolation behavior, within `maxInterpolators`. Nonlinear expressions stay in the fragment stage.

`vertexSource` is a callable companion containing `EvalGraphVertex` and `VertexHoistN` outputs. Connect those outputs to the fragment's matching input fields in the engine's varying interface. The host still owns mesh attributes and position transforms.

## Inspect statistics {#statistics}

`OptimizationStats` counts IR values before and after the pipeline, commoned expressions, folded values, eliminated branches and extracted CPU/vertex outputs. Those are compiler IR counts, not GPU instruction counts. Use the generated source and your device compiler's tools to understand the final machine code.
