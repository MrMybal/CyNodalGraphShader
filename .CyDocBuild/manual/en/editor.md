---
id: editor
title: Contexts, editor panels and previews
description: Apply context constraints and compose the CyUI editor inside a host application.
section: Guides
parent: overview
order: 40
revision: 1
---

## Select a context {#contexts}

`IShaderContext` supplies a name, constraints, stage and preview kind. The built-in contexts are Material, PostProcess, UI, Compute and Vfx. They describe contracts, not complete rendering engines.

Material requires BaseColor, Roughness, Metallic, Normal, Emissive and Opacity with their declared semantic types. PostProcess/UI require OutColor. Compute/Vfx provide dispatch-oriented inputs and Compute constraints. Configure matching typed values rather than changing output names alone.

`GraphConstraintProfile` controls execution modes, target languages, categories, forbidden nodes, CustomCode, FP64, inputs/outputs, sample budgets, interpolators and loop limits. A context attached to generation supplies the active profile and stage.

## Compose the panels {#panels}

Link `CyNodalGraphShader::UI` with local CyUI targets: Core, Nodes, CodeEditor, Inspector, Viewport, Diagnostics, Diff, Curves and Commands. The host creates the ImGui context and frame; the shader library creates no window.

Create an `EditorSession`, configure its graph, palette, backends and generation options, and choose the panels to draw:

```cpp
UI::DrawGraphCanvas(session);
UI::DrawNodePalette(session);
UI::DrawInspector(session);
UI::DrawVariablesPanel(session);
UI::DrawCustomCodePanel(session);
UI::DrawGeneratedCodePanel(session);
UI::DrawPreviewPanel(session, previewRenderer);
UI::DrawDiagnosticsPanel(session);
```

`DrawWorkspace` assembles the panels as tabs. Supply independent ImGui ID scopes when placing several editors in one window. The palette respects the graph profile and filters compatible nodes when adding from a pin. Exec wires use distinct visual pins.

## Manage edits {#session}

Use `session.edit` for undoable mutations. `undo` and `redo` traverse the command stack. Call `markDirty` after host-side graph changes. `update` regenerates source after a configurable idle delay, 100 ms by default; `update(true)` forces regeneration.

Typed copy/paste retains node code, pin types, variables and child graphs while allocating fresh IDs. The inspector configures constants, variable references, loop limits and purity. Generated code is read-only and can show an O0/optimized diff. Selecting a diagnostic reveals its source node.

## Supply a preview renderer {#preview}

`IPreviewRenderer::render` receives a `GeneratedShader` and `PreviewRequest`, then returns `cyui::ImageData`. The host owns texture lifetime and GPU upload. Mesh previews use OrbitCamera/ViewportState; frame previews use zoom/pan; BufferTable is a parameter-oriented fallback.

`NullPreviewRenderer` supplies dimensions without a GPU image. `SoftwarePreviewRenderer` evaluates supported pure numeric Dataflow and exposes RGBA8 pixels with an optional upload callback. Textures, mesh lighting, effects and actual GPU buffer tables require the engine's renderer.
