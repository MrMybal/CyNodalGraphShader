#include "../TestSupport.h"
#include <CyNodalGraphShader/Context.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#ifdef CYNG_HAS_SpecLwc
#include <CyNodalGraphShader/Specs/LwcSpec.h>
#endif
#ifdef CYNG_HAS_Contexts
#include <CyNodalGraphShader/Contexts/BuiltinContexts.h>
#endif
#ifdef CYNG_HAS_UI
#include <CyNodalGraphShader/UI/Panels.h>
#include <imgui.h>
#endif
#ifdef CYNG_HAS_ConverterBridge
#include <CyNodalGraphShader/Bridge/ConverterBridge.h>
#include <CyShaderConverter/Converter.h>
#endif

void core() {
    NodeGraph g;
    g.name = "Unicode é \"shader\"\n";
    auto a = g.constant(Value{1, 2, 3}, Float(3));
    auto b = g.constant(Value{4, 5, 6}, Float(3));
    auto sum = g.add(Op::Add, Float(3), {a, b});
    g.outputs["OutColor"] = sum;
    auto var = g.addVariable("Test", Float(), Value(3));
    (void)var;
    g.groups.push_back({g.allocateId(), "Group", 10, 20, 300, 200});
    g.reroutes.push_back({g.allocateId(), g.links.front().id, 30, 40});
    auto custom = g.add(Op::CustomCode);
    g.at(custom).custom.variants[ShaderLanguage::Slang] = "return 1.0;";
    auto sub = std::make_shared<NodeGraph>();
    sub->outputs["Value"] = sub->constant(Value(1));
    g.subgraphs["Example"] = sub;
    auto text = serialize(g);
    NodeGraph restored;
    std::string error;
    check(deserialize(text, restored, error), error);
    check(serialize(restored) == text, "Roundtrip is not canonical");
    auto copy = g;
    copy.subgraphs.at("Example")->name = "Changed";
    check(g.subgraphs.at("Example")->name != "Changed", "Subgraph copy aliases undo state");
    auto before = serialize(restored);
    check(!deserialize("{\"version\":999}", restored, error), "Future schema accepted");
    check(serialize(restored) == before, "Failed parse mutated graph");
    check(!deserialize(text + "x", restored, error), "Trailing junk accepted");
    CommandStack stack;
    stack.edit(g, [&](NodeGraph &graph) { graph.remove(a); });
    check(!g.nodes.contains(a), "Edit missing");
    check(stack.undo(), "Undo failed");
    check(serialize(g) == text, "Undo changed graph");
    check(stack.redo(), "Redo failed");
    stack.undo();
    stack.edit(g, [](NodeGraph &graph) { graph.name = "Fork"; });
    check(!stack.canRedo(), "Redo branch retained");
    std::string why;
    check(!g.connect(sum, sum, 0, why), "Self cycle accepted");
    auto high = g;
    high.restoreNextId(9007199254740993ull);
    auto big = high.constant(Value(1));
    auto highJson = serialize(high);
    check(deserialize(highJson, restored, error), error);
    check(restored.nodes.contains(big), "64-bit IDs lost precision");
    // Audit regressions.
    check(!deserialize(text + std::string("\0junk", 5), restored, error),
          "NUL-prefixed trailing data accepted");
    NodeGraph withNull = g;
    withNull.subgraphs["Null"] = nullptr;
    NodeGraph nullCopy = withNull; // must not dereference the null subgraph
    check(nullCopy.subgraphs.at("Null") == nullptr, "Null subgraph not preserved");
    NodeGraph rr;
    auto p = rr.constant(Value(1)), q = rr.constant(Value(2));
    auto user = rr.add(Op::Negate, Float(), {p});
    rr.reroutes.push_back({rr.allocateId(), rr.links.back().id, 0, 0});
    check(rr.connect(q, user, 0, why), why);
    check(rr.reroutes.empty(), "Replaced link kept its reroutes");
    rr.at(user).inputs[0] = p; // host-assigned argument without a link
    rr.remove(p);
    check(rr.at(user).inputs[0] == 0, "Removed node still referenced by inputs");
    check(deserialize(serialize(rr), restored, error), error);
    NodeGraph bad = rr;
    bad.links.push_back({bad.allocateId(), bad.at(user).pins[1].id, bad.at(q).pins[0].id});
    check(!deserialize(serialize(bad), restored, error), "Input-to-output link accepted");
    NodeGraph full;
    full.restoreNextId(UINT64_MAX);
    bool exhausted = false;
    try {
        full.allocateId();
    } catch (const std::overflow_error &) {
        exhausted = true;
    }
    check(exhausted, "ID allocator wrapped around");
    // Diamond chains of If must be validated in linear time, not 2^n.
    NodeGraph chain;
    chain.mode = ExecutionMode::Imperative;
    NodeId nextIf = 0;
    for (int k = 0; k < 64; ++k) {
        auto cond = chain.constant(Value(1), PinType{BaseType::Bool});
        auto node = chain.add(Op::If, Float(), {cond});
        chain.at(node).branches = {nextIf, nextIf};
        chain.at(node).next = nextIf;
        nextIf = node;
    }
    chain.entry = nextIf;
    auto started = std::chrono::steady_clock::now();
    (void)validateGraph(chain, GraphConstraintProfile{}, ShaderLanguage::Glsl);
    check(std::chrono::steady_clock::now() - started < std::chrono::seconds(5),
          "Exec validation is exponential");
}
#ifdef CYNG_HAS_Generator
void backendContract(ShaderLanguage language) {
    auto gen = compiler();
    auto o = defaults();
    o.language = language;
    for (auto g : {dataflowGraph(), imperativeGraph(), textureGraph()}) {
        auto r = gen.generate(g, o);
        success(r);
        check(r.source.find("EvalGraph") != std::string::npos, "Missing callable function");
        o.backend.mode = EmissionMode::CallableModule;
        auto module = gen.generate(g, o);
        success(module);
        check(module.source.find("void main(") == std::string::npos, "Callable module has entry");
        o.backend.mode = EmissionMode::CompleteShader;
    }
    o.backend.stage = ShaderStage::Compute;
    auto r = gen.generate(imperativeGraph(), o);
    success(r);
    check(r.source.find("numthreads") != std::string::npos ||
              r.source.find("local_size_x") != std::string::npos,
          "Missing compute layout");
    o = defaults();
    o.language = language;
    o.optimization.profile = OptimizationProfile::O0_Debug;
    auto raw = gen.generate(dataflowGraph(), o);
    success(raw);
    check(raw.source.find("cy_v") != std::string::npos, "Debug temporaries absent");
}
void irContract() {
    auto d = std::vector<Diagnostic>{};
    TypeConversionRegistry conversions;
    auto ir = lowerGraph(imperativeGraph(), conversions, d);
    check(!hasErrors(d), "Lowering errors");
    check(verifyIr(ir).empty(), "SSA dominance failure");
    IrModule invalid;
    Instruction x;
    x.op = Op::Add;
    x.args = {1, 1};
    auto id = invalid.add(x);
    IrStatement s;
    s.value = id;
    invalid.body.statements.push_back(s);
    check(!verifyIr(invalid).empty(), "Invalid SSA accepted");
    auto gen = compiler();
    auto o = defaults();
    NodeGraph g;
    auto input = g.input("UV", Float(2));
    auto scale = g.uniform("Tiling");
    auto from = g.add(Op::Multiply, Float(2), {input, scale});
    g.at(input).frequency = Frequency::Vertex;
    g.outputs["OutColor"] = g.add(Op::Sin, Float(2), {from});
    o.optimization.enableVertexHoisting = true;
    o.constraints.maxInterpolators = 1;
    auto result = gen.generate(g, o);
    success(result);
    check(result.vertexHoists.size() == 1, "Affine vertex hoisting absent");
    check(!result.vertexSource.empty(), "Missing companion vertex module");
    o.constraints.maxInterpolators = 0;
    check(gen.generate(g, o).vertexHoists.empty(), "Interpolator budget ignored");
}
void optimizerContract() {
    auto gen = compiler();
    auto o = defaults();
    auto t = gen.generate(textureGraph(), o);
    success(t);
    check(t.stats.textureDeduplicated == 1, "Texture dedup failed");
    NodeGraph g;
    auto v = g.input("X");
    auto a = g.add(Op::Sin, Float(), {v});
    auto b = g.add(Op::Sin, Float(), {v});
    auto one = g.constant(Value(1));
    g.outputs["OutColor"] = g.add(Op::Multiply, Float(), {g.add(Op::Add, Float(), {a, b}), one});
    auto result = gen.generate(g, o);
    success(result);
    check(result.stats.commoned > 0 && result.stats.after < result.stats.before,
          "No measurable CSE/folding reduction");
    // Branch-local expressions may not replace sibling or post-merge values.
    auto imperative = imperativeGraph();
    o.optimization.enablePreshaderHoisting = false;
    result = gen.generate(imperative, o);
    success(result);
    check(verifyIr(result.ir).empty(), "Optimizer broke dominance");
    NodeGraph folded;
    auto c = folded.constant(Value(0));
    auto sine = folded.add(Op::Sin, Float(), {c});
    folded.outputs["OutColor"] = folded.add(Op::Add, Float(), {sine, folded.constant(Value(2))});
    result = gen.generate(folded, o);
    success(result);
    check(result.stats.after == 1, "Folding did not reach fixed point");
    auto disconnected = folded.add(Op::Add, Float(), {0, 0});
    (void)disconnected;
    success(gen.generate(folded, o));
    NodeGraph rounded;
    auto large = rounded.constant(Value(16777217.0)), negative = rounded.constant(Value(-16777216.0));
    rounded.outputs["OutColor"] = rounded.add(Op::Add, Float(), {large, negative});
    auto exact = gen.generate(rounded, o);
    success(exact);
    near(exact.ir.at(exact.ir.outputs.at("OutColor")).literal.data[0], 0, 0);
}
void auditRegressions() {
    auto gen = compiler();
    for (auto language : languages()) {
        auto o = defaults();
        o.language = language;
        // Negating a negative literal must not produce `--`.
        NodeGraph neg;
        neg.outputs["OutColor"] = neg.add(Op::Negate, Float(), {neg.constant(Value(-2))});
        o.optimization.profile = OptimizationProfile::O0_Debug;
        auto negated = gen.generate(neg, o);
        success(negated);
        check(negated.source.find("--") == std::string::npos, "Negated literal emitted as decrement");
        o.optimization.profile = OptimizationProfile::O2_Aggressive;
        // A mixed constant vector condition must not fold to one operand.
        NodeGraph sel;
        auto cond = sel.constant(Value{1, 0}, PinType{BaseType::Bool, 2, 1});
        auto x = sel.input("A", Float(2)), y = sel.input("B", Float(2));
        sel.outputs["OutColor"] = sel.add(Op::Select, Float(2), {cond, x, y});
        auto selected = gen.generate(sel, o);
        success(selected);
        check(std::any_of(selected.ir.instructions.begin(), selected.ir.instructions.end(),
                          [](const Instruction &i) { return i.live && i.op == Op::Select; }),
              "Mixed vector Select folded to one operand");
        if (language == ShaderLanguage::Glsl)
            check(selected.source.find("mix(") != std::string::npos, "GLSL vector Select not component-wise");
        // Component-wise matrix product and row-major construction in GLSL.
        NodeGraph mat;
        PinType m3{BaseType::Float, 3, 3};
        auto ma = mat.uniform("MA", m3);
        auto row = mat.input("R", Float(3));
        auto built = mat.add(Op::Construct, m3, {row, row, row}); // per-pixel: not hoisted to the preshader
        auto product = mat.add(Op::Multiply, m3, {ma, built});
        mat.outputs["OutColor"] = mat.add(Op::MatrixMultiply, Float(3), {product, row});
        auto matrices = gen.generate(mat, o);
        success(matrices);
        if (language == ShaderLanguage::Glsl) {
            check(matrices.source.find("matrixCompMult") != std::string::npos,
                  "GLSL matrix Multiply is a product");
            check(matrices.source.find("transpose(") != std::string::npos,
                  "GLSL matrix Construct fills columns");
        }
    }
    // A truncating Cast has no CPU implementation: it must stay on the GPU, not break evaluate().
    NodeGraph cast;
    auto u = cast.uniform("U", Float(4));
    cast.outputs["OutColor"] = cast.add(Op::Sin, Float(3), {cast.add(Op::Cast, Float(3), {u})});
    auto hoisted = gen.generate(cast, defaults());
    success(hoisted);
    (void)hoisted.preshader.evaluate({{"U", Value{1, 2, 3, 4}}});
}
void preshaderContract() {
    auditRegressions();
    NodeGraph g;
    auto time = g.uniform("Time"), speed = g.uniform("Speed");
    auto multiply = g.add(Op::Multiply, Float(), {time, speed});
    g.outputs["OutColor"] = g.add(Op::Sin, Float(), {multiply});
    auto gen = compiler();
    auto r = gen.generate(g, defaults());
    success(r);
    check(r.preshader.outputs.size() == 1, "Preshader not extracted");
    for (int i = -100; i <= 100; ++i) {
        float t = float(i) * 0.125f, s = 1.75f;
        auto values = r.preshader.evaluate({{"Time", Value(t)}, {"Speed", Value(s)}});
        float reference = std::sin(float(t * s));
        near(values.begin()->second.data[0], reference, 0);
    }
    bool missing = false;
    try {
        (void)r.preshader.evaluate({});
    } catch (const std::invalid_argument &) {
        missing = true;
    }
    check(missing, "Missing uniform silently accepted");
    std::array<Value, 2> div{Value(1), Value(0)};
    check(!evaluateOperation(Op::Divide, Float(), div), "Undefined fold accepted");
}
void constraintsContract() {
    auto gen = compiler();
    auto o = defaults();
    auto g = imperativeGraph();
    o.constraints.allowedExecutionModes = AllowedExecutionModes::DataflowOnly;
    check(!gen.generate(g, o).success, "Forbidden mode accepted");
    o = defaults();
    o.constraints.maxLoopDepth = 0;
    check(!gen.generate(g, o).success, "Loop depth ignored");
    o = defaults();
    o.constraints.maxLoopIterations = 2;
    check(!gen.generate(g, o).success, "Iteration limit ignored");
    o = defaults();
    o.constraints.requireStaticLoopBounds = true;
    check(!gen.generate(g, o).success, "Dynamic while accepted");
    o = defaults();
    o.constraints.maxTextureSamples = 0;
    check(!gen.generate(textureGraph(), o).success, "Texture budget ignored");
    o = defaults();
    o.constraints.requiredOutputs["Required"] = Float();
    check(!gen.generate(dataflowGraph(), o).success, "Required output ignored");
    NodeGraph conversions;
    auto cm = conversions.input("Centimeters", Float(3, SemanticTag::UnitCm));
    auto cast = conversions.add(Op::Cast, Float(3, SemanticTag::UnitMeters), {cm});
    conversions.at(cast).inputTypes[0] = Float(3, SemanticTag::UnitMeters);
    conversions.outputs["OutColor"] = cast;
    auto result = gen.generate(conversions, defaults());
    success(result);
    check(result.source.find("0.01") != std::string::npos, "Unit conversion missing");
}
void customContract() {
    auto gen = compiler();
    NodeGraph g;
    auto n = g.add(Op::CustomCode, Float(), {g.input("X")});
    for (auto lang : languages())
        g.at(n).custom.variants[lang] = "return a0 * a0 + 0.125;";
    g.outputs["OutColor"] = n;
    for (auto lang : languages()) {
        auto o = defaults();
        o.language = lang;
        auto r = gen.generate(g, o);
        success(r);
        check(r.source.find("cy_custom_") != std::string::npos, "Custom wrapper absent");
    }
    g.at(n).custom.variants.clear();
    check(!gen.generate(g, defaults()).success, "Missing custom code accepted");
    ShaderFunction f;
    f.id = "lib.square";
    f.name = "externalSquare";
    f.result = Float();
    f.parameters = {Float()};
    for (auto lang : languages())
        f.bodies[lang] = "return a0 * a0;";
    gen.libraries.add(f);
    auto library = g.add(Op::LibraryCall, Float(), {g.input("Y")});
    g.at(library).symbol = f.id;
    g.outputs["OutColor"] = library;
    auto r = gen.generate(g, defaults());
    success(r);
    check(r.source.find("externalSquare") != std::string::npos, "Library call absent");
    NodeRegistry palette;
    gen.libraries.expose(palette);
    check(palette.find("lib.square") != nullptr, "Library not exposed in palette");
}
void subgraphsContract() {
    NodeGraph g;
    auto sub = std::make_shared<NodeGraph>();
    auto input = sub->input("Value");
    sub->outputs["Result"] = sub->add(Op::Multiply, Float(), {input, sub->constant(Value(2))});
    g.subgraphs["Double"] = sub;
    auto n = g.add(Op::Subgraph, Float(), {g.input("X")});
    g.at(n).symbol = "Double";
    g.outputs["OutColor"] = n;
    auto r = compiler().generate(g, defaults());
    success(r);
    check(r.source.find("2.0") != std::string::npos, "Subgraph not inlined");
}
void gradientsContract() {
    auto g = textureGraph();
    g.mode = ExecutionMode::Imperative;
    auto sampled = g.outputs.begin()->second;
    auto output = g.add(Op::Output, Float(4), {sampled});
    g.at(output).symbol = "OutColor";
    auto condition = g.input("Condition", {BaseType::Bool, 1, 1, SemanticTag::None, 0});
    auto branch = g.add(Op::If, Float(), {condition});
    g.at(branch).branches = {output, 0};
    g.entry = branch;
    g.outputs.clear();
    auto gen = compiler();
    auto o = defaults();
    auto r = gen.generate(g, o);
    check(!r.success, "Divergent implicit gradients accepted");
    o.constraints.gradientPolicy = GradientPolicy::ExplicitLevelZero;
    r = gen.generate(g, o);
    success(r);
    check(r.source.find("SampleLevel") != std::string::npos ||
              r.source.find("textureLod") != std::string::npos,
          "Explicit LOD policy missing");
    auto stop = g.add(Op::Break);
    g.at(branch).branches = {stop, 0};
    g.at(branch).next = output;
    PinType integer{BaseType::Int, 1, 1, SemanticTag::None, 0};
    auto index = g.addVariable("Iteration", integer);
    auto loop =
        g.add(Op::ForLoop, integer,
              {g.constant(Value(0), integer), g.constant(Value(4), integer), g.constant(Value(1), integer)});
    g.at(loop).variable = index;
    g.at(loop).branches = {branch};
    g.at(loop).maxIterations = 8;
    g.entry = loop;
    o.constraints.gradientPolicy = GradientPolicy::Reject;
    check(!gen.generate(g, o).success, "Divergent loop exits did not protect subsequent gradients");
}
#ifdef CYNG_HAS_SpecLwc
void lwcContract() {
    auto gen = compiler();
    gen.conversions.add(std::make_shared<LwcConversionRule>());
    NodeGraph g;
    auto a = g.uniform("World", LwcVector3()), b = g.uniform("Camera", LwcVector3());
    g.outputs["OutColor"] = g.add(Op::Subtract, Float(3, SemanticTag::RelativeWorldPosition), {a, b});
    for (auto representation :
         {LwcRepresentation::DoubleFloat, LwcRepresentation::TileOffset, LwcRepresentation::NativeFP64})
        for (auto language : languages()) {
            auto o = defaults();
            o.language = language;
            o.constraints.allowFp64 = representation == LwcRepresentation::NativeFP64;
            o.specs.push_back(std::make_shared<LwcSpec>(LwcSpecConfig{representation}));
            auto r = gen.generate(g, o);
            success(r);
            check(r.source.find("cy_lwc_sub") != std::string::npos, "LWC lowering missing");
            auto plain = gen.generate(dataflowGraph(), o);
            success(plain);
            check(plain.source.find("cy_lwc_") == std::string::npos &&
                      plain.source.find("CyLwc3") == std::string::npos,
                  "Unused LWC helper leaked");
        }
    DoubleFloat3 preciseA{{1000000000.f, 1000000000.f, 1000000000.f}, {.125f, .25f, .5f}},
        preciseB = preciseA;
    preciseB.lo = {0, 0, 0};
    auto delta = subtractRelative(preciseA, preciseB);
    near(delta[0], .125, 0);
    near(delta[1], .25, 0);
    TileOffset3 ta{{1000000, 1000000, 1000000}, {.125f, .25f, .5f}}, tb = ta;
    tb.offset = {0, 0, 0};
    near(subtractRelative(ta, tb)[0], .125, 0);
}
#endif
#ifdef CYNG_HAS_UI
void uiContract() {
    ImGui::CreateContext();
    auto &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1280, 900};
    io.DeltaTime = 1.0f / 60.0f;
    unsigned char *pixels = nullptr;
    int w = 0, h = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    {
        UI::EditorSession session;
        session.graph = dataflowGraph();
        session.generator = compiler();
        session.options = defaults();
        check(session.update(true), "Editor compile missing");
        success(session.generated);
        UI::NullPreviewRenderer renderer;
        auto image = renderer.render(session.generated, session.preview);
        check(image.width == 512, "Null preview dimensions");
        ImGui::NewFrame();
        ImGui::Begin("Headless");
        UI::DrawGraphCanvas(session, {600, 250});
        UI::DrawNodePalette(session, {200, 100});
        UI::DrawInspector(session, {200, 100});
        UI::DrawVariablesPanel(session, {200, 100});
        UI::DrawCustomCodePanel(session, {200, 100});
        UI::DrawGeneratedCodePanel(session, {400, 200});
        UI::DrawPreviewPanel(session, &renderer, {200, 100});
        UI::DrawDiagnosticsPanel(session, {400, 100});
        UI::DrawWorkspace(session, &renderer, {600, 400});
        ImGui::End();
        ImGui::Render();
        check(ImGui::GetDrawData() != nullptr, "No headless draw data");
        session.edit([](NodeGraph &g) { g.name = "Edited"; });
        check(session.undo(), "UI undo failed");
        for (const auto &[id, node] : session.graph.nodes) {
            (void)node;
            session.canvas.selection.push_back(id);
        }
        auto fragment = session.copySelection();
        auto beforePaste = serialize(session.graph);
        auto added = session.paste(fragment);
        check(!added.empty(), "Typed paste created no nodes");
        check(session.undo(), "Paste undo failed");
        check(serialize(session.graph) == beforePaste, "Paste undo did not restore graph");
        NodeGraph solid;
        solid.outputs["OutColor"] = solid.constant(Value{1, 0, 0, 1}, Float(4));
        auto generated = session.generator.generate(solid, session.options);
        UI::SoftwarePreviewRenderer software;
        UI::PreviewRequest request;
        request.width = 4;
        request.height = 4;
        software.render(generated, request);
        check(software.pixels().front() == 0xff0000ffu, "Software preview color");
    }
    ImGui::DestroyContext();
}
#endif
void emitFixtures(const std::filesystem::path &dir) {
    std::filesystem::create_directories(dir);
    auto gen = compiler();
    for (auto language : languages()) {
        std::string name = language == ShaderLanguage::Slang  ? "Slang"
                           : language == ShaderLanguage::Glsl ? "Glsl"
                                                              : "Hlsl";
        auto save = [&](const std::string &kind, const NodeGraph &graph, GenerationOptions options) {
            options.language = language;
            auto r = gen.generate(graph, options);
            success(r);
            std::ofstream file(dir / (name + "_" + kind +
                                      (options.backend.stage == ShaderStage::Compute ? ".comp" : ".frag")));
            file << r.source;
            check(bool(file), "Fixture write failed");
        };
        for (const auto &kind : {std::string("dataflow"), std::string("imperative"), std::string("compute"),
                                 std::string("texture")}) {
            auto graph = kind == "dataflow"  ? dataflowGraph()
                         : kind == "texture" ? textureGraph()
                                             : imperativeGraph();
            auto o = defaults();
            o.language = language;
            if (kind == "compute")
                o.backend.stage = ShaderStage::Compute;
            auto r = gen.generate(graph, o);
            success(r);
            std::ofstream file(dir / (name + "_" + kind + (kind == "compute" ? ".comp" : ".frag")));
            file << r.source;
            check(bool(file), "Could not write shader fixture");
        }
        NodeGraph custom;
        auto code = custom.add(Op::CustomCode, Float(3), {custom.input("Position", Float(3))});
        custom.at(code).custom.variants[language] = "return sin(a0) * 0.5 + 0.5;";
        custom.outputs["OutColor"] = code;
        save("custom", custom, defaults());
        // Audit fixture, unoptimized so that every construct reaches the compiler: negated negative
        // literal, bool-vector logic and Select, component-wise matrix product, row-major Construct.
        NodeGraph audit;
        auto uv = audit.input("UV", Float(2));
        auto half = audit.constant(Value{0.5, 0.5}, Float(2));
        PinType b2{BaseType::Bool, 2, 1};
        auto lower = audit.add(Op::Less, b2, {uv, half}), upper = audit.add(Op::Greater, b2, {uv, half});
        auto both = audit.add(Op::And, b2, {lower, audit.add(Op::Not, b2, {upper})});
        auto either = audit.add(Op::Or, b2, {both, upper});
        audit.outputs["Mask"] = audit.add(Op::Select, Float(2), {either, uv, half});
        audit.outputs["Neg"] = audit.add(Op::Negate, Float(), {audit.constant(Value(-2))});
        PinType m3{BaseType::Float, 3, 3};
        auto row = audit.input("Row", Float(3));
        auto built = audit.add(Op::Construct, m3, {row, row, row});
        auto product = audit.add(Op::Multiply, m3, {audit.uniform("Basis", m3), built});
        audit.outputs["OutColor"] = audit.add(Op::MatrixMultiply, Float(3), {product, row});
        auto debug = defaults();
        debug.optimization.profile = OptimizationProfile::O0_Debug;
        save("audit", audit, debug);
        auto effects = imperativeGraph();
        auto image = effects.uniform("StorageImage", {BaseType::RWTexture2D, 1, 1, SemanticTag::None, 0});
        auto counters = effects.uniform("Counters", {BaseType::Buffer, 1, 1, SemanticTag::None, 0});
        PinType uintType{BaseType::UInt, 1, 1, SemanticTag::None, 0};
        auto coordinate = effects.constant(Value{0, 0}, Float(2));
        auto store = effects.add(Op::ImageStore, Float(),
                                 {image, coordinate, effects.constant(Value{1, 0, 0, 1}, Float(4))});
        auto atomic = effects.add(
            Op::AtomicAdd, uintType,
            {counters, effects.constant(Value(0), uintType), effects.constant(Value(1), uintType)});
        auto barrier = effects.add(Op::Barrier);
        effects.at(store).next = atomic;
        effects.at(atomic).next = barrier;
        auto tail = effects.entry;
        while (effects.at(tail).next)
            tail = effects.at(tail).next;
        effects.at(tail).next = store;
        auto computeOptions = defaults();
        computeOptions.backend.stage = ShaderStage::Compute;
        save("effects", effects, computeOptions);
#ifdef CYNG_HAS_SpecLwc
        NodeGraph lwc;
        auto world = lwc.uniform("World", LwcVector3()), camera = lwc.uniform("Camera", LwcVector3());
        lwc.outputs["OutColor"] =
            lwc.add(Op::Subtract, Float(3, SemanticTag::RelativeWorldPosition), {world, camera});
        int repr = 0;
        for (auto representation :
             {LwcRepresentation::DoubleFloat, LwcRepresentation::TileOffset, LwcRepresentation::NativeFP64}) {
            auto o = defaults();
            o.constraints.allowFp64 = representation == LwcRepresentation::NativeFP64;
            o.specs.push_back(std::make_shared<LwcSpec>(LwcSpecConfig{representation}));
            save("lwc" + std::to_string(repr++), lwc, o);
        }
#endif
        if (language == ShaderLanguage::Glsl) {
            auto o = defaults();
            o.backend.glslFlavor = GlslFlavor::OpenGL330;
            save("gl330", textureGraph(), o);
        }
    }
}
#endif
int main(int argc, char **argv) {
    try {
        check(argc >= 2, "Contract name required");
        std::map<std::string, std::function<void()>> tests{{"Core", core}};
#ifdef CYNG_HAS_Generator
        tests.insert({{"IR", irContract},
                      {"Optimizer", optimizerContract},
                      {"Preshader", preshaderContract},
                      {"Constraints", constraintsContract},
                      {"CustomCode", customContract},
                      {"Subgraphs", subgraphsContract},
                      {"Gradients", gradientsContract}});
        if (std::string(argv[1]) == "EmitFixtures") {
            check(argc == 3, "Fixture directory missing");
            emitFixtures(argv[2]);
            return 0;
        }
        tests["Slang"] = [] { backendContract(ShaderLanguage::Slang); };
        tests["Glsl"] = [] { backendContract(ShaderLanguage::Glsl); };
        tests["Hlsl"] = [] { backendContract(ShaderLanguage::Hlsl); };
#ifdef CYNG_HAS_SpecLwc
        tests["SpecLwc"] = lwcContract;
#endif
#ifdef CYNG_HAS_LibStandard
        tests["LibStandard"] = [] {
            NodeRegistry r;
            registerStandardLibrary(r);
            auto p = r.palette({});
            check(p.size() > 60, "Incomplete node catalogue");
            GraphConstraintProfile c;
            c.allowCustomCodeNodes = false;
            check(r.palette(c).size() < p.size(), "Palette constraints ignored");
        };
#endif
#ifdef CYNG_HAS_Contexts
        tests["Contexts"] = [] {
            ContextRegistry r;
            registerBuiltinContexts(r);
            check(r.find("Material")->previewKind() == PreviewKind::Mesh3D, "Material preview");
            check(r.find("UI")->previewKind() == PreviewKind::Frame2D, "UI preview");
            check(r.find("Compute")->stage() == ShaderStage::Compute, "Compute stage");
        };
#endif
#ifdef CYNG_HAS_UI
        tests["UI"] = uiContract;
#endif
#ifdef CYNG_HAS_ConverterBridge
        tests["ConverterBridge"] = [] {
            bool rejected = false;
            try {
                ConverterBridge bridge(nullptr);
            } catch (const std::invalid_argument &) {
                rejected = true;
            }
            check(rejected, "Null converter accepted");
            auto native = std::make_shared<CyShaderConverter::ShaderConverter>();
            auto bridge = std::make_shared<ConverterBridge>(native);
            if (CyShaderConverter::ShaderConverter::Backends().glslang &&
                CyShaderConverter::ShaderConverter::Backends().spirvCross) {
                auto gen = compiler();
                gen.converter = bridge;
                NodeGraph graph;
                auto x = graph.input("X");
                auto n = graph.add(Op::CustomCode, Float(), {x});
                graph.at(n).custom.variants[ShaderLanguage::Glsl] = "return sin(a0) * a0 + 0.125;";
                graph.outputs["OutColor"] = n;
                auto o = defaults();
                o.language = ShaderLanguage::Hlsl;
                auto r = gen.generate(graph, o);
                success(r);
                check(r.source.find("cy_custom_") != std::string::npos, "Callable transpilation missing");
                check(bridge->cacheSize() == 1, "Transpilation not cached");
                success(gen.generate(graph, o));
                check(bridge->cacheSize() == 1, "Cache duplicated entry");
                // Arguments that cannot be plain one-location varyings (matrices, bools, ints after a
                // matrix) must still produce a live, convertible callable in every direction.
                NodeGraph typed;
                auto m = typed.uniform("M", PinType{BaseType::Float, 3, 3});
                auto flag = typed.uniform("Flag", PinType{BaseType::Bool});
                auto count = typed.uniform("Count", PinType{BaseType::Int});
                auto v = typed.input("V", Float(3));
                auto c = typed.add(Op::CustomCode, Float(3), {m, flag, count, v});
                auto &variants = typed.at(c).custom.variants;
                for (auto [from, body] :
                     {std::pair{ShaderLanguage::Glsl, std::string("return a1 ? a0 * a3 : a3 * float(a2);")},
                      std::pair{ShaderLanguage::Hlsl,
                                std::string("return a1 ? mul(a0, a3) : a3 * float(a2);")}}) {
                    variants.clear();
                    variants[from] = body;
                    typed.outputs["OutColor"] = c;
                    for (auto to : {ShaderLanguage::Glsl, ShaderLanguage::Hlsl}) {
                        if (to == from)
                            continue;
                        auto to2 = defaults();
                        to2.language = to;
                        auto typedResult = gen.generate(typed, to2);
                        success(typedResult);
                        check(typedResult.source.find("cy_custom_") != std::string::npos,
                              "Typed callable transpilation missing");
                        // The complete shader embedding the converted helper must compile.
                        CyShaderConverter::ConvertOptions verify;
                        verify.sourceLanguage = to == ShaderLanguage::Glsl
                                                    ? CyShaderConverter::ShaderLanguage::Glsl
                                                    : CyShaderConverter::ShaderLanguage::Hlsl;
                        verify.targetLanguage = CyShaderConverter::ShaderLanguage::Glsl;
                        verify.stage = CyShaderConverter::ShaderStage::Fragment;
                        verify.entryPoint = to2.backend.entryPoint;
                        verify.emitReflection = false;
                        auto compiled = native->Convert(typedResult.source, verify);
                        for (const auto &d : compiled.diagnostics)
                            std::cerr << d.message << '\n';
                        check(compiled.success, "Generated shader with converted helper does not compile");
                    }
                }
            }
        };
#endif
#endif
        tests.at(argv[1])();
        std::cout << argv[1] << ": PASS\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
