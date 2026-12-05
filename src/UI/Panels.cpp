#include <CyNodalGraphShader/UI/Panels.h>
#include <imgui.h>

namespace CyNodalGraphShader::UI {
namespace {
GraphConstraintProfile profile(const EditorSession &s) {
    auto p = s.options.context ? s.options.context->constraints() : s.options.constraints;
    if (s.graph.mode == ExecutionMode::Dataflow && p.allowedExecutionModes == AllowedExecutionModes::Both)
        p.allowedExecutionModes = AllowedExecutionModes::DataflowOnly;
    return p;
}
NodeId selected(const EditorSession &s) {
    return s.canvas.selection.empty() ? 0 : s.canvas.selection.front();
}
bool child(const char *name, ImVec2 size) {
    return ImGui::BeginChild(name, size, ImGuiChildFlags_Borders);
}
struct PalettePin {
    NodeId node = 0;
    PinType type;
    bool output = false;
    std::size_t input = 0;
    int execBranch = -3;
};
std::optional<PalettePin> pendingPin(const EditorSession &s) {
    if (!s.palettePin)
        return std::nullopt;
    if (s.execPins.contains(s.palettePin)) {
        auto pin = s.execPins.at(s.palettePin);
        PalettePin result;
        result.node = pin.node;
        result.type.base = BaseType::Exec;
        result.output = pin.branch != -2;
        result.execBranch = pin.branch;
        return result;
    }
    for (const auto &[id, node] : s.graph.nodes)
        for (std::size_t i = 0; i < node.pins.size(); ++i)
            if (node.pins[i].id == s.palettePin)
                return PalettePin{id, node.pins[i].type, node.pins[i].output, i ? i - 1 : 0, -3};
    return std::nullopt;
}
void addPaletteNode(EditorSession &s, const NodeDef &def) {
    auto pin = pendingPin(s);
    s.edit([&](NodeGraph &graph) {
        auto id = s.palette.instantiate(graph, def.id);
        if (!pin)
            return;
        if (pin->type.base == BaseType::Exec) {
            if (pin->output) {
                if (pin->execBranch == -1)
                    graph.at(pin->node).next = id;
                else
                    graph.at(pin->node).branches.at(static_cast<std::size_t>(pin->execBranch)) = id;
            } else
                graph.at(id).next = pin->node;
        } else {
            auto compatible = [&](PinType a, PinType b) {
                return s.generator.conversions.find(a, b).has_value();
            };
            std::string error;
            if (pin->output) {
                for (std::size_t i = 0; i < def.inputs.size(); ++i)
                    if (compatible(pin->type, def.inputs[i])) {
                        graph.connect(pin->node, id, i, error, compatible);
                        break;
                    }
            } else
                graph.connect(id, pin->node, pin->input, error, compatible);
        }
    });
    s.palettePin = 0;
}
} // namespace
void DrawGraphCanvas(EditorSession &s, ImVec2 size) {
    std::vector<cyui::Node> nodes;
    std::vector<cyui::NodeLink> links;
    std::vector<cyui::NodeGroup> groups;
    std::vector<cyui::NodeReroute> reroutes;
    s.execPins.clear();
    auto uiId = s.graph.nextId();
    std::map<NodeId, PinId> execInputs;
    std::map<std::pair<NodeId, int>, PinId> execOutputs;
    std::map<std::uint64_t, EditorSession::ExecPin> execLinks;
    for (const auto &[id, n] : s.graph.nodes) {
        cyui::Node v;
        v.id = id;
        v.label = n.definition + (n.symbol.empty() ? "" : " : " + n.symbol);
        v.position = {n.x, n.y};
        for (const auto &p : n.pins) {
            cyui::NodePin pin;
            pin.id = p.id;
            pin.label = p.name;
            pin.colorIndex = p.type.base == BaseType::Exec ? 7 : static_cast<int>(p.type.semantic) % 8;
            (p.output ? v.outputs : v.inputs).push_back(pin);
        }
        if (s.graph.mode == ExecutionMode::Imperative &&
            ((!isPure(n.op) && n.op != Op::GetVar) || (n.op == Op::CustomCode && !n.custom.pure))) {
            auto input = uiId++;
            s.execPins[input] = {id, -2};
            execInputs[id] = input;
            v.inputs.insert(v.inputs.begin(), {input, "Exec", 7});
            auto output = uiId++;
            s.execPins[output] = {id, -1};
            execOutputs[{id, -1}] = output;
            v.outputs.push_back({output, "Next", 7});
            for (std::size_t b = 0; b < n.branches.size(); ++b) {
                auto pin = uiId++;
                s.execPins[pin] = {id, static_cast<int>(b)};
                execOutputs[{id, static_cast<int>(b)}] = pin;
                v.outputs.push_back({pin, "Region " + std::to_string(b), 7});
            }
        }
        nodes.push_back(std::move(v));
    }
    for (const auto &link : s.graph.links)
        links.push_back({link.id, link.from, link.to, 0});
    for (const auto &[id, n] : s.graph.nodes) {
        if (n.next && execOutputs.contains({id, -1}) && execInputs.contains(n.next)) {
            execLinks[uiId] = {id, -1};
            links.push_back({uiId++, execOutputs.at({id, -1}), execInputs.at(n.next), 7});
        }
        for (std::size_t b = 0; b < n.branches.size(); ++b)
            if (n.branches[b] && execOutputs.contains({id, static_cast<int>(b)}) &&
                execInputs.contains(n.branches[b])) {
                execLinks[uiId] = {id, static_cast<int>(b)};
                links.push_back(
                    {uiId++, execOutputs.at({id, static_cast<int>(b)}), execInputs.at(n.branches[b]), 7});
            }
    }
    for (const auto &g : s.graph.groups)
        groups.push_back({g.id, {g.x, g.y}, {g.width, g.height}, g.name, 0});
    for (const auto &r : s.graph.reroutes)
        reroutes.push_back({r.id, r.link, {r.x, r.y}});
    cyui::NodeOptions options;
    options.revision = s.revision();
    options.groups = groups;
    options.reroutes = reroutes;
    options.allocateId = [&] { return uiId++; };
    options.canConnect = [&](PinId a, PinId b) {
        bool ea = s.execPins.contains(a), eb = s.execPins.contains(b);
        if (ea || eb)
            return ea && eb && s.execPins.at(a).branch != -2 && s.execPins.at(b).branch == -2;
        auto copy = s.graph;
        std::string error;
        return copy.connectPins(a, b, error, [&](PinType from, PinType to) {
            return s.generator.conversions.find(from, to).has_value();
        });
    };
    auto draggedPin = s.canvas.wiring ? s.canvas.wire : 0;
    auto edit = cyui::nodeEditor("Graph", s.canvas, nodes, links, size, options);
    if (draggedPin && !s.canvas.wiring && !edit.connect) {
        s.palettePin = draggedPin;
        s.paletteOpen = true;
    }
    if (s.canvas.focused && ImGui::GetIO().KeyCtrl && !ImGui::GetIO().WantTextInput) {
        if (ImGui::IsKeyPressed(ImGuiKey_C, false)) {
            // An exception must not escape the ImGui frame (e.g. a non-finite value cannot be serialized).
            try {
                ImGui::SetClipboardText(s.copySelection().c_str());
            } catch (const std::exception &e) {
                s.lastError = e.what();
            }
        }
        if (ImGui::IsKeyPressed(ImGuiKey_V, false)) {
            const char *text = ImGui::GetClipboardText();
            if (text && std::string_view(text).starts_with("CyNodalGraphShader\n")) {
                try {
                    s.paste(text);
                    s.canvas.clipboardError.clear();
                } catch (const std::exception &e) {
                    s.lastError = e.what();
                }
            }
        }
    }
    if (edit.connect) {
        if (s.execPins.contains(edit.connectFrom) && s.execPins.contains(edit.connectTo)) {
            auto from = s.execPins.at(edit.connectFrom), to = s.execPins.at(edit.connectTo);
            s.edit([&](NodeGraph &g) {
                if (from.branch == -1)
                    g.at(from.node).next = to.node;
                else if (from.branch >= 0)
                    g.at(from.node).branches.at(static_cast<std::size_t>(from.branch)) = to.node;
                if (!g.entry)
                    g.entry = from.node;
            });
        } else
            s.edit([&](NodeGraph &g) {
                if (!g.connectPins(edit.connectFrom, edit.connectTo, s.lastError,
                                   [&](PinType from, PinType to) {
                                       return s.generator.conversions.find(from, to).has_value();
                                   }))
                    throw std::invalid_argument(s.lastError);
            });
    }
    if (edit.moved.committed())
        s.edit([&](NodeGraph &g) {
            for (const auto &move : edit.moved.value)
                if (g.nodes.contains(move.id)) {
                    g.at(move.id).x = move.position.x;
                    g.at(move.id).y = move.position.y;
                }
        });
    if (!edit.removeNodes.empty())
        s.edit([&](NodeGraph &g) {
            for (auto id : edit.removeNodes)
                g.remove(id);
        });
    auto removedLinks = edit.removeLinks;
    if (edit.linkRemoved)
        removedLinks.push_back(edit.removeLink);
    if (!removedLinks.empty())
        s.edit([&](NodeGraph &g) {
            for (auto id : removedLinks) {
                auto it = execLinks.find(id);
                if (it == execLinks.end())
                    g.disconnect(id);
                else if (g.nodes.contains(it->second.node)) {
                    auto &n = g.at(it->second.node);
                    if (it->second.branch == -1)
                        n.next = 0;
                    else
                        n.branches.at(static_cast<std::size_t>(it->second.branch)) = 0;
                }
            }
        });
    if (!edit.removeGroups.empty() || !edit.removeReroutes.empty())
        s.edit([&](NodeGraph &g) {
            std::erase_if(g.groups, [&](const Group &group) {
                return std::find(edit.removeGroups.begin(), edit.removeGroups.end(), group.id) !=
                       edit.removeGroups.end();
            });
            std::erase_if(g.reroutes, [&](const Reroute &reroute) {
                return std::find(edit.removeReroutes.begin(), edit.removeReroutes.end(), reroute.id) !=
                       edit.removeReroutes.end();
            });
        });
    // Context-menu "Add comment group" and link double-click/"Add reroute" report new items here.
    if (!edit.created.groups.empty() || !edit.created.reroutes.empty())
        s.edit([&](NodeGraph &g) {
            for (const auto &group : edit.created.groups)
                g.groups.push_back(
                    {group.id, group.label, group.position.x, group.position.y, group.size.x, group.size.y});
            for (const auto &r : edit.created.reroutes)
                if (std::any_of(g.links.begin(), g.links.end(),
                                [&](const Link &l) { return l.id == r.link; }))
                    g.reroutes.push_back({r.id, r.link, r.position.x, r.position.y});
            g.restoreNextId(std::max(g.nextId(), uiId));
        });
    if (edit.groups.committed())
        s.edit([&](NodeGraph &g) {
            g.groups.clear();
            for (const auto &group : edit.groups.value)
                g.groups.push_back(
                    {group.id, group.label, group.position.x, group.position.y, group.size.x, group.size.y});
            g.restoreNextId(std::max(g.nextId(), uiId));
        });
    if (edit.reroutes.committed())
        s.edit([&](NodeGraph &g) {
            g.reroutes.clear();
            for (const auto &r : edit.reroutes.value)
                g.reroutes.push_back({r.id, r.link, r.position.x, r.position.y});
            g.restoreNextId(std::max(g.nextId(), uiId));
        });
}
void DrawNodePalette(EditorSession &s, ImVec2 size) {
    auto defs = s.palette.palette(profile(s));
    auto pin = pendingPin(s);
    if (pin)
        std::erase_if(defs, [&](const NodeDef &def) {
            if (pin->type.base == BaseType::Exec)
                return isPure(def.op) || def.op == Op::GetVar;
            if (pin->output)
                return std::none_of(def.inputs.begin(), def.inputs.end(), [&](PinType t) {
                    return s.generator.conversions.find(pin->type, t).has_value();
                });
            return !s.generator.conversions.find(def.output, pin->type).has_value();
        });
    std::vector<cyui::Command> commands;
    for (std::size_t j = 0; j < defs.size(); ++j) {
        cyui::Command c;
        c.id = j + 1;
        c.label = defs[j].label;
        c.category = defs[j].category;
        commands.push_back(c);
    }
    if (child("Node palette", size)) {
        if (ImGui::Button("Search nodes")) {
            s.palettePin = 0;
            s.paletteOpen = true;
        }
        for (const auto &def : defs)
            if (ImGui::Selectable(def.label.c_str()))
                addPaletteNode(s, def);
    }
    ImGui::EndChild();
    bool wasOpen = s.paletteOpen;
    auto id = cyui::commandPalette("Add node", s.paletteOpen, s.paletteState, commands);
    if (wasOpen && !s.paletteOpen && !id)
        s.palettePin = 0;
    if (id && id <= defs.size())
        addPaletteNode(s, defs[static_cast<std::size_t>(id - 1)]);
}
void DrawInspector(EditorSession &s, ImVec2 size) {
    if (child("Inspector", size)) {
        auto id = selected(s);
        if (s.graph.nodes.contains(id)) {
            const auto &n = s.graph.at(id);
            std::vector<cyui::Property> properties;
            cyui::Property symbol;
            symbol.id = 1;
            symbol.label = "Name";
            symbol.value = n.symbol;
            properties.push_back(symbol);
            if (n.op == Op::GetVar || n.op == Op::SetVar || n.op == Op::DeclareVar || n.op == Op::ForLoop) {
                cyui::Property variable;
                variable.id = 3;
                variable.label = "Variable";
                cyui::PropertyEnum choice;
                choice.type = "LocalVariable";
                choice.value = static_cast<std::int64_t>(n.variable);
                for (const auto &[key, v] : s.graph.variables)
                    choice.items.emplace_back(static_cast<std::int64_t>(key), v.name);
                variable.value = choice;
                properties.push_back(variable);
            }
            if (n.op == Op::ForLoop || n.op == Op::WhileLoop) {
                cyui::Property limit;
                limit.id = 4;
                limit.label = "Maximum iterations";
                limit.value = static_cast<std::int64_t>(n.maxIterations);
                limit.integerMinimum = 1;
                limit.integerMaximum = profile(s).maxLoopIterations;
                properties.push_back(limit);
                cyui::Property unroll;
                unroll.id = 5;
                unroll.label = "Unroll";
                unroll.value = n.unroll;
                properties.push_back(unroll);
            }
            if (n.op == Op::CustomCode) {
                cyui::Property pure;
                pure.id = 6;
                pure.label = "Pure function";
                pure.value = n.custom.pure;
                properties.push_back(pure);
            }
            if (n.op == Op::Constant) {
                cyui::Property value;
                value.id = 2;
                value.label = "Value";
                cyui::PropertyVector vector;
                for (unsigned i = 0; i < n.literal.size; ++i)
                    vector.values.push_back(n.literal.data[i]);
                value.value = vector;
                properties.push_back(value);
            }
            for (const auto &edit : cyui::inspector("Properties", s.inspector, properties, s.revision()))
                if (edit.edit.committed())
                    s.edit([&](NodeGraph &g) {
                        if (edit.id == 1)
                            g.at(id).symbol = std::get<std::string>(edit.edit.value);
                        else if (edit.id == 3)
                            g.at(id).variable =
                                static_cast<VariableId>(std::get<cyui::PropertyEnum>(edit.edit.value).value);
                        else if (edit.id == 4)
                            g.at(id).maxIterations =
                                static_cast<std::uint32_t>(std::get<std::int64_t>(edit.edit.value));
                        else if (edit.id == 5)
                            g.at(id).unroll = std::get<bool>(edit.edit.value);
                        else if (edit.id == 6)
                            g.at(id).custom.pure = std::get<bool>(edit.edit.value);
                        else {
                            auto values = std::get<cyui::PropertyVector>(edit.edit.value).values;
                            auto &v = g.at(id).literal;
                            v.size = static_cast<std::uint8_t>(values.size());
                            std::copy(values.begin(), values.end(), v.data.begin());
                        }
                    });
        } else
            ImGui::TextUnformatted("Select a node");
    }
    ImGui::EndChild();
}
void DrawVariablesPanel(EditorSession &s, ImVec2 size) {
    if (child("Variables", size)) {
        if (ImGui::Button("Add local variable"))
            s.edit([](NodeGraph &g) { g.addVariable("Local" + std::to_string(g.variables.size())); });
        auto variables = s.graph.variables;
        for (const auto &[id, v] : variables) {
            ImGui::PushID(static_cast<int>(id));
            ImGui::TextUnformatted(v.name.c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton("Get"))
                s.edit([&](NodeGraph &g) {
                    auto n = g.add(Op::GetVar, v.type);
                    g.at(n).variable = id;
                });
            ImGui::SameLine();
            if (ImGui::SmallButton("Set"))
                s.edit([&](NodeGraph &g) {
                    auto n = g.add(Op::SetVar, v.type, {0});
                    g.at(n).variable = id;
                });
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
}
void DrawCustomCodePanel(EditorSession &s, ImVec2 size) {
    auto id = selected(s);
    if (!s.graph.nodes.contains(id) || s.graph.at(id).op != Op::CustomCode) {
        if (child("Custom code", size))
            ImGui::TextUnformatted("Select a CustomCode node");
        ImGui::EndChild();
        return;
    }
    if (child("Custom code", size)) {
        auto language = static_cast<int>(s.customLanguage);
        const char *names[] = {"Slang", "GLSL", "HLSL"};
        bool changed = ImGui::Combo("Language", &language, names, 3);
        auto target = static_cast<ShaderLanguage>(language);
        if (s.customNode != id || changed) {
            s.customNode = id;
            s.customLanguage = target;
            auto it = s.graph.at(id).custom.variants.find(target);
            s.customCode.setText(it == s.graph.at(id).custom.variants.end() ? "return a0;" : it->second,
                                 true);
            s.customCode.setLanguage(target == ShaderLanguage::Glsl ? cyui::CodeLanguage::glsl
                                                                    : cyui::CodeLanguage::hlsl);
        }
        if (s.customCode.draw("Source", {0, 0})) {
            auto text = s.customCode.text();
            s.edit([&](NodeGraph &g) { g.at(id).custom.variants[target] = text; });
        }
    }
    ImGui::EndChild();
}
void DrawGeneratedCodePanel(EditorSession &s, ImVec2 size) {
    if (child("Generated code", size)) {
        int language = static_cast<int>(s.options.language);
        const char *names[] = {"Slang", "GLSL", "HLSL"};
        if (ImGui::Combo("Target", &language, names, 3)) {
            s.options.language = static_cast<ShaderLanguage>(language);
            s.markDirty();
        }
        ImGui::Checkbox("Diff", &s.showDiff);
        if (s.showDiff)
            cyui::diffViewer("Code diff", s.diffState, s.diff);
        else
            s.generatedCode.draw("Generated", {0, 0});
    }
    ImGui::EndChild();
}
void DrawPreviewPanel(EditorSession &s, IPreviewRenderer *renderer, ImVec2 size) {
    NullPreviewRenderer nullRenderer;
    auto *active = renderer ? renderer : &nullRenderer;
    s.preview.camera = s.viewport.camera;
    auto image = active->render(s.generated, s.preview);
    if (s.preview.kind == PreviewKind::Mesh3D)
        cyui::viewport("Preview", s.viewport, image, size, true);
    else if (s.preview.kind == PreviewKind::Frame2D)
        cyui::imageViewport("Preview", s.frame, image, size);
    else {
        if (child("Buffer preview", size))
            for (const auto &[name, v] : s.preview.parameters) {
                ImGui::TextUnformatted(name.c_str());
                for (unsigned i = 0; i < v.size; ++i) {
                    ImGui::SameLine();
                    ImGui::Text("%.6g", v.data[i]);
                }
            }
        ImGui::EndChild();
    }
}
void DrawDiagnosticsPanel(EditorSession &s, ImVec2 size) {
    std::vector<cyui::Diagnostic> diagnostics;
    std::map<cyui::ItemId, NodeId> nodes;
    cyui::ItemId index = 1;
    for (const auto &d : s.generated.diagnostics) {
        cyui::Diagnostic row;
        row.id = index;
        row.level = d.severity == Severity::Error     ? cyui::LogLevel::error
                    : d.severity == Severity::Warning ? cyui::LogLevel::warning
                                                      : cyui::LogLevel::info;
        row.source = d.code;
        row.message = d.message;
        row.line = d.line;
        diagnostics.push_back(row);
        nodes[index++] = d.node;
    }
    auto clicked = cyui::diagnosticList("Diagnostics", diagnostics, size);
    if (clicked && nodes.at(clicked))
        s.canvas.reveal = nodes.at(clicked);
}
void DrawWorkspace(EditorSession &s, IPreviewRenderer *r, ImVec2 size) {
    s.update();
    if (child("Shader workspace", size)) {
        if (ImGui::Button("Undo"))
            s.undo();
        ImGui::SameLine();
        if (ImGui::Button("Redo"))
            s.redo();
        if (ImGui::BeginTabBar("Panels")) {
            if (ImGui::BeginTabItem("Graph")) {
                DrawGraphCanvas(s, {0, 320});
                DrawNodePalette(s, {0, 150});
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Inspector")) {
                DrawInspector(s, {0, 250});
                DrawVariablesPanel(s, {0, 180});
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Custom code")) {
                DrawCustomCodePanel(s, {0, 400});
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Generated")) {
                DrawGeneratedCodePanel(s, {0, 400});
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Preview")) {
                DrawPreviewPanel(s, r, {400, 300});
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Diagnostics")) {
                DrawDiagnosticsPanel(s, {0, 250});
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::EndChild();
}
} // namespace CyNodalGraphShader::UI
