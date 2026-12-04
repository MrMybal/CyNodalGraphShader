#pragma once
#include "../UndoStack.h"
#include "PreviewRenderer.h"
#include <chrono>
#include <cyui/modules/CodeEditor.h>
#include <cyui/modules/Commands.h>
#include <cyui/modules/Diagnostics.h>
#include <cyui/modules/Diff.h>
#include <cyui/modules/Inspector.h>
#include <cyui/modules/Nodes.h>

namespace CyNodalGraphShader::UI {
class EditorSession {
  public:
    NodeGraph graph;
    CommandStack commands;
    NodeRegistry palette;
    ShaderGraphGenerator generator;
    GenerationOptions options;
    GeneratedShader generated;
    PreviewRequest preview;
    cyui::NodeState canvas;
    cyui::InspectorState inspector;
    cyui::CommandState paletteState;
    cyui::ViewportState viewport;
    cyui::ImageState frame;
    cyui::CodeEditor customCode, generatedCode;
    cyui::DiffDocument diff;
    cyui::DiffState diffState;
    cyui::NodeNavigationState navigation;
    bool paletteOpen = false, showDiff = false;
    PinId palettePin = 0;
    std::string lastError;
    NodeId customNode = 0;
    ShaderLanguage customLanguage = ShaderLanguage::Slang;
    std::chrono::milliseconds compileDelay{100};
    void edit(const std::function<void(NodeGraph &)> &);
    bool undo();
    bool redo();
    std::string copySelection() const;
    std::vector<NodeId> paste(std::string_view);
    void markDirty();
    bool update(bool force = false);
    bool dirty() const {
        return dirty_;
    }
    std::uint64_t revision() const {
        return revision_;
    }
    // UI Exec pins are view identifiers; the persistent graph uses structured successor IDs.
    struct ExecPin {
        NodeId node = 0;
        int branch = -2;
    }; // -2 input, -1 next, >=0 region
    std::map<PinId, ExecPin> execPins;

  private:
    bool dirty_ = true;
    std::uint64_t revision_ = 1;
    std::chrono::steady_clock::time_point changed_ = std::chrono::steady_clock::now();
};
} // namespace CyNodalGraphShader::UI
