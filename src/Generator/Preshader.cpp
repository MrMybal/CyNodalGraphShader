#include <CyNodalGraphShader/Generator/Optimizer.h>
#include <functional>
#include <set>

namespace CyNodalGraphShader {
namespace {
bool cpuSupported(Op op) {
    return (op >= Op::Add && op <= Op::Fma) && op != Op::Conversion;
}
// Some valid shapes (truncating Cast, splat Construct, matrix-vector products) have no CPU
// implementation. Probe the operation with in-domain operands (all ones) so that only shapes the
// evaluator supports are hoisted; otherwise evaluate() would throw for every parameter set.
bool cpuShapeSupported(const IrModule &m, const Instruction &i) {
    std::vector<Value> probe;
    for (auto a : i.args) {
        const auto &t = m.at(a).type;
        Value v;
        v.size = static_cast<std::uint8_t>(t.lanes());
        for (std::size_t k = 0; k < t.lanes(); ++k)
            v.data[k] = 1;
        probe.push_back(v);
    }
    return evaluateOperation(i.op, i.type, probe, i.symbol).has_value();
}
} // namespace
std::map<std::string, Value>
PreshaderProgram::evaluate(const std::map<std::string, Value> &parameters) const {
    std::map<ValueId, Value> values;
    for (const auto &i : instructions) {
        if (i.op == Op::Constant)
            values[i.id] = i.literal;
        else if (i.op == Op::Uniform) {
            auto it = parameters.find(i.symbol);
            if (it == parameters.end())
                throw std::invalid_argument("Missing preshader uniform: " + i.symbol);
            if (it->second.size != 1 && it->second.size != i.type.lanes())
                throw std::invalid_argument("Preshader parameter shape");
            std::array<Value, 1> arg{it->second};
            auto normalized = evaluateOperation(Op::Cast, i.type, arg);
            if (!normalized)
                throw std::runtime_error("Invalid preshader parameter: " + i.symbol);
            values[i.id] = *normalized;
        } else {
            std::vector<Value> args;
            for (auto a : i.args)
                args.push_back(values.at(a));
            auto result = evaluateOperation(i.op, i.type, args, i.symbol);
            if (!result)
                throw std::runtime_error("Undefined preshader operation: " + opName(i.op));
            values[i.id] = *result;
        }
    }
    std::map<std::string, Value> out;
    for (const auto &o : outputs)
        out[o.name] = values.at(o.value);
    return out;
}
PreshaderProgram extractPreshader(IrModule &m) {
    PreshaderProgram p;
    std::set<std::string> symbols;
    for (const auto &i : m.instructions)
        if (i.live)
            symbols.insert(i.symbol);
    unsigned nextName = 0;
    std::set<ValueId> candidates, boundary;
    // Restrict extraction to unconditional top-level definitions to preserve guarded domains.
    for (const auto &s : m.body.statements)
        if (s.kind == StatementKind::Value) {
            const auto &i = m.at(s.value);
            if (i.pure && i.type.numeric() && i.type.base != BaseType::Half &&
                i.frequency <= Frequency::Uniform &&
                (i.op == Op::Constant || i.op == Op::Uniform ||
                 (cpuSupported(i.op) && cpuShapeSupported(m, i))) &&
                std::all_of(i.args.begin(), i.args.end(), [&](ValueId a) { return candidates.contains(a); }))
                candidates.insert(i.id);
        }
    for (const auto &i : m.instructions)
        if (i.live && !candidates.contains(i.id))
            for (auto a : i.args)
                boundary.insert(a);
    std::function<void(const IrBlock &)> scan = [&](const IrBlock &b) {
        for (const auto &s : b.statements) {
            if (s.kind != StatementKind::Value) {
                if (s.value)
                    boundary.insert(s.value);
                for (auto a : s.args)
                    boundary.insert(a);
            }
            for (const auto &r : s.regions)
                scan(r);
        }
    };
    scan(m.body);
    std::set<ValueId> used;
    std::function<void(ValueId)> mark = [&](ValueId id) {
        if (!used.insert(id).second)
            return;
        for (auto a : m.at(id).args)
            mark(a);
    };
    for (auto id : boundary)
        if (candidates.contains(id) && m.at(id).frequency == Frequency::Uniform &&
            m.at(id).op != Op::Uniform && m.at(id).op != Op::Constant) {
            const auto &i = m.at(id);
            std::string name;
            do {
                name = "Preshader" + std::to_string(nextName++);
            } while (symbols.contains(name));
            symbols.insert(name);
            p.outputs.push_back({name, id, i.type});
            mark(id);
        }
    for (const auto &i : m.instructions)
        if (used.contains(i.id))
            p.instructions.push_back({i.id, i.op, i.type, i.args, i.literal, i.symbol});
    for (const auto &o : p.outputs) {
        auto &i = m.at(o.value);
        i.op = Op::Uniform;
        i.args.clear();
        i.symbol = o.name;
        i.frequency = Frequency::Uniform;
    }
    return p;
}
} // namespace CyNodalGraphShader
