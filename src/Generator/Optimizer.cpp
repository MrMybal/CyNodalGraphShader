#include <CyNodalGraphShader/Generator/Optimizer.h>
#include <functional>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace CyNodalGraphShader {
namespace {
void remap(IrModule &m, const std::vector<ValueId> &replacements) {
    auto replace = [&](ValueId &id) {
        while (id && replacements[id] && replacements[id] != id)
            id = replacements[id];
    };
    for (auto &i : m.instructions)
        for (auto &arg : i.args)
            replace(arg);
    for (auto &[name, id] : m.outputs) {
        (void)name;
        replace(id);
    }
    std::function<void(IrBlock &)> walk = [&](IrBlock &b) {
        for (auto &s : b.statements) {
            if (s.kind != StatementKind::Value)
                replace(s.value);
            for (auto &arg : s.args)
                replace(arg);
            for (auto &r : s.regions)
                walk(r);
        }
        std::erase_if(b.statements, [&](const IrStatement &s) {
            return s.kind == StatementKind::Value && replacements[s.value] &&
                   replacements[s.value] != s.value;
        });
    };
    walk(m.body);
}
std::string key(const Instruction &i) {
    std::ostringstream s;
    s.precision(17);
    s << int(i.op) << ':' << int(i.type.base) << ':' << int(i.type.rows) << ':' << int(i.type.cols) << ':'
      << int(i.type.semantic) << ':' << i.type.customTypeId << ':' << i.symbol;
    for (auto arg : i.args)
        s << ',' << arg;
    if (i.op == Op::Constant) {
        s << ':' << int(i.literal.size);
        for (unsigned j = 0; j < i.literal.size; ++j)
            s << ',' << i.literal.data[j];
    }
    if (i.op == Op::CustomCode)
        for (const auto &[lang, code] : i.custom.variants)
            s << ':' << int(lang) << ':' << code;
    return s.str();
}
bool simplify(IrModule &m, const OptimizationOptions &options, OptimizationStats &stats) {
    bool changed = false;
    std::vector<ValueId> replacements(m.instructions.size() + 1);
    for (auto &i : m.instructions) {
        if (!i.live || !i.pure || i.op == Op::Constant || i.args.empty())
            continue;
        bool all = true;
        std::vector<Value> values;
        for (auto arg : i.args) {
            if (m.at(arg).op != Op::Constant) {
                all = false;
                break;
            }
            values.push_back(m.at(arg).literal);
        }
        if (all)
            if (auto v = evaluateOperation(i.op, i.type, values, i.symbol)) {
                i.op = Op::Constant;
                i.literal = *v;
                i.args.clear();
                i.symbol.clear();
                i.frequency = Frequency::Const;
                ++stats.folded;
                changed = true;
                continue;
            }
        auto scalar = [&](ValueId id, double v) {
            const auto &c = m.at(id);
            if (c.op != Op::Constant)
                return false;
            for (unsigned j = 0; j < c.literal.size; ++j)
                if (c.literal.data[j] != v)
                    return false;
            return true;
        };
        ValueId replacement = 0;
        if (i.op == Op::Cast && m.at(i.args[0]).type == i.type)
            replacement = i.args[0];
        if (i.op == Op::Saturate && m.at(i.args[0]).op == Op::Saturate)
            replacement = i.args[0];
        if (i.op == Op::Multiply && i.args.size() == 2) {
            if (scalar(i.args[1], 1))
                replacement = i.args[0];
            else if (scalar(i.args[0], 1))
                replacement = i.args[1];
            else if (options.allowUnsafeAlgebra && scalar(i.args[1], 0))
                replacement = i.args[1];
            else if (options.allowUnsafeAlgebra && scalar(i.args[0], 0))
                replacement = i.args[0];
        }
        if (i.op == Op::Divide && i.args.size() == 2 && scalar(i.args[1], 1))
            replacement = i.args[0];
        if (options.allowUnsafeAlgebra && i.op == Op::Add && i.args.size() == 2) {
            if (scalar(i.args[0], 0))
                replacement = i.args[1];
            else if (scalar(i.args[1], 0))
                replacement = i.args[0];
        }
        // Only a uniform condition selects a whole operand; mixed vector conditions stay per component.
        if (i.op == Op::Select && i.args.size() == 3 && m.at(i.args[0]).op == Op::Constant &&
            (scalar(i.args[0], 0) || scalar(i.args[0], 1)))
            replacement = i.args[scalar(i.args[0], 0) ? 2 : 1];
        if (options.allowUnsafeAlgebra && i.op == Op::Lerp && i.args.size() == 3) {
            if (scalar(i.args[2], 0))
                replacement = i.args[0];
            else if (scalar(i.args[2], 1))
                replacement = i.args[1];
        }
        if (i.op == Op::Swizzle && m.at(i.args[0]).op == Op::Swizzle) {
            const auto inner = m.at(i.args[0]);
            std::string swizzle;
            bool valid = true;
            for (auto c : i.symbol) {
                auto index = std::string_view("xyzw").find(c);
                if (index >= inner.symbol.size()) {
                    valid = false;
                    break;
                }
                swizzle += inner.symbol[index];
            }
            if (valid) {
                i.symbol = swizzle;
                i.args[0] = inner.args[0];
                changed = true;
            }
        }
        if (options.allowUnsafeAlgebra && i.op == Op::Pow && i.args.size() == 2) {
            if (scalar(i.args[1], 2)) {
                i.op = Op::Multiply;
                i.args[1] = i.args[0];
                changed = true;
            } else if (scalar(i.args[1], 0.5)) {
                i.op = Op::Sqrt;
                i.args.resize(1);
                changed = true;
            }
        }
        if (options.allowUnsafeAlgebra && options.profile == OptimizationProfile::O2_Aggressive &&
            i.op == Op::Add && i.args.size() == 2) {
            for (unsigned side = 0; side < 2; ++side)
                if (m.at(i.args[side]).op == Op::Multiply) {
                    auto mul = m.at(i.args[side]);
                    auto other = i.args[1 - side];
                    // fma/mad need floating-point operands of one shape (no scalar broadcast).
                    const bool floating = i.type.base == BaseType::Float || i.type.base == BaseType::Double ||
                                          i.type.base == BaseType::Half;
                    if (!floating || i.type.cols != 1 || mul.args.size() != 2 ||
                        m.at(mul.args[0]).type != i.type || m.at(mul.args[1]).type != i.type ||
                        m.at(other).type != i.type)
                        continue;
                    i.op = Op::Fma;
                    i.args = {mul.args[0], mul.args[1], other};
                    changed = true;
                    break;
                }
        }
        if (options.allowUnsafeAlgebra && i.op == Op::Divide && i.args.size() == 2 && scalar(i.args[0], 1) &&
            m.at(i.args[1]).op == Op::Sqrt) {
            auto sqrt = m.at(i.args[1]);
            i.op = Op::Rsqrt;
            i.args = {sqrt.args[0]};
            changed = true;
        }
        if (replacement && m.at(replacement).type == i.type) {
            replacements[i.id] = replacement;
            ++stats.folded;
            changed = true;
        }
    }
    remap(m, replacements);
    return changed;
}
bool commonSubexpressions(IrModule &m, OptimizationStats &stats) {
    std::vector<ValueId> replacements(m.instructions.size() + 1);
    bool changed = false;
    using Table = std::unordered_map<std::string, ValueId>;
    std::function<void(IrBlock &, Table)> walk = [&](IrBlock &b, Table table) {
        for (auto &s : b.statements) {
            if (s.kind == StatementKind::Value) {
                auto &i = m.at(s.value);
                if (!i.pure && i.op != Op::GetVar)
                    table.clear();
                if (!i.pure || !i.live || i.op == Op::GetVar)
                    continue;
                for (auto &a : i.args)
                    while (replacements[a])
                        a = replacements[a];
                auto k = key(i);
                auto [it, inserted] = table.emplace(std::move(k), i.id);
                if (!inserted) {
                    replacements[i.id] = it->second;
                    ++stats.commoned;
                    if (i.op == Op::Sample || i.op == Op::SampleLevel || i.op == Op::SampleGrad)
                        ++stats.textureDeduplicated;
                    changed = true;
                }
            } else {
                // Unknown effects may change textures/buffers. Do not reuse resource reads across them.
                if (s.kind == StatementKind::ImageStore || s.kind == StatementKind::AtomicAdd ||
                    s.kind == StatementKind::Barrier || s.kind == StatementKind::ForLoop ||
                    s.kind == StatementKind::WhileLoop || s.kind == StatementKind::If ||
                    s.kind == StatementKind::Switch) {
                    for (auto it = table.begin(); it != table.end();) {
                        auto op = m.at(it->second).op;
                        if (op == Op::Sample || op == Op::SampleLevel || op == Op::SampleGrad)
                            it = table.erase(it);
                        else
                            ++it;
                    }
                }
                for (auto &r : s.regions)
                    walk(r, table);
            }
        }
    };
    walk(m.body, {});
    remap(m, replacements);
    return changed;
}
bool prune(IrModule &m, OptimizationStats &stats) {
    bool changed = false;
    std::function<void(IrBlock &)> walk = [&](IrBlock &b) {
        std::vector<IrStatement> out;
        for (auto &s : b.statements) {
            for (auto &r : s.regions)
                walk(r);
            if ((s.kind == StatementKind::If || s.kind == StatementKind::Switch) && s.value &&
                m.at(s.value).op == Op::Constant) {
                auto value = m.at(s.value).literal.data[0];
                std::size_t selected = value != 0 ? 0u : 1u;
                if (s.kind == StatementKind::Switch) {
                    selected = s.labels.size();
                    for (std::size_t k = 0; k < s.labels.size(); ++k)
                        if (value == s.labels[k]) {
                            selected = k;
                            break;
                        }
                }
                // A switch's break belongs to the switch; retain it unless there is no break.
                bool hasBreak = false;
                std::function<void(const IrBlock &)> findBreak = [&](const IrBlock &r) {
                    for (const auto &t : r.statements) {
                        if (t.kind == StatementKind::Break)
                            hasBreak = true;
                        for (const auto &q : t.regions)
                            findBreak(q);
                    }
                };
                if (s.kind == StatementKind::Switch)
                    findBreak(s.regions.at(selected));
                if (!hasBreak) {
                    auto &branch = s.regions.at(selected);
                    for (auto &t : branch.statements)
                        out.push_back(std::move(t));
                    ++stats.prunedBranches;
                    changed = true;
                    continue;
                }
            }
            if (s.kind == StatementKind::ForLoop && s.args.size() == 3 &&
                m.at(s.args[0]).op == Op::Constant && m.at(s.args[1]).op == Op::Constant &&
                m.at(s.args[2]).op == Op::Constant) {
                double start = m.at(s.args[0]).literal.data[0], end = m.at(s.args[1]).literal.data[0],
                       step = m.at(s.args[2]).literal.data[0];
                if ((step > 0 && start >= end) || (step < 0 && start <= end) ||
                    step == 0) { // initializer still assigns the induction variable
                    IrStatement init;
                    init.kind = StatementKind::SetVar;
                    init.variable = s.variable;
                    init.value = s.args[0];
                    out.push_back(init);
                    ++stats.prunedBranches;
                    changed = true;
                    continue;
                }
            }
            out.push_back(std::move(s));
            auto kind = out.back().kind;
            if (kind == StatementKind::Return || kind == StatementKind::Break ||
                kind == StatementKind::Continue || kind == StatementKind::Discard)
                break;
        }
        b.statements = std::move(out);
    };
    walk(m.body);
    return changed;
}
void deadCode(IrModule &m, OptimizationStats &stats) {
    std::unordered_set<ValueId> used;
    std::function<void(ValueId)> mark = [&](ValueId id) {
        if (!id || !used.insert(id).second)
            return;
        for (auto a : m.at(id).args)
            mark(a);
    };
    std::function<void(const IrBlock &)> scan = [&](const IrBlock &b) {
        for (const auto &s : b.statements) {
            if (s.kind != StatementKind::Value || !m.at(s.value).pure) {
                mark(s.value);
                for (auto a : s.args)
                    mark(a);
            }
            for (const auto &r : s.regions)
                scan(r);
        }
    };
    scan(m.body);
    for (auto &i : m.instructions) {
        if (i.live && !used.contains(i.id))
            ++stats.dead;
        i.live = used.contains(i.id);
    }
    std::function<void(IrBlock &)> erase = [&](IrBlock &b) {
        std::erase_if(b.statements, [&](const IrStatement &s) {
            return s.kind == StatementKind::Value && !m.at(s.value).live;
        });
        for (auto &s : b.statements)
            for (auto &r : s.regions)
                erase(r);
    };
    erase(m.body);
    std::erase_if(m.outputs, [&](const auto &pair) { return !used.contains(pair.second); });
}
} // namespace
void analyzeFrequency(IrModule &m) {
    for (auto &i : m.instructions) {
        if (i.op == Op::Constant)
            i.frequency = Frequency::Const;
        else if (i.op == Op::Uniform)
            i.frequency = Frequency::Uniform;
        else if (i.op == Op::Input)
            continue;
        else if (!i.pure || i.op == Op::Sample || i.op == Op::SampleLevel || i.op == Op::SampleGrad ||
                 i.op == Op::Ddx || i.op == Op::Ddy || i.op == Op::LibraryCall || i.op == Op::CustomCode)
            i.frequency = Frequency::Pixel;
        else {
            i.frequency = Frequency::Const;
            for (auto a : i.args)
                i.frequency = std::max(i.frequency, m.at(a).frequency);
        }
    }
}
OptimizationResult optimize(IrModule &m, const OptimizationOptions &options) {
    auto start = std::chrono::steady_clock::now();
    OptimizationResult result;
    auto &stats = result.stats;
    stats.before = m.liveInstructionCount();
    analyzeFrequency(m);
    if (options.profile != OptimizationProfile::O0_Debug) {
        for (unsigned iteration = 0; iteration < 32; ++iteration) {
            bool changed = simplify(m, options, stats);
            changed = commonSubexpressions(m, stats) || changed;
            changed = prune(m, stats) || changed;
            deadCode(m, stats);
            ++stats.passes;
            if (!changed)
                break;
        }
        analyzeFrequency(m);
        if (options.profile == OptimizationProfile::O2_Aggressive && options.enablePreshaderHoisting) {
            result.preshader = extractPreshader(m);
            stats.preshaderOutputs = result.preshader.outputs.size();
            deadCode(m, stats);
        }
        if (options.profile == OptimizationProfile::O2_Aggressive && options.enableVertexHoisting) {
            std::set<std::string> symbols;
            for (const auto &i : m.instructions)
                if (i.live)
                    symbols.insert(i.symbol);
            unsigned nextName = 0;
            // Only affine float expressions commute with perspective-correct interpolation.
            std::unordered_set<ValueId> affine;
            for (const auto &i : m.instructions)
                if (i.live && i.type.base == BaseType::Float && i.type.cols == 1) {
                    bool yes = i.frequency <= Frequency::Uniform ||
                               (i.op == Op::Input && i.frequency == Frequency::Vertex);
                    if (i.op == Op::Add || i.op == Op::Subtract || i.op == Op::Swizzle)
                        yes = std::all_of(i.args.begin(), i.args.end(),
                                          [&](ValueId a) { return affine.contains(a); });
                    if (i.op == Op::Multiply && i.args.size() == 2)
                        yes = affine.contains(i.args[0]) && affine.contains(i.args[1]) &&
                              (m.at(i.args[0]).frequency <= Frequency::Uniform ||
                               m.at(i.args[1]).frequency <= Frequency::Uniform);
                    if (yes)
                        affine.insert(i.id);
                }
            std::unordered_set<ValueId> boundary;
            for (const auto &i : m.instructions)
                if (i.live && !affine.contains(i.id))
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
            for (const auto &i : m.instructions)
                if (i.live && i.frequency == Frequency::Vertex && i.op != Op::Input &&
                    affine.contains(i.id) && boundary.contains(i.id) &&
                    result.vertexHoists.size() < options.maxInterpolators) {
                    std::string name;
                    do {
                        name = "VertexHoist" + std::to_string(nextName++);
                    } while (symbols.contains(name));
                    symbols.insert(name);
                    result.vertexHoists.push_back({name, i.id, i.type});
                }
            stats.vertexOutputs = result.vertexHoists.size();
        }
    }
    stats.after = m.liveInstructionCount();
    stats.milliseconds =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    return result;
}
} // namespace CyNodalGraphShader
