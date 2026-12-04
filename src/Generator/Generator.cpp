#include <CyNodalGraphShader/Generator/Generator.h>
#include <functional>

namespace CyNodalGraphShader {
GeneratedShader ShaderGraphGenerator::generate(const NodeGraph &graph, GenerationOptions options) const {
    GeneratedShader out;
    try {
        if (options.context) {
            options.constraints = options.context->constraints();
            options.backend.stage = options.context->stage();
        }
        out.diagnostics = validateGraph(graph, options.constraints, options.language, options.backend.stage);
        auto *backend = backends.find(options.language);
        if (!backend)
            out.diagnostics.push_back(
                {Severity::Error, "backend", "Requested backend is not registered", 0, 0});
        if (hasErrors(out.diagnostics))
            return out;
        std::set<const NodeGraph *> subStack{&graph};
        std::function<void(const NodeGraph &)> checkSubgraphs = [&](const NodeGraph &parent) {
            std::set<NodeId> activeNodes;
            std::function<void(NodeId)> reach = [&](NodeId id) {
                if (!id || !parent.nodes.contains(id) || !activeNodes.insert(id).second)
                    return;
                const auto &n = parent.at(id);
                for (auto a : n.inputs)
                    reach(a);
                if (parent.mode == ExecutionMode::Imperative) {
                    reach(n.next);
                    for (auto b : n.branches)
                        reach(b);
                }
            };
            for (const auto &[name, root] : parent.outputs) {
                (void)name;
                reach(root);
            }
            if (parent.mode == ExecutionMode::Imperative)
                reach(parent.entry);
            for (const auto &[id, node] : parent.nodes)
                if (node.op == Op::Subgraph && activeNodes.contains(id)) {
                    auto it = parent.subgraphs.find(node.symbol);
                    if (it == parent.subgraphs.end() || !it->second ||
                        !subStack.insert(it->second.get()).second) {
                        out.diagnostics.push_back(
                            {Severity::Error, "subgraph", "Missing or recursive subgraph", id, 0});
                        continue;
                    }
                    auto constraints = options.constraints;
                    constraints.availableInputs.clear();
                    constraints.requiredOutputs.clear();
                    constraints.allowedExecutionModes = AllowedExecutionModes::DataflowOnly;
                    auto errors =
                        validateGraph(*it->second, constraints, options.language, options.backend.stage);
                    out.diagnostics.insert(out.diagnostics.end(), errors.begin(), errors.end());
                    checkSubgraphs(*it->second);
                    subStack.erase(it->second.get());
                }
        };
        checkSubgraphs(graph);
        if (hasErrors(out.diagnostics))
            return out;
        out.ir = lowerGraph(graph, conversions, out.diagnostics);
        for (const auto &spec : options.specs)
            for (const auto &pass : spec->passes(PassPhase::BeforeOptimization))
                pass->run(out.ir, out.diagnostics);
        auto verification = verifyIr(out.ir);
        out.diagnostics.insert(out.diagnostics.end(), verification.begin(), verification.end());
        if (hasErrors(out.diagnostics))
            return out;
        options.optimization.maxInterpolators =
            std::min(options.optimization.maxInterpolators, options.constraints.maxInterpolators);
        auto optimized = optimize(out.ir, options.optimization);
        out.stats = optimized.stats;
        out.preshader = std::move(optimized.preshader);
        out.vertexHoists = std::move(optimized.vertexHoists);
        for (const auto &spec : options.specs)
            for (const auto &pass : spec->passes(PassPhase::AfterOptimization))
                pass->run(out.ir, out.diagnostics);
        analyzeFrequency(out.ir);
        auto escaping = [](StatementKind kind, unsigned mask) {
            if (kind == StatementKind::ForLoop || kind == StatementKind::WhileLoop)
                mask &= ~12u;
            else if (kind == StatementKind::Switch)
                mask &= ~4u;
            return mask;
        };
        auto directExit = [](StatementKind kind) {
            return kind == StatementKind::Return     ? 1u
                   : kind == StatementKind::Discard  ? 2u
                   : kind == StatementKind::Break    ? 4u
                   : kind == StatementKind::Continue ? 8u
                                                     : 0u;
        };
        std::function<unsigned(const IrBlock &)> terminatesLanes = [&](const IrBlock &block) {
            unsigned result = 0;
            for (const auto &statement : block.statements) {
                result |= directExit(statement.kind);
                unsigned regions = 0;
                for (const auto &region : statement.regions)
                    regions |= terminatesLanes(region);
                result |= escaping(statement.kind, regions);
            }
            return result;
        };
        std::function<unsigned(const IrBlock &, bool)> divergentLoopExit = [&](const IrBlock &block,
                                                                               bool divergent) {
            unsigned result = 0;
            for (const auto &statement : block.statements) {
                bool nested = divergent;
                if (statement.kind == StatementKind::If || statement.kind == StatementKind::Switch)
                    nested = nested || out.ir.at(statement.value).frequency > Frequency::Uniform;
                if (nested)
                    result |= directExit(statement.kind);
                unsigned regions = 0;
                for (const auto &region : statement.regions)
                    regions |= divergentLoopExit(region, nested);
                result |= escaping(statement.kind, regions);
            }
            return result;
        };
        std::function<void(IrBlock &, bool)> gradients = [&](IrBlock &b, bool divergent) {
            for (auto &s : b.statements) {
                if (s.kind == StatementKind::Value) {
                    auto &i = out.ir.at(s.value);
                    i.divergent = divergent;
                    bool derivative = i.op == Op::Sample || i.op == Op::Ddx || i.op == Op::Ddy;
                    if (derivative && (divergent || options.backend.stage != ShaderStage::Fragment)) {
                        if (i.op == Op::Sample &&
                            options.constraints.gradientPolicy == GradientPolicy::ExplicitLevelZero) {
                            i.op = Op::SampleLevel;
                            i.symbol = "implicit_level_zero";
                            out.diagnostics.push_back(
                                {Severity::Warning, "gradient-lod",
                                 "Implicit sample changed to explicit LOD 0 by context policy", i.source, 0});
                        } else
                            out.diagnostics.push_back({Severity::Error, "gradient-control-flow",
                                                       "Derivatives require uniform fragment control flow; "
                                                       "provide explicit gradients or LOD",
                                                       i.source, 0});
                    }
                }
                bool nested = divergent;
                if (s.kind == StatementKind::If || s.kind == StatementKind::Switch)
                    nested = nested || out.ir.at(s.value).frequency > Frequency::Uniform;
                if (s.kind == StatementKind::ForLoop) {
                    for (auto a : s.args)
                        nested = nested || out.ir.at(a).frequency > Frequency::Uniform;
                    for (const auto &region : s.regions)
                        nested = nested || divergentLoopExit(region, false);
                }
                if (s.kind == StatementKind::WhileLoop)
                    nested = true;
                s.divergent = nested;
                if (s.kind == StatementKind::Barrier && nested)
                    out.diagnostics.push_back({Severity::Error, "barrier-uniformity",
                                               "Group barrier requires uniform control flow", s.source, 0});
                for (auto &r : s.regions)
                    gradients(r, nested);
                if (nested) {
                    unsigned exits = 0;
                    for (const auto &region : s.regions)
                        exits |= terminatesLanes(region);
                    if (escaping(s.kind, exits))
                        divergent = true;
                }
            }
        };
        gradients(out.ir.body, false);
        for (const auto &spec : options.specs)
            if (spec->requiresFp64(out.ir) && !options.constraints.allowFp64)
                out.diagnostics.push_back({Severity::Error, "fp64",
                                           "Codegen specification requires FP64, forbidden by context", 0,
                                           0});
        verification = verifyIr(out.ir);
        out.diagnostics.insert(out.diagnostics.end(), verification.begin(), verification.end());
        if (hasErrors(out.diagnostics))
            return out;
        options.backend.inlineSingleUse = options.optimization.profile != OptimizationProfile::O0_Debug;
        auto emitted = backend->emit(out.ir, options.backend, options.specs, &libraries, converter.get(),
                                     out.vertexHoists);
        out.source = std::move(emitted.source);
        out.vertexSource = std::move(emitted.vertexSource);
        out.bindings = std::move(emitted.bindings);
        out.uniformTypes = std::move(emitted.uniformTypes);
        out.diagnostics.insert(out.diagnostics.end(), emitted.diagnostics.begin(), emitted.diagnostics.end());
        out.success = !hasErrors(out.diagnostics);
    } catch (const std::exception &e) {
        out.diagnostics.push_back({Severity::Error, "generation", e.what(), 0, 0});
    }
    return out;
}
} // namespace CyNodalGraphShader
