# CyNodalGraphShader 1.0.0

[Français](VERSION.fr.md) · [README](README.md)

Source edition. This version identifies the CMake library package; the documentation reader uses CyDoc 0.2.0 separately.

## Included

Typed graph documents, undo/redo, Dataflow and Imperative compilation, structured SSA verification, Slang/GLSL/HLSL emitters, CPU preshaders, affine vertex hoisting, standard nodes, semantic conversions, LWC specifications, contexts and optional CyUI/ConverterBridge integration.

## Integration limits

- The host supplies its graphics device, binary shader compiler, resources, output contract and preview renderer.
- GPU uniform layouts come from the target shader compiler; generated type metadata alone does not define binary packing.
- Vertex hoisting is restricted to affine expressions. Unsafe algebra is opt-in. CPU/GPU intrinsic results need not be bit-identical.
- Native FP64 requires an enabled constraint profile and device support. TileOffset differences must remain in int32 range.
- ConverterBridge depends on its compiler backends and callable signature preservation; unsupported code requires a manual language variant.
- The software preview evaluates supported pure numeric Dataflow. It does not render meshes or sample textures.
- PowerShell helpers target Windows. Other environments use portable CMake with their own compiler and dependencies.

Report reproducible problems in the [issue tracker](https://github.com/MrMybal/CyNodalGraphShader/issues), including the selected modules and a small graph example.