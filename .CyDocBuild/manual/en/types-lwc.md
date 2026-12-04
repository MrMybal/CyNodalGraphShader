---
id: types-lwc
title: Semantic types and large worlds
description: Apply explicit conversions and preserve relative position precision with LWC.
section: Guides
parent: generation
order: 32
revision: 1
---

## Describe a value {#types}

`PinType` combines a base type, rows/columns, a semantic tag and an optional custom type ID. Use `Float(3, SemanticTag::WorldNormal)` for an annotated vector, for example. Semantics describe meaning in addition to numeric storage.

The standard conversion registry supports numeric casts, scalar splats, vector truncation, units, angles and color conversions. An untagged numeric destination may consume ordinary annotated numeric components; WorldPositionLWC requires an explicit precision-preserving rule.

Implement `ITypeConversionRule::candidates` for additional conversions. `TypeConversionRegistry::find` searches a short path, limited to two steps by default. Supply an `ICodegenSpec::operation` implementation for custom conversion operations that the standard emitters do not know.

## Enable LWC {#configuration}

Link `SpecLwc`, use `LwcVector3()` on world-coordinate values, register `LwcConversionRule` and add a `LwcSpec` to generation options:

```cpp
#include <CyNodalGraphShader/Specs/LwcSpec.h>
generator.conversions.add(std::make_shared<LwcConversionRule>());
GenerationOptions options;
options.specs.push_back(std::make_shared<LwcSpec>());
```

The default representation is DoubleFloat. Choose `LwcRepresentation::TileOffset` or `NativeFP64` in `LwcSpecConfig` when the host uses another representation. Native FP64 also requires `allowFp64=true` in the active constraint profile and support from the graphics device.

## Subtract before narrowing {#relative}

```cpp
auto world = graph.uniform("World", LwcVector3());
auto camera = graph.uniform("Camera", LwcVector3());
graph.outputs["Relative"] = graph.add(Op::Subtract,
    Float(3, SemanticTag::RelativeWorldPosition), {world, camera});
```

LWC lowering computes the high-precision difference before producing float3. DoubleFloat uses hi/lo components; TileOffset subtracts tiles and local offsets before narrowing; NativeFP64 subtracts double3 values. Helpers are emitted only when live values need them.

`Add(LWC, float3)` adds an offset. Converting a world value to RelativeWorldPosition uses the `ViewOriginLWC` uniform. Supply that origin in the selected representation.

## Representation limits {#limits}

TileOffset uses GPU int3 tiles and a configurable tile size, 2^21 by default. Keep tile differences in the GPU int32 range and choose nearby origins. Float outputs retain float's relative precision limits. A custom engine representation can be expressed with its own type names, zero values and lowering operations.
