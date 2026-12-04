#include <CyNodalGraphShader/Generator/Ir.h>
#include <cmath>
#include <functional>
#include <set>

namespace CyNodalGraphShader {
std::size_t IrModule::liveInstructionCount() const {
    return static_cast<std::size_t>(
        std::count_if(instructions.begin(), instructions.end(), [](const auto &i) { return i.live; }));
}
std::optional<Value> evaluateOperation(Op op, PinType type, std::span<const Value> a,
                                       std::string_view symbol) {
    Value out;
    out.size = static_cast<std::uint8_t>(type.lanes());
    auto x = [&](std::size_t arg, std::size_t lane) { return a[arg].at(lane); };
    auto finish = [&]() -> std::optional<Value> {
        for (std::size_t i = 0; i < out.size; ++i) {
            if (!std::isfinite(out.data[i]))
                return std::nullopt;
            if (type.base == BaseType::Float || type.base == BaseType::Half)
                out.data[i] = static_cast<float>(out.data[i]);
            else if (type.base == BaseType::Int) {
                if (out.data[i] < INT32_MIN || out.data[i] > INT32_MAX)
                    return std::nullopt;
                out.data[i] = static_cast<std::int32_t>(out.data[i]);
            } else if (type.base == BaseType::UInt) {
                if (out.data[i] < 0 || out.data[i] > UINT32_MAX)
                    return std::nullopt;
                out.data[i] = static_cast<std::uint32_t>(out.data[i]);
            } else if (type.base == BaseType::Bool)
                out.data[i] = out.data[i] != 0 ? 1 : 0;
            if (!std::isfinite(out.data[i]))
                return std::nullopt;
        }
        return out;
    };
    if (op == Op::Construct) {
        std::size_t lane = 0;
        for (const auto &v : a)
            for (unsigned j = 0; j < v.size && lane < out.size; ++j)
                out.data[lane++] = v.data[j];
        if (lane != out.size)
            return std::nullopt;
        return finish();
    }
    if (op == Op::Swizzle) {
        if (a.size() != 1 || symbol.size() != out.size)
            return std::nullopt;
        for (std::size_t i = 0; i < symbol.size(); ++i) {
            auto p = std::string_view("xyzw").find(symbol[i]);
            if (p == std::string_view::npos || p >= a[0].size)
                return std::nullopt;
            out.data[i] = a[0].data[p];
        }
        return finish();
    }
    if (op == Op::Dot || op == Op::Length || op == Op::Normalize) {
        if (a.empty() || (op == Op::Dot && a.size() < 2))
            return std::nullopt;
        double sum = 0;
        for (unsigned i = 0; i < a[0].size; ++i) {
            double product = x(0, i) * x(op == Op::Dot ? 1u : 0u, i);
            sum = type.base == BaseType::Float ? double(float(float(sum) + float(product))) : sum + product;
        }
        if (op == Op::Dot)
            out.data[0] = sum;
        else if (op == Op::Length)
            out.data[0] = std::sqrt(sum);
        else {
            if (sum == 0)
                return std::nullopt;
            for (unsigned i = 0; i < out.size; ++i)
                out.data[i] = x(0, i) / std::sqrt(sum);
        }
        return finish();
    }
    if (op == Op::Cross) {
        if (a.size() != 2 || a[0].size != 3 || a[1].size != 3 || out.size != 3)
            return std::nullopt;
        for (unsigned i = 0; i < 3; ++i)
            out.data[i] = x(0, (i + 1) % 3) * x(1, (i + 2) % 3) - x(0, (i + 2) % 3) * x(1, (i + 1) % 3);
        return finish();
    }
    if (op == Op::MatrixMultiply) {
        if (a.size() != 2 || a[0].size != type.lanes() || a[1].size != type.lanes() || type.rows != type.cols)
            return std::nullopt;
        unsigned n = type.rows;
        for (unsigned r = 0; r < n; ++r)
            for (unsigned c = 0; c < n; ++c)
                for (unsigned k = 0; k < n; ++k)
                    out.data[r * n + c] += x(0, r * n + k) * x(1, k * n + c);
        return finish();
    }
    unsigned arity = 0;
    switch (op) {
    case Op::Negate:
    case Op::Sin:
    case Op::Cos:
    case Op::Tan:
    case Op::Abs:
    case Op::Floor:
    case Op::Ceil:
    case Op::Fract:
    case Op::Sqrt:
    case Op::Rsqrt:
    case Op::Exp:
    case Op::Log:
    case Op::Saturate:
    case Op::Not:
    case Op::Cast:
        arity = 1;
        break;
    case Op::Add:
    case Op::Subtract:
    case Op::Multiply:
    case Op::Divide:
    case Op::Pow:
    case Op::Min:
    case Op::Max:
    case Op::Less:
    case Op::Greater:
    case Op::Equal:
    case Op::And:
    case Op::Or:
    case Op::BitAnd:
    case Op::BitOr:
    case Op::BitXor:
    case Op::ShiftLeft:
        arity = 2;
        break;
    case Op::Clamp:
    case Op::Lerp:
    case Op::Select:
    case Op::Fma:
        arity = 3;
        break;
    default:
        return std::nullopt;
    }
    if (a.size() != arity)
        return std::nullopt;
    for (const auto &v : a)
        if (v.size != 1 && v.size != out.size)
            return std::nullopt;
    for (std::size_t i = 0; i < out.size; ++i) {
        double u = x(0, i), v = arity > 1 ? x(1, i) : 0, w = arity > 2 ? x(2, i) : 0, r = 0;
        switch (op) {
        case Op::Add:
            r = u + v;
            break;
        case Op::Subtract:
            r = u - v;
            break;
        case Op::Multiply:
            r = u * v;
            break;
        case Op::Divide:
            if (v == 0)
                return std::nullopt;
            r = u / v;
            break;
        case Op::Negate:
            r = -u;
            break;
        case Op::Sin:
            r = std::sin(u);
            break;
        case Op::Cos:
            r = std::cos(u);
            break;
        case Op::Tan:
            r = std::tan(u);
            break;
        case Op::Abs:
            r = std::abs(u);
            break;
        case Op::Floor:
            r = std::floor(u);
            break;
        case Op::Ceil:
            r = std::ceil(u);
            break;
        case Op::Fract:
            r = u - std::floor(u);
            break;
        case Op::Sqrt:
            r = std::sqrt(u);
            break;
        case Op::Rsqrt:
            r = 1 / std::sqrt(u);
            break;
        case Op::Exp:
            r = std::exp(u);
            break;
        case Op::Log:
            r = std::log(u);
            break;
        case Op::Pow:
            r = std::pow(u, v);
            break;
        case Op::Min:
            r = std::min(u, v);
            break;
        case Op::Max:
            r = std::max(u, v);
            break;
        case Op::Clamp:
            r = std::min(std::max(u, v), w);
            break;
        case Op::Saturate:
            r = std::clamp(u, 0.0, 1.0);
            break;
        case Op::Lerp:
            r = u + (v - u) * w;
            break;
        case Op::Fma:
            r = std::fma(u, v, w);
            break;
        case Op::Less:
            r = u < v;
            break;
        case Op::Greater:
            r = u > v;
            break;
        case Op::Equal:
            r = u == v;
            break;
        case Op::And:
            r = u != 0 && v != 0;
            break;
        case Op::Or:
            r = u != 0 || v != 0;
            break;
        case Op::Not:
            r = u == 0;
            break;
        case Op::Select:
            r = u != 0 ? v : w;
            break;
        case Op::Cast:
            r = u;
            break;
        case Op::BitAnd:
        case Op::BitOr:
        case Op::BitXor:
        case Op::ShiftLeft: {
            if (u < 0 || u > UINT32_MAX || v < 0 || v > UINT32_MAX)
                return std::nullopt;
            auto l = static_cast<std::uint32_t>(u), h = static_cast<std::uint32_t>(v);
            if (op == Op::BitAnd)
                r = l & h;
            else if (op == Op::BitOr)
                r = l | h;
            else if (op == Op::BitXor)
                r = l ^ h;
            else {
                if (h >= 32)
                    return std::nullopt;
                r = l << h;
            }
            break;
        }
        default:
            return std::nullopt;
        }
        out.data[i] = r;
    }
    return finish();
}
std::vector<Diagnostic> verifyIr(const IrModule &m) {
    std::vector<Diagnostic> errors;
    auto error = [&](std::string message, NodeId node) {
        errors.push_back({Severity::Error, "ir-dominance", std::move(message), node, 0});
    };
    std::function<void(const IrBlock &, std::set<ValueId>)> block = [&](const IrBlock &b,
                                                                        std::set<ValueId> defined) {
        auto use = [&](ValueId id, NodeId source) {
            if (!id || id > m.instructions.size() || !defined.contains(id))
                error("SSA value does not dominate its use", source);
        };
        for (const auto &s : b.statements) {
            if (s.kind == StatementKind::Value) {
                if (!s.value || s.value > m.instructions.size()) {
                    error("Invalid SSA definition", s.source);
                    continue;
                }
                const auto &i = m.at(s.value);
                for (auto arg : i.args)
                    use(arg, i.source);
                defined.insert(s.value);
            } else {
                if (s.value)
                    use(s.value, s.source);
                for (auto arg : s.args)
                    use(arg, s.source);
                for (const auto &r : s.regions)
                    block(r, defined);
            }
        }
    };
    block(m.body, {});
    return errors;
}
} // namespace CyNodalGraphShader
