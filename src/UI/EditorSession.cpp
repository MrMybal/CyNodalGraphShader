#include <CyNodalGraphShader/Serialization.h>
#include <CyNodalGraphShader/UI/EditorSession.h>
#include <cmath>
#include <set>

namespace CyNodalGraphShader::UI {
void EditorSession::edit(const std::function<void(NodeGraph &)> &mutation) {
    commands.edit(graph, mutation);
    markDirty();
}
bool EditorSession::undo() {
    if (!commands.undo())
        return false;
    markDirty();
    customNode = 0;
    return true;
}
bool EditorSession::redo() {
    if (!commands.redo())
        return false;
    markDirty();
    customNode = 0;
    return true;
}
void EditorSession::markDirty() {
    dirty_ = true;
    ++revision_;
    changed_ = std::chrono::steady_clock::now();
}
std::string EditorSession::copySelection() const {
    NodeGraph fragment = graph;
    std::vector<NodeId> remove;
    for (const auto &[id, node] : fragment.nodes) {
        (void)node;
        if (std::find(canvas.selection.begin(), canvas.selection.end(), id) == canvas.selection.end())
            remove.push_back(id);
    }
    for (auto id : remove)
        fragment.remove(id);
    std::erase_if(fragment.groups, [&](const Group &group) {
        return std::find(canvas.selectedGroups.begin(), canvas.selectedGroups.end(), group.id) ==
               canvas.selectedGroups.end();
    });
    // Keep only the variables and subgraphs the copied nodes use; pasting duplicates everything kept.
    std::set<VariableId> usedVariables;
    std::set<std::string> usedSubgraphs;
    std::vector<const NodeGraph *> pending{&fragment};
    while (!pending.empty()) {
        const auto *current = pending.back();
        pending.pop_back();
        for (const auto &[id, node] : current->nodes) {
            (void)id;
            if (current == &fragment && node.variable)
                usedVariables.insert(node.variable);
            if (node.op == Op::Subgraph && fragment.subgraphs.contains(node.symbol) &&
                usedSubgraphs.insert(node.symbol).second && fragment.subgraphs.at(node.symbol))
                pending.push_back(fragment.subgraphs.at(node.symbol).get());
        }
    }
    std::erase_if(fragment.variables,
                  [&](const auto &entry) { return !usedVariables.contains(entry.first); });
    std::erase_if(fragment.subgraphs,
                  [&](const auto &entry) { return !usedSubgraphs.contains(entry.first); });
    return "CyNodalGraphShader\n" + serialize(fragment);
}
std::vector<NodeId> EditorSession::paste(std::string_view text) {
    constexpr std::string_view prefix = "CyNodalGraphShader\n";
    if (!text.starts_with(prefix))
        throw std::invalid_argument("Clipboard does not contain a typed shader graph");
    NodeGraph fragment;
    std::string error;
    if (!deserialize(text.substr(prefix.size()), fragment, error))
        throw std::invalid_argument(error);
    std::vector<NodeId> created;
    edit([&](NodeGraph &destination) {
        std::map<std::uint64_t, std::uint64_t> ids;
        auto allocate = [&](std::uint64_t old) { ids[old] = destination.allocateId(); };
        for (const auto &[id, n] : fragment.nodes) {
            allocate(id);
            for (const auto &pin : n.pins)
                allocate(pin.id);
        }
        for (const auto &[id, v] : fragment.variables) {
            (void)v;
            allocate(id);
        }
        for (const auto &link : fragment.links)
            allocate(link.id);
        for (const auto &group : fragment.groups)
            allocate(group.id);
        for (const auto &reroute : fragment.reroutes)
            allocate(reroute.id);
        auto mapped = [&](std::uint64_t old) {
            auto it = ids.find(old);
            return it == ids.end() ? std::uint64_t(0) : it->second;
        };
        std::map<std::string, std::string> subNames;
        for (const auto &[name, sub] : fragment.subgraphs) {
            auto fresh = name;
            while (destination.subgraphs.contains(fresh))
                fresh = name + "_" + std::to_string(destination.allocateId());
            subNames[name] = fresh;
            destination.subgraphs[fresh] = std::make_shared<NodeGraph>(*sub);
        }
        for (const auto &[id, variable] : fragment.variables) {
            auto v = variable;
            v.id = mapped(id);
            v.name += "_" + std::to_string(v.id);
            destination.variables[v.id] = v;
        }
        for (const auto &[id, node] : fragment.nodes) {
            auto n = node;
            n.id = mapped(id);
            n.x += 40;
            n.y += 40;
            for (auto &input : n.inputs)
                input = mapped(input);
            for (auto &pin : n.pins)
                pin.id = mapped(pin.id);
            n.variable = mapped(n.variable);
            n.next = mapped(n.next);
            for (auto &branch : n.branches)
                branch = mapped(branch);
            if (n.op == Op::Subgraph)
                n.symbol = subNames.at(n.symbol);
            destination.nodes[n.id] = n;
            created.push_back(n.id);
        }
        for (auto link : fragment.links) {
            link.id = mapped(link.id);
            link.from = mapped(link.from);
            link.to = mapped(link.to);
            destination.links.push_back(link);
        }
        for (auto group : fragment.groups) {
            group.id = mapped(group.id);
            group.x += 40;
            group.y += 40;
            destination.groups.push_back(group);
        }
        for (auto reroute : fragment.reroutes) {
            reroute.id = mapped(reroute.id);
            reroute.link = mapped(reroute.link);
            reroute.x += 40;
            reroute.y += 40;
            destination.reroutes.push_back(reroute);
        }
    });
    canvas.selection = created;
    return created;
}
bool EditorSession::update(bool force) {
    if (!dirty_ || (!force && std::chrono::steady_clock::now() - changed_ < compileDelay))
        return false;
    generated = generator.generate(graph, options);
    auto debugOptions = options;
    debugOptions.optimization.profile = OptimizationProfile::O0_Debug;
    auto debug = generator.generate(graph, debugOptions);
    generatedCode.setReadOnly(true);
    generatedCode.setText(generated.source);
    auto syntax =
        options.language == ShaderLanguage::Glsl ? cyui::CodeLanguage::glsl : cyui::CodeLanguage::hlsl;
    generatedCode.setLanguage(syntax);
    diff.setTexts(debug.source, generated.source, syntax);
    dirty_ = false;
    if (options.context)
        preview.kind = options.context->previewKind();
    return true;
}
cyui::ImageData SoftwarePreviewRenderer::render(const GeneratedShader &shader, const PreviewRequest &r) {
    if (r.width <= 0 || r.height <= 0 || r.width > 4096 || r.height > 4096)
        throw std::invalid_argument("Preview dimensions outside 1..4096");
    pixels_.resize(std::size_t(r.width) * std::size_t(r.height));
    std::map<ValueId, Value> values;
    auto parameters = r.parameters;
    if (!shader.preshader.outputs.empty()) {
        auto evaluated = shader.preshader.evaluate(parameters);
        parameters.insert(evaluated.begin(), evaluated.end());
    }
    // A deterministic software reference for pure numeric dataflow, useful before a GPU adapter exists.
    for (int y = 0; y < r.height; ++y)
        for (int x = 0; x < r.width; ++x) {
            values.clear();
            bool supported = shader.ir.mode == ExecutionMode::Dataflow;
            for (const auto &i : shader.ir.instructions)
                if (i.live) {
                    if (i.op == Op::Constant)
                        values[i.id] = i.literal;
                    else if (i.op == Op::Uniform && parameters.contains(i.symbol))
                        values[i.id] = parameters.at(i.symbol);
                    else if (i.op == Op::Input && i.type.rows == 2)
                        values[i.id] = Value{double(x) / r.width, double(y) / r.height};
                    else {
                        std::vector<Value> args;
                        for (auto a : i.args) {
                            auto it = values.find(a);
                            if (it == values.end()) {
                                supported = false;
                                break;
                            }
                            args.push_back(it->second);
                        }
                        if (!supported)
                            break;
                        auto result = evaluateOperation(i.op, i.type, args, i.symbol);
                        if (!result) {
                            supported = false;
                            break;
                        }
                        values[i.id] = *result;
                    }
                }
            Value color{0.25, 0.25, 0.25, 1.0};
            if (supported && !shader.ir.outputs.empty() && values.contains(shader.ir.outputs.begin()->second))
                color = values.at(shader.ir.outputs.begin()->second);
            else {
                double c = ((x / 16 + y / 16) % 2) ? 0.18 : 0.28;
                color = Value{c, c, c, 1};
            }
            auto channel = [](double v) {
                return static_cast<std::uint32_t>(std::clamp(v, 0.0, 1.0) * 255.0 + 0.5);
            };
            pixels_[std::size_t(y) * std::size_t(r.width) + std::size_t(x)] =
                channel(color.at(0)) | (channel(color.at(std::min<unsigned>(1, color.size - 1))) << 8) |
                (channel(color.at(std::min<unsigned>(2, color.size - 1))) << 16) | (255u << 24);
        }
    cyui::ImageData image;
    image.width = r.width;
    image.height = r.height;
    if (upload_)
        image.texture = upload_(pixels_, r.width, r.height);
    return image;
}
} // namespace CyNodalGraphShader::UI
