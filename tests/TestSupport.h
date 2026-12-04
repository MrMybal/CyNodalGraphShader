#pragma once
#include <CyNodalGraphShader/Serialization.h>
#include <CyNodalGraphShader/UndoStack.h>
#include <cmath>
#include <iostream>
#include <stdexcept>
#ifdef CYNG_HAS_Generator
#include <CyNodalGraphShader/Generator/Generator.h>
#endif
#ifdef CYNG_HAS_BackendSlang
#include <CyNodalGraphShader/Generator/Backends/SlangBackend.h>
#endif
#ifdef CYNG_HAS_BackendGlsl
#include <CyNodalGraphShader/Generator/Backends/GlslBackend.h>
#endif
#ifdef CYNG_HAS_BackendHlsl
#include <CyNodalGraphShader/Generator/Backends/HlslBackend.h>
#endif
using namespace CyNodalGraphShader;
inline void check(bool result, const std::string &message) {
    if (!result)
        throw std::runtime_error(message);
}
inline void near(double a, double b, double tolerance = 1e-6) {
    check(std::abs(a - b) <= tolerance,
          "Numeric mismatch: " + std::to_string(a) + " vs " + std::to_string(b));
}
#ifdef CYNG_HAS_Generator
inline std::vector<ShaderLanguage> languages() {
    std::vector<ShaderLanguage> l;
#ifdef CYNG_HAS_BackendSlang
    l.push_back(ShaderLanguage::Slang);
#endif
#ifdef CYNG_HAS_BackendGlsl
    l.push_back(ShaderLanguage::Glsl);
#endif
#ifdef CYNG_HAS_BackendHlsl
    l.push_back(ShaderLanguage::Hlsl);
#endif
    return l;
}
inline ShaderGraphGenerator compiler() {
    ShaderGraphGenerator g;
#ifdef CYNG_HAS_BackendSlang
    g.backends.add(std::make_shared<SlangBackend>());
#endif
#ifdef CYNG_HAS_BackendGlsl
    g.backends.add(std::make_shared<GlslBackend>());
#endif
#ifdef CYNG_HAS_BackendHlsl
    g.backends.add(std::make_shared<HlslBackend>());
#endif
    return g;
}
inline GenerationOptions defaults() {
    GenerationOptions o;
    if (!languages().empty())
        o.language = languages().front();
    return o;
}
inline void success(const GeneratedShader &r) {
    if (!r.success) {
        for (const auto &d : r.diagnostics)
            std::cerr << d.code << ": " << d.message << " (node " << d.node << ")\n";
        throw std::runtime_error("Shader generation failed");
    }
    check(r.source.find("goto") == std::string::npos, "Unstructured code");
}
inline NodeGraph dataflowGraph() {
    NodeGraph g;
    auto uv = g.input("UV", Float(2));
    auto scale = g.uniform("Tiling", Float());
    auto a = g.add(Op::Multiply, Float(2), {uv, scale});
    auto b = g.add(Op::Sin, Float(2), {a});
    g.outputs["OutColor"] = b;
    return g;
}
inline NodeGraph textureGraph() {
    NodeGraph g;
    auto t = g.uniform("Albedo", {BaseType::Texture2D, 1, 1, SemanticTag::None, 0});
    auto s = g.uniform("LinearSampler", {BaseType::Sampler, 1, 1, SemanticTag::None, 0});
    auto uv = g.input("UV", Float(2));
    auto a = g.add(Op::Sample, Float(4), {t, s, uv});
    auto b = g.add(Op::Sample, Float(4), {t, s, uv});
    g.outputs["OutColor"] = g.add(Op::Add, Float(4), {a, b});
    return g;
}
inline NodeGraph imperativeGraph() {
    NodeGraph g;
    g.mode = ExecutionMode::Imperative;
    auto scalar = Float();
    PinType integer{BaseType::Int, 1, 1, SemanticTag::None, 0};
    PinType boolean{BaseType::Bool, 1, 1, SemanticTag::None, 0};
    auto accum = g.addVariable("Accum", scalar, Value(0));
    auto index = g.addVariable("Index", integer, Value(0));
    auto zero = g.constant(Value(0), integer), one = g.constant(Value(1), integer),
         four = g.constant(Value(4), integer);
    auto choose = g.input("Choose", boolean);
    auto read = g.add(Op::GetVar, scalar);
    g.at(read).variable = accum;
    auto plus = g.add(Op::Add, scalar, {read, g.constant(Value(0.25))});
    auto set = g.add(Op::SetVar, scalar, {plus});
    g.at(set).variable = accum;
    auto skip = g.add(Op::Continue);
    auto branch = g.add(Op::If, boolean, {choose});
    g.at(branch).branches = {set, skip};
    auto loop = g.add(Op::ForLoop, integer, {zero, four, one});
    g.at(loop).variable = index;
    g.at(loop).branches = {branch};
    g.at(loop).maxIterations = 16;
    auto selector = g.uniform("Choice", integer);
    auto a = g.add(Op::SetVar, scalar, {g.constant(Value(0.5))});
    g.at(a).variable = accum;
    auto b = g.add(Op::SetVar, scalar, {g.constant(Value(0.75))});
    g.at(b).variable = accum;
    auto sw = g.add(Op::Switch, integer, {selector});
    g.at(sw).caseLabels = {0};
    g.at(sw).branches = {a, b};
    g.at(loop).next = sw;
    auto condition = g.add(Op::Less, boolean, {read, g.constant(Value(1.0))});
    auto stop = g.add(Op::Break);
    auto wh = g.add(Op::WhileLoop, boolean, {condition});
    g.at(wh).branches = {stop};
    g.at(wh).maxIterations = 8;
    g.at(sw).next = wh;
    g.entry = loop;
    g.outputs["OutColor"] = read;
    return g;
}
#endif
