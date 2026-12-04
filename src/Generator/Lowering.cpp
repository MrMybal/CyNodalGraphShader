#include <CyNodalGraphShader/Generator/Generator.h>
#include <functional>
#include <unordered_map>

namespace CyNodalGraphShader {
namespace {
class Lowerer {
    IrModule module;
    const TypeConversionRegistry &conversions;
    std::vector<Diagnostic> &diagnostics;
    std::vector<const NodeGraph *> subgraphStack;
    ValueId value(const NodeGraph &g, NodeId id, IrBlock &block, std::unordered_map<NodeId, ValueId> &cache,
                  const std::map<std::string, ValueId> &parameters = {}) {
        if (cache.contains(id))
            return cache.at(id);
        const auto &n = g.at(id);
        if (n.op == Op::Output && g.mode == ExecutionMode::Dataflow) {
            auto result = value(g, n.inputs.at(0), block, cache, parameters);
            cache[id] = result;
            return result;
        }
        if (n.op == Op::Input && parameters.contains(n.symbol))
            return parameters.at(n.symbol);
        Instruction i;
        i.op = n.op;
        i.type = n.type;
        i.literal = n.literal;
        i.symbol = n.symbol;
        i.frequency = n.frequency;
        i.source = id;
        i.variable = n.variable;
        i.custom = n.custom;
        i.pure = isPure(n.op) && (n.op != Op::CustomCode || n.custom.pure);
        if (i.op == Op::Constant && i.type.numeric()) {
            std::array<Value, 1> literal{i.literal};
            auto normalized = evaluateOperation(Op::Cast, i.type, literal);
            if (!normalized)
                throw std::runtime_error("Constant cannot be represented in its declared type");
            i.literal = *normalized;
        }
        for (std::size_t index = 0; index < n.inputs.size(); ++index) {
            auto arg = value(g, n.inputs[index], block, cache, parameters);
            auto from = module.at(arg).type;
            auto to = index < n.inputTypes.size() ? n.inputTypes[index] : from;
            if (from != to) {
                auto path = conversions.find(from, to);
                if (!path)
                    diagnostics.push_back(
                        {Severity::Error, "conversion", "No conversion rule for connected pin", id, 0});
                else
                    for (const auto &step : *path) {
                        Instruction c;
                        c.op = step.operation == "cast" ? Op::Cast : Op::Conversion;
                        c.type = step.destination;
                        c.args = {arg};
                        c.symbol = step.operation;
                        c.source = id;
                        arg = module.add(std::move(c));
                        IrStatement s;
                        s.value = arg;
                        block.statements.push_back(std::move(s));
                    }
            }
            i.args.push_back(arg);
        }
        if (n.op == Op::Subgraph) {
            auto it = g.subgraphs.find(n.symbol);
            if (it == g.subgraphs.end() || !it->second ||
                std::find(subgraphStack.begin(), subgraphStack.end(), it->second.get()) !=
                    subgraphStack.end() ||
                subgraphStack.size() >= 32)
                throw std::runtime_error("Missing or recursive subgraph");
            const auto &sub = *it->second;
            if (sub.mode != ExecutionMode::Dataflow || sub.outputs.size() != 1)
                throw std::runtime_error("Subgraph must have one dataflow result");
            std::map<std::string, ValueId> params;
            std::size_t index = 0;
            for (const auto &[key, sn] : sub.nodes) {
                (void)key;
                if (sn.op == Op::Input) {
                    if (index >= i.args.size())
                        throw std::runtime_error("Subgraph argument count");
                    params[sn.symbol] = i.args[index++];
                }
            }
            if (index != i.args.size())
                throw std::runtime_error("Subgraph argument count");
            subgraphStack.push_back(&sub);
            std::unordered_map<NodeId, ValueId> subcache;
            auto result = value(sub, sub.outputs.begin()->second, block, subcache, params);
            subgraphStack.pop_back();
            cache[id] = result;
            return result;
        }
        if (!i.pure && n.op != Op::GetVar && n.op != Op::CustomCode)
            throw std::runtime_error("Execution node used as a value");
        auto result = module.add(std::move(i));
        IrStatement statement;
        statement.value = result;
        statement.source = id;
        block.statements.push_back(std::move(statement));
        cache[id] = result;
        return result;
    }
    void exec(const NodeGraph &g, NodeId id, IrBlock &block) {
        while (id) {
            const auto &n = g.at(id);
            std::unordered_map<NodeId, ValueId> cache;
            IrStatement s;
            s.variable = n.variable;
            s.symbol = n.symbol;
            s.source = id;
            s.maxIterations = n.maxIterations;
            s.unroll = n.unroll;
            s.labels = n.caseLabels;
            if (n.op == Op::Sequence) {
                for (auto b : n.branches)
                    exec(g, b, block);
                id = n.next;
                continue;
            }
            if (n.op == Op::WhileLoop) {
                s.kind = StatementKind::WhileLoop;
                s.regions.resize(2);
                auto cond = value(g, n.inputs.at(0), s.regions[0], cache);
                IrStatement condition;
                condition.kind = StatementKind::Output;
                condition.value = cond;
                condition.symbol = "cy_loop_condition";
                s.regions[0].statements.push_back(condition);
                exec(g, n.branches.at(0), s.regions[1]);
            } else {
                for (auto a : n.inputs)
                    s.args.push_back(value(g, a, block, cache));
                switch (n.op) {
                case Op::SetVar:
                case Op::DeclareVar:
                    s.kind = StatementKind::SetVar;
                    if (s.args.empty()) {
                        id = n.next;
                        continue;
                    }
                    s.value = s.args[0];
                    s.args.clear();
                    break;
                case Op::If:
                    s.kind = StatementKind::If;
                    s.value = s.args.at(0);
                    s.args.clear();
                    s.regions.resize(2);
                    for (std::size_t b = 0; b < std::min<std::size_t>(2, n.branches.size()); ++b)
                        exec(g, n.branches[b], s.regions[b]);
                    break;
                case Op::Switch:
                    s.kind = StatementKind::Switch;
                    s.value = s.args.at(0);
                    s.args.clear();
                    if (n.branches.size() != n.caseLabels.size() + 1)
                        throw std::runtime_error("Switch requires a default region");
                    s.regions.resize(n.branches.size());
                    for (std::size_t b = 0; b < n.branches.size(); ++b)
                        exec(g, n.branches[b], s.regions[b]);
                    break;
                case Op::ForLoop:
                    s.kind = StatementKind::ForLoop;
                    if (s.args.size() != 3 || !module.variables.contains(s.variable))
                        throw std::runtime_error("ForLoop requires start/end/step and an induction variable");
                    s.regions.resize(1);
                    exec(g, n.branches.at(0), s.regions[0]);
                    break;
                case Op::Break:
                    s.kind = StatementKind::Break;
                    break;
                case Op::Continue:
                    s.kind = StatementKind::Continue;
                    break;
                case Op::Return:
                    s.kind = StatementKind::Return;
                    break;
                case Op::Discard:
                    s.kind = StatementKind::Discard;
                    break;
                case Op::Barrier:
                    s.kind = StatementKind::Barrier;
                    break;
                case Op::ImageStore:
                    s.kind = StatementKind::ImageStore;
                    break;
                case Op::AtomicAdd:
                    s.kind = StatementKind::AtomicAdd;
                    break;
                case Op::Output:
                    s.kind = StatementKind::Output;
                    s.value = s.args.at(0);
                    s.args.clear();
                    if (!validIdentifier(s.symbol))
                        throw std::runtime_error("Output requires a valid field name");
                    module.outputTypes[s.symbol] = module.at(s.value).type;
                    break;
                case Op::CustomCode: {
                    auto v = value(g, id, block, cache);
                    module.at(v).pure = false;
                    id = n.next;
                    continue;
                }
                default:
                    throw std::runtime_error("Invalid node on execution chain: " + opName(n.op));
                }
            }
            block.statements.push_back(std::move(s));
            if (n.op == Op::Return || n.op == Op::Break || n.op == Op::Continue || n.op == Op::Discard)
                break;
            id = n.next;
        }
    }

  public:
    Lowerer(const TypeConversionRegistry &c, std::vector<Diagnostic> &d) : conversions(c), diagnostics(d) {}
    IrModule run(const NodeGraph &g) {
        module.mode = g.mode;
        module.variables = g.variables;
        subgraphStack.push_back(&g);
        if (g.mode == ExecutionMode::Imperative)
            exec(g, g.entry, module.body);
        std::unordered_map<NodeId, ValueId> cache;
        for (const auto &[name, root] : g.outputs) {
            auto id = value(g, root, module.body, cache);
            module.outputs[name] = id;
            module.outputTypes[name] = module.at(id).type;
            IrStatement s;
            s.kind = StatementKind::Output;
            s.value = id;
            s.symbol = name;
            module.body.statements.push_back(s);
        }
        if (module.outputTypes.empty()) {
            module.outputTypes["OutColor"] = Float(4);
        }
        return std::move(module);
    }
};
} // namespace
IrModule lowerGraph(const NodeGraph &g, const TypeConversionRegistry &c, std::vector<Diagnostic> &d) {
    return Lowerer(c, d).run(g);
}
} // namespace CyNodalGraphShader
