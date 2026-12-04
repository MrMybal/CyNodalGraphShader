#pragma once
#include "EditorSession.h"
namespace CyNodalGraphShader::UI {
void DrawGraphCanvas(EditorSession &, ImVec2 size = {});
void DrawNodePalette(EditorSession &, ImVec2 size = {});
void DrawInspector(EditorSession &, ImVec2 size = {});
void DrawVariablesPanel(EditorSession &, ImVec2 size = {});
void DrawCustomCodePanel(EditorSession &, ImVec2 size = {});
void DrawGeneratedCodePanel(EditorSession &, ImVec2 size = {});
void DrawPreviewPanel(EditorSession &, IPreviewRenderer * = nullptr, ImVec2 size = {});
void DrawDiagnosticsPanel(EditorSession &, ImVec2 size = {});
void DrawWorkspace(EditorSession &, IPreviewRenderer * = nullptr, ImVec2 size = {});
} // namespace CyNodalGraphShader::UI
