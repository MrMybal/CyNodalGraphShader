---
id: troubleshooting
title: Diagnose integration problems
description: Resolve missing dependencies, graph diagnostics, shader bindings and preview failures.
section: Guides
parent: overview
order: 60
revision: 1
---

## Build or package failure {#build}

**CyUI targets are missing.** Build a headless preset, disable UI, or supply `CYUI_DIR`/`CMAKE_PREFIX_PATH` pointing at local CyUI with all required modules. CMake does not fetch it automatically.

**An installed component is not found.** Confirm it was enabled in the producing build, reinstall that build and use its prefix. Headers for an optional module do not imply its target is enabled.

**The Windows helper cannot find tools.** Install Visual Studio's C++ tools and LLVM components, or configure CMake directly in an appropriate developer shell. The helper is Windows-specific; portable presets accept a compiler selected by the host.

## Generation diagnostics {#graph}

**Backend is not registered.** Link the chosen backend module and add its instance to `generator.backends`.

**Conversion or input type mismatch.** Check the source pin, destination `inputTypes`, dimensions and semantic tags. Register any required host rule and lowering operation. A numeric cast cannot replace LWC relative-position subtraction.

**Missing required output or context input.** Use the exact names and semantic types from the active constraint profile. A context can require more than an OutColor field.

**Loop or execution cycle.** Replace back edges with a ForLoop/WhileLoop region. Provide a body, a valid induction variable and a finite iteration limit. Keep Break/Continue inside applicable regions.

**Gradient-control-flow diagnostic.** Use explicit LOD/gradients or refactor the varying condition. The explicit-LOD-zero policy changes mip selection; it is not an equivalent substitute for implicit gradients.

## Shader compilation or rendering {#shader}

**Custom code has no target variant.** Add a body in the chosen language or configure a converter with the needed backend. A converted shader that cannot retain the callable helper needs a manual variant.

**Uniforms appear incorrect.** Upload extracted preshader outputs and obtain the binary uniform layout from the target shader compiler. Do not copy std140 offsets into an unrelated cbuffer layout.

**Compute writes overlap or exceed the buffer.** Match DispatchExtent to the total dispatch and allocate the full linear result count. For partial domains, guard memory accesses in an engine-owned callable wrapper.

**Preview shows only a fallback.** Supply the renderer and its valid `cyui::ImageData` texture. The software reference does not implement a mesh renderer or texture sampling. Keep the texture alive while CyUI displays it.

## Offline manual {#manual}

Open `Documentation.html` with the complete `DocData` directory beside it. Preserve relative file names when installing the manual. No server, Node.js or documentation authoring tool is required for reading. If local browser storage is unavailable, reading and navigation remain available while personal bookmarks may last only for the session.
