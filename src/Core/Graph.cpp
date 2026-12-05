#include <CyNodalGraphShader/NodeRegistry.h>
#include <functional>
#include <set>
#include <tuple>
#include <unordered_set>

namespace CyNodalGraphShader {
bool isPure(Op op) noexcept {
    return op <= Op::Subgraph || op >= Op::LwcSubtract;
}
std::string opName(Op op) {
    static constexpr const char *names[] = {"Constant",  "Input",       "Uniform",      "Add",
                                            "Subtract",  "Multiply",    "Divide",       "Negate",
                                            "Sin",       "Cos",         "Tan",          "Abs",
                                            "Floor",     "Ceil",        "Fract",        "Sqrt",
                                            "Rsqrt",     "Exp",         "Log",          "Pow",
                                            "Min",       "Max",         "Clamp",        "Saturate",
                                            "Lerp",      "Dot",         "Cross",        "Length",
                                            "Normalize", "Less",        "Greater",      "Equal",
                                            "And",       "Or",          "Not",          "BitAnd",
                                            "BitOr",     "BitXor",      "ShiftLeft",    "Select",
                                            "Swizzle",   "Cast",        "Construct",    "MatrixMultiply",
                                            "Fma",       "Sample",      "SampleLevel",  "SampleGrad",
                                            "Ddx",       "Ddy",         "CustomCode",   "LibraryCall",
                                            "Subgraph",  "GetVar",      "DeclareVar",   "SetVar",
                                            "Sequence",  "If",          "Switch",       "ForLoop",
                                            "WhileLoop", "Break",       "Continue",     "Return",
                                            "Discard",   "Barrier",     "ImageStore",   "AtomicAdd",
                                            "Output",    "LwcSubtract", "LwcAddOffset", "LwcToRelative",
                                            "Conversion"};
    auto i = static_cast<std::size_t>(op);
    return i < std::size(names) ? names[i] : "Invalid";
}
bool hasErrors(const std::vector<Diagnostic> &diagnostics) {
    return std::any_of(diagnostics.begin(), diagnostics.end(),
                       [](const auto &d) { return d.severity == Severity::Error; });
}
bool validIdentifier(const std::string &s) {
    auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
    if (s.empty() || !letter(s.front()) || s.starts_with("gl_") || s.starts_with("cy_"))
        return false;
    return std::all_of(s.begin(), s.end(), [&](char c) { return letter(c) || (c >= '0' && c <= '9'); });
}
NodeGraph::NodeGraph(const NodeGraph &b)
    : name(b.name), mode(b.mode), entry(b.entry), nodes(b.nodes), links(b.links), groups(b.groups),
      reroutes(b.reroutes), variables(b.variables), outputs(b.outputs), nextId_(b.nextId_) {
    for (const auto &[key, graph] : b.subgraphs)
        subgraphs[key] = graph ? std::make_shared<NodeGraph>(*graph) : nullptr;
}
NodeGraph &NodeGraph::operator=(const NodeGraph &b) {
    if (this != &b) {
        NodeGraph copy(b);
        *this = std::move(copy);
    }
    return *this;
}
NodeId NodeGraph::add(Op op, PinType type, std::vector<NodeId> args) {
    if (!type.valid())
        throw std::invalid_argument("Invalid pin shape");
    Node n;
    n.id = allocateId();
    n.op = op;
    n.type = type;
    n.definition = opName(op);
    n.inputs.resize(args.size());
    n.pins.push_back({allocateId(), "Result", type, true});
    for (std::size_t i = 0; i < args.size(); ++i) {
        PinType t = args[i] ? at(args[i]).type : type;
        n.inputTypes.push_back(t);
        n.pins.push_back({allocateId(), "a" + std::to_string(i), t, false});
    }
    const auto id = n.id;
    nodes.emplace(id, std::move(n));
    for (std::size_t i = 0; i < args.size(); ++i)
        if (args[i]) {
            std::string error;
            if (!connect(args[i], id, i, error))
                throw std::invalid_argument(error);
        }
    return id;
}
NodeId NodeGraph::constant(Value v, PinType t) {
    auto id = add(Op::Constant, t);
    at(id).literal = v;
    at(id).frequency = Frequency::Const;
    return id;
}
NodeId NodeGraph::input(std::string name_, PinType t, Frequency f) {
    auto id = add(Op::Input, t);
    at(id).symbol = std::move(name_);
    at(id).frequency = f;
    return id;
}
NodeId NodeGraph::uniform(std::string name_, PinType t) {
    auto id = add(Op::Uniform, t);
    at(id).symbol = std::move(name_);
    at(id).frequency = Frequency::Uniform;
    return id;
}
VariableId NodeGraph::addVariable(std::string name_, PinType t, Value initial) {
    auto id = allocateId();
    variables.emplace(id, Variable{id, std::move(name_), t, initial});
    return id;
}
bool NodeGraph::connect(NodeId source, NodeId target, std::size_t index, std::string &error,
                        const Compatibility &compatible) {
    if (!nodes.contains(source) || !nodes.contains(target) || index >= at(target).inputs.size()) {
        error = "Unknown node or input";
        return false;
    }
    const auto &from = at(source);
    auto &to = at(target);
    const auto wanted = to.inputTypes.at(index);
    bool numeric =
        from.type.numeric() && wanted.numeric() && from.type.cols == wanted.cols &&
        (from.type.cols == 1 ? (from.type.rows == 1 || from.type.rows >= wanted.rows)
                             : from.type.rows == wanted.rows) &&
        (from.type.semantic == wanted.semantic ||
         (wanted.semantic == SemanticTag::None && from.type.semantic != SemanticTag::WorldPositionLWC));
    if (from.type != wanted && !(compatible ? compatible(from.type, wanted) : numeric)) {
        error = "Incompatible pin types";
        return false;
    }
    std::unordered_set<NodeId> visited;
    std::function<bool(NodeId)> reaches = [&](NodeId id) {
        if (id == target)
            return true;
        if (!visited.insert(id).second)
            return false;
        for (auto arg : at(id).inputs)
            if (arg && reaches(arg))
                return true;
        return false;
    };
    if (reaches(source)) {
        error = "Data dependency cycle";
        return false;
    }
    auto pin = to.pins.at(index + 1).id;
    for (const auto &link : links)
        if (link.to == pin)
            std::erase_if(reroutes, [&](const Reroute &r) { return r.link == link.id; });
    std::erase_if(links, [&](const Link &link) { return link.to == pin; });
    links.push_back({allocateId(), from.pins.front().id, pin});
    to.inputs[index] = source;
    error.clear();
    return true;
}
bool NodeGraph::connectPins(PinId from, PinId to, std::string &error, const Compatibility &compatible) {
    NodeId a = 0, b = 0;
    std::size_t index = 0;
    for (const auto &[id, n] : nodes)
        for (std::size_t i = 0; i < n.pins.size(); ++i) {
            if (n.pins[i].id == from && n.pins[i].output)
                a = id;
            if (n.pins[i].id == to && !n.pins[i].output) {
                b = id;
                index = i - 1;
            }
        }
    if (!a || !b) {
        error = "Connect an output pin to an input pin";
        return false;
    }
    return connect(a, b, index, error, compatible);
}
void NodeGraph::disconnect(std::uint64_t id) {
    for (const auto &link : links)
        if (link.id == id)
            for (auto &[nodeId, n] : nodes) {
                (void)nodeId;
                for (std::size_t i = 1; i < n.pins.size(); ++i)
                    if (n.pins[i].id == link.to)
                        n.inputs[i - 1] = 0;
            }
    std::erase_if(links, [&](const Link &l) { return l.id == id; });
    std::erase_if(reroutes, [&](const Reroute &r) { return r.link == id; });
}
void NodeGraph::remove(NodeId id) {
    if (!nodes.contains(id))
        return;
    std::vector<std::uint64_t> dead;
    for (const auto &link : links)
        for (const auto &pin : at(id).pins)
            if (link.from == pin.id || link.to == pin.id)
                dead.push_back(link.id);
    for (auto link : dead)
        disconnect(link);
    nodes.erase(id);
    std::erase_if(outputs, [&](const auto &p) { return p.second == id; });
    if (entry == id)
        entry = 0;
    for (auto &[key, n] : nodes) {
        (void)key;
        if (n.next == id)
            n.next = 0;
        for (auto &input : n.inputs)
            if (input == id)
                input = 0;
        for (auto &b : n.branches)
            if (b == id)
                b = 0;
    }
}
std::vector<NodeDef> NodeRegistry::palette(const GraphConstraintProfile &p) const {
    std::vector<NodeDef> result;
    for (const auto &[id, def] : defs_)
        if (!(p.allowedExecutionModes == AllowedExecutionModes::DataflowOnly && !isPure(def.op)) &&
            !p.forbiddenNodeIds.contains(id) &&
            (p.allowedNodeCategories.empty() || p.allowedNodeCategories.contains(def.category)) &&
            (p.allowCustomCodeNodes || def.op != Op::CustomCode))
            result.push_back(def);
    return result;
}
NodeId NodeRegistry::instantiate(NodeGraph &g, const std::string &name) const {
    const auto *def = find(name);
    if (!def)
        throw std::invalid_argument("Unknown node definition: " + name);
    auto id = g.add(def->op, def->output, std::vector<NodeId>(def->inputs.size(), 0));
    auto &n = g.at(id);
    n.definition = def->id;
    n.category = def->category;
    n.inputTypes = def->inputs;
    for (std::size_t i = 0; i < def->inputs.size(); ++i)
        n.pins[i + 1].type = def->inputs[i];
    if (def->op == Op::LibraryCall)
        n.symbol = def->id;
    if (def->op == Op::Swizzle)
        n.symbol = "xyz";
    if (def->op == Op::If)
        n.branches.resize(2);
    if (def->op == Op::ForLoop || def->op == Op::WhileLoop || def->op == Op::Switch)
        n.branches.resize(1);
    if (def->id == "ColorSrgbToLinear")
        n.symbol = "srgb_to_linear";
    if (def->id == "NoiseHash") {
        n.custom.variants[ShaderLanguage::Slang] =
            "return frac(sin(dot(a0, float2(12.9898, 78.233))) * 43758.5453);";
        n.custom.variants[ShaderLanguage::Hlsl] = n.custom.variants[ShaderLanguage::Slang];
        n.custom.variants[ShaderLanguage::Glsl] =
            "return fract(sin(dot(a0, vec2(12.9898, 78.233))) * 43758.5453);";
    }
    return id;
}
void ShaderLibraryRegistry::add(ShaderFunction f) {
    if (!validIdentifier(f.name))
        throw std::invalid_argument("Invalid shader function name");
    if (!functions_.emplace(f.id, std::move(f)).second)
        throw std::invalid_argument("Duplicate library function");
}
const ShaderFunction *ShaderLibraryRegistry::find(const std::string &id) const {
    auto it = functions_.find(id);
    return it == functions_.end() ? nullptr : &it->second;
}
void ShaderLibraryRegistry::expose(NodeRegistry &r) const {
    for (const auto &[id, f] : functions_)
        r.add({id, f.name, f.category, Op::LibraryCall, f.result, f.parameters});
}
std::vector<Diagnostic> validateGraph(const NodeGraph &g, const GraphConstraintProfile &p,
                                      ShaderLanguage language, ShaderStage stage) {
    std::vector<Diagnostic> d;
    auto error = [&](std::string code, std::string message, NodeId id = 0) {
        d.push_back({Severity::Error, std::move(code), std::move(message), id, 0});
    };
    if ((g.mode == ExecutionMode::Dataflow &&
         p.allowedExecutionModes == AllowedExecutionModes::ImperativeOnly) ||
        (g.mode == ExecutionMode::Imperative &&
         p.allowedExecutionModes == AllowedExecutionModes::DataflowOnly))
        error("mode", "Execution mode is forbidden by context");
    if (!p.allowedTargetLanguages.contains(language))
        error("language", "Target language is forbidden");
    std::unordered_set<NodeId> reachable;
    std::function<void(NodeId)> reach = [&](NodeId id) {
        if (!id || !g.nodes.contains(id) || !reachable.insert(id).second)
            return;
        const auto &n = g.at(id);
        for (auto a : n.inputs)
            reach(a);
        if (g.mode == ExecutionMode::Imperative) {
            reach(n.next);
            for (auto b : n.branches)
                reach(b);
        }
    };
    for (const auto &[name, id] : g.outputs) {
        (void)name;
        reach(id);
    }
    if (g.mode == ExecutionMode::Imperative)
        reach(g.entry);
    std::map<std::string, std::pair<PinType, NodeId>> outputTypes;
    for (const auto &[name, id] : g.outputs)
        if (g.nodes.contains(id))
            outputTypes[name] = {g.at(id).type, id};
    for (auto id : reachable) {
        const auto &node = g.at(id);
        if (node.op == Op::Output && !node.inputs.empty() && g.nodes.contains(node.inputs[0]))
            outputTypes[node.symbol] = {g.at(node.inputs[0]).type, id};
    }
    for (const auto &[name, type] : p.requiredOutputs) {
        auto it = outputTypes.find(name);
        if (it == outputTypes.end())
            error("output", "Missing required output: " + name);
        else if (it->second.first != type)
            error("output-type", "Output type mismatch: " + name, it->second.second);
    }
    std::uint32_t samples = 0;
    for (const auto &[id, n] : g.nodes) {
        if (!reachable.contains(id))
            continue;
        if (!n.type.valid())
            error("type", "Invalid pin dimensions", id);
        if (n.op == Op::Constant && n.literal.size != 1 && n.literal.size != n.type.lanes())
            error("literal-shape", "Constant shape differs from its pin type", id);
        if (n.inputTypes.size() != n.inputs.size())
            error("input-shape", "Input type list differs from dependency list", id);
        if ((n.op == Op::If || n.op == Op::WhileLoop) &&
            (!n.inputs.empty() && g.nodes.contains(n.inputs[0])) &&
            (g.at(n.inputs[0]).type.base != BaseType::Bool || g.at(n.inputs[0]).type.lanes() != 1))
            error("condition-type", "Control condition must be scalar bool", id);
        if (n.op == Op::If && n.branches.size() != 2)
            error("if-region", "If requires then and else regions (zero means empty)", id);
        if ((n.op == Op::ForLoop || n.op == Op::WhileLoop) && n.branches.size() != 1)
            error("loop-region", "Loop requires one body region", id);
        if (n.op == Op::Switch && n.branches.size() != n.caseLabels.size() + 1)
            error("switch-region", "Switch requires cases and a default region", id);
        if (p.forbiddenNodeIds.contains(n.definition) ||
            (!p.allowedNodeCategories.empty() && !p.allowedNodeCategories.contains(n.category)))
            error("node-forbidden", "Forbidden node: " + n.definition, id);
        if (n.type.base == BaseType::Double && !p.allowFp64)
            error("fp64", "FP64 is forbidden", id);
        if (n.type.semantic == SemanticTag::WorldPositionLWC && n.type.base != BaseType::Custom &&
            n.type.base != BaseType::Struct && n.type.base != BaseType::Double)
            error("lwc", "WorldPositionLWC requires a high precision representation", id);
        if (p.requireLwcForWorldPosition && n.symbol == "WorldPosition" &&
            n.type.semantic != SemanticTag::WorldPositionLWC)
            error("lwc", "World position requires LWC", id);
        if ((n.op == Op::Input || n.op == Op::Uniform) && !validIdentifier(n.symbol))
            error("identifier", "Invalid shader identifier: " + n.symbol, id);
        if (n.op == Op::Input && !p.availableInputs.empty()) {
            auto it = p.availableInputs.find(n.symbol);
            if (it == p.availableInputs.end() || it->second != n.type)
                error("input", "Unavailable context input: " + n.symbol, id);
        }
        if (n.op == Op::CustomCode) {
            if (!p.allowCustomCodeNodes)
                error("custom-code", "Custom code is forbidden", id);
            for (const auto &[lang, text] : n.custom.variants) {
                (void)text;
                if (!p.allowedCustomCodeLanguages.contains(lang))
                    error("custom-language", "Custom code language is forbidden", id);
            }
        }
        if (n.op == Op::Sample || n.op == Op::SampleLevel || n.op == Op::SampleGrad)
            ++samples;
        if (g.mode == ExecutionMode::Dataflow &&
            ((!isPure(n.op) && n.op != Op::Output) || (n.op == Op::CustomCode && !n.custom.pure)))
            error("dataflow-effects", "Dataflow cannot contain execution or mutable variable nodes", id);
        if (stage == ShaderStage::Compute && n.op == Op::Discard)
            error("discard-stage", "Discard is invalid in compute", id);
        if (stage != ShaderStage::Compute &&
            (n.op == Op::Barrier || n.op == Op::ImageStore || n.op == Op::AtomicAdd))
            error("compute-stage", "Compute effect in a non-compute context", id);
        if ((n.op == Op::ForLoop || n.op == Op::WhileLoop) &&
            (!n.maxIterations || n.maxIterations > p.maxLoopIterations))
            error("loop-bound", "Loop exceeds iteration limit", id);
        if (p.requireStaticLoopBounds &&
            (n.op == Op::WhileLoop ||
             (n.op == Op::ForLoop && (n.inputs.size() < 3 || !g.nodes.contains(n.inputs[1]) ||
                                      g.at(n.inputs[1]).op != Op::Constant))))
            error("loop-static", "Static loop bounds required", id);
        for (auto input : n.inputs)
            if (!input || !g.nodes.contains(input))
                error("dangling-input", "Missing node input", id);
        if (n.next && !g.nodes.contains(n.next))
            error("dangling-exec", "Missing execution successor", id);
        for (auto b : n.branches)
            if (b && !g.nodes.contains(b))
                error("dangling-region", "Missing execution region", id);
        if ((n.op == Op::SetVar || n.op == Op::GetVar || n.op == Op::DeclareVar) &&
            !g.variables.contains(n.variable))
            error("variable", "Unknown local variable", id);
    }
    if (samples > p.maxTextureSamples)
        error("texture-budget", "Texture sample budget exceeded");
    for (const auto &[name, root] : g.outputs) {
        if (!validIdentifier(name))
            error("identifier", "Invalid output identifier: " + name);
        if (!g.nodes.contains(root))
            error("output", "Dangling graph output", root);
    }
    for (const auto &[id, v] : g.variables)
        if (!validIdentifier(v.name) || !v.type.valid())
            error("variable", "Invalid local variable", id);
    // Both dependency and Exec cycles are rejected. Loops are represented by regions, never back edges.
    std::map<NodeId, int> marks;
    std::function<void(NodeId)> visit = [&](NodeId id) {
        if (!id || !g.nodes.contains(id))
            return;
        if (marks[id] == 1) {
            error("cycle", "Cyclic data dependency", id);
            return;
        }
        if (marks[id] == 2)
            return;
        marks[id] = 1;
        for (auto a : g.at(id).inputs)
            visit(a);
        marks[id] = 2;
    };
    for (const auto &[id, n] : g.nodes) {
        (void)n;
        if (reachable.contains(id))
            visit(id);
    }
    std::unordered_set<NodeId> active;
    // A region may be reached through many paths (e.g. chains of If joining on one node): a completed
    // (node, depth, switch) state yields the same diagnostics again, so it is visited only once.
    std::set<std::tuple<NodeId, std::uint32_t, bool>> done;
    std::function<void(NodeId, std::uint32_t, bool)> exec = [&](NodeId id, std::uint32_t depth,
                                                                bool inSwitch) {
        if (!id || !g.nodes.contains(id) || done.contains({id, depth, inSwitch}))
            return;
        if (!active.insert(id).second) {
            error("exec-cycle", "Execution cycle: use a structured loop", id);
            return;
        }
        const auto &n = g.at(id);
        bool loop = n.op == Op::ForLoop || n.op == Op::WhileLoop;
        if (depth + (loop ? 1u : 0u) > p.maxLoopDepth)
            error("loop-depth", "Loop nesting limit exceeded", id);
        if ((n.op == Op::Break && depth == 0 && !inSwitch) || (n.op == Op::Continue && depth == 0))
            error("loop-control", "Break/Continue outside applicable region", id);
        for (auto b : n.branches)
            exec(b, depth + (loop ? 1u : 0u), inSwitch || n.op == Op::Switch);
        exec(n.next, depth, inSwitch);
        active.erase(id);
        done.insert({id, depth, inSwitch});
    };
    exec(g.entry, 0, false);
    return d;
}
} // namespace CyNodalGraphShader
