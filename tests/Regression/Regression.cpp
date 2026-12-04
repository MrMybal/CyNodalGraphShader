#include "../TestSupport.h"
#include <fstream>
#ifdef CYNG_HAS_SpecLwc
#include <CyNodalGraphShader/Specs/LwcSpec.h>
#endif

namespace {
NodeGraph pbr() {
    NodeGraph g;
    g.name = "PBR LWC";
    auto uv = g.input("UV", Float(2));
    auto scale = g.uniform("Tiling");
    auto mapped = g.add(Op::Multiply, Float(2), {uv, scale});
    auto rough = g.add(Op::Length, Float(), {mapped});
    auto a = g.add(Op::Sin, Float(), {rough});
    auto b = g.add(Op::Sin, Float(), {rough});
    g.outputs["Roughness"] = g.add(Op::Saturate, Float(), {g.add(Op::Add, Float(), {a, b})});
    auto time = g.uniform("Time"), speed = g.uniform("Speed");
    auto pulse = g.add(Op::Sin, Float(), {g.add(Op::Multiply, Float(), {time, speed})});
    auto tint = g.uniform("Tint", Float(3));
    g.outputs["BaseColor"] = g.add(Op::Multiply, Float(3), {tint, pulse});
    g.outputs["Metallic"] = g.constant(Value(0.7));
    g.outputs["Opacity"] = g.constant(Value(1));
    g.outputs["Normal"] = g.input("Normal", Float(3));
#ifdef CYNG_HAS_SpecLwc
    auto world = g.uniform("World", LwcVector3()), camera = g.uniform("Camera", LwcVector3());
    auto relative = g.add(Op::Subtract, Float(3, SemanticTag::RelativeWorldPosition), {world, camera});
    auto distance = g.add(Op::Length, Float(), {relative});
    g.outputs["Emissive"] = g.add(Op::Multiply, Float(3), {tint, distance});
#else
    g.outputs["Emissive"] = tint;
#endif
    return g;
}
NodeGraph postprocess() {
    auto g = textureGraph();
    g.name = "PostProcess Bloom Tonemap";
    auto color = g.outputs.at("OutColor");
    auto exposure = g.uniform("Exposure");
    auto exposed = g.add(Op::Multiply, Float(4), {color, exposure});
    auto one = g.constant(Value(1), Float(4));
    auto denominator = g.add(Op::Add, Float(4), {one, exposed});
    g.outputs["OutColor"] = g.add(Op::Divide, Float(4), {exposed, denominator});
    return g;
}
NodeGraph uiSdf() {
    NodeGraph g;
    g.name = "UI SDF Button";
    auto uv = g.input("UV", Float(2));
    auto center = g.constant(Value{0.5, 0.5}, Float(2));
    auto local = g.add(Op::Subtract, Float(2), {uv, center});
    auto a = g.add(Op::Length, Float(), {local}), b = g.add(Op::Length, Float(), {local});
    auto distance = g.add(Op::Min, Float(), {a, b});
    auto radius = g.uniform("Radius");
    auto sdf = g.add(Op::Subtract, Float(), {distance, radius});
    auto edge = g.add(Op::Saturate, Float(), {g.add(Op::Multiply, Float(), {sdf, g.constant(Value(-100))})});
    auto color = g.uniform("FillColor", Float(4));
    g.outputs["OutColor"] = g.add(Op::Multiply, Float(4), {color, edge});
    return g;
}
NodeGraph compute() {
    auto g = imperativeGraph();
    g.name = "Compute Particle Loop";
    // Two identical expensive expressions feed each update, plus a compile-time dead region.
    auto input = g.uniform("DeltaTime");
    auto a = g.add(Op::Sin, Float(), {input}), b = g.add(Op::Sin, Float(), {input});
    auto velocity = g.add(Op::Add, Float(), {a, b});
    auto store = g.add(Op::SetVar, Float(), {velocity});
    g.at(store).variable = g.variables.begin()->first;
    auto dead = g.add(Op::If, Float(), {g.constant(Value(0), {BaseType::Bool, 1, 1, SemanticTag::None, 0})});
    g.at(dead).branches = {store, 0};
    auto oldEntry = g.entry;
    g.entry = dead;
    g.at(dead).next = oldEntry;
    // Keep uniform work live as a second output to exercise CPU extraction.
    g.outputs["Velocity"] = velocity;
    return g;
}
NodeGraph hybrid() {
    NodeGraph g;
    g.name = "Hybrid CustomCode";
    auto input = g.input("X");
    auto a = g.add(Op::Sin, Float(), {input}), b = g.add(Op::Sin, Float(), {input});
    auto sum = g.add(Op::Add, Float(), {a, b});
    auto n = g.add(Op::CustomCode, Float(), {sum});
    for (auto l : languages())
        g.at(n).custom.variants[l] = "return a0 * a0 + 0.125;";
    auto uniform = g.uniform("Gain");
    auto folded = g.add(Op::Add, Float(), {g.constant(Value(2)), g.constant(Value(3))});
    g.outputs["OutColor"] =
        g.add(Op::Multiply, Float(), {n, g.add(Op::Multiply, Float(), {uniform, folded})});
    return g;
}
} // namespace
int main(int argc, char **argv) {
    try {
        check(argc == 2, "Graph name required");
        std::string name = argv[1];
        auto graph = name == "PbrLwc"        ? pbr()
                     : name == "PostProcess" ? postprocess()
                     : name == "UiSdf"       ? uiSdf()
                     : name == "ComputeLoop" ? compute()
                                             : hybrid();
        auto gen = compiler();
        auto o = defaults();
#ifdef CYNG_HAS_SpecLwc
        o.specs.push_back(std::make_shared<LwcSpec>());
#endif
        if (name == "ComputeLoop")
            o.backend.stage = ShaderStage::Compute;
        o.optimization.profile = OptimizationProfile::O0_Debug;
        auto raw = gen.generate(graph, o);
        success(raw);
        o.optimization.profile = OptimizationProfile::O2_Aggressive;
        auto optimized = gen.generate(graph, o);
        success(optimized);
        check(optimized.stats.after < raw.stats.after, "No instruction reduction for " + name);
        check(verifyIr(optimized.ir).empty(), "Optimized IR invalid");
        std::cout << name << ": IR " << raw.stats.after << " -> " << optimized.stats.after << " (CSE "
                  << optimized.stats.commoned << ", texture " << optimized.stats.textureDeduplicated
                  << ", folded " << optimized.stats.folded << ", CPU outputs "
                  << optimized.stats.preshaderOutputs << ")\n";
        std::ofstream metrics(name + ".metrics.json");
        metrics << "{\"graph\":\"" << name << "\",\"before\":" << raw.stats.after
                << ",\"after\":" << optimized.stats.after << ",\"cse\":" << optimized.stats.commoned
                << ",\"textureDedup\":" << optimized.stats.textureDeduplicated
                << ",\"folded\":" << optimized.stats.folded
                << ",\"preshaderOutputs\":" << optimized.stats.preshaderOutputs << "}\n";
        if (!optimized.preshader.outputs.empty()) {
            std::map<std::string, Value> params{{"Time", Value(0.5)},
                                                {"Speed", Value(2)},
                                                {"Tint", Value{0.25, 0.5, 1.0}},
                                                {"Exposure", Value(1.25)},
                                                {"DeltaTime", Value(0.016)},
                                                {"Gain", Value(1.5)},
                                                {"Radius", Value(.25)},
                                                {"FillColor", Value{1, 1, 1, 1}}};
            auto evaluated = optimized.preshader.evaluate(params);
            check(evaluated.size() == optimized.preshader.outputs.size(), "Preshader output count");
        }
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
