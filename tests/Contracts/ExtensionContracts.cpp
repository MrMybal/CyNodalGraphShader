#include "../TestSupport.h"

namespace {
class CentimeterRule final : public ITypeConversionRule {
  public:
    std::vector<ConversionStep> candidates(PinType source, PinType destination) const override {
        (void)destination;
        if (source.semantic != SemanticTag::Custom)
            return {};
        source.semantic = SemanticTag::UnitCm;
        return {{source, "host_centimeters"}};
    }
};
class HostPass final : public ISpecialLoweringPass {
    bool before;
    std::shared_ptr<std::vector<int>> visits;

  public:
    HostPass(bool pre, std::shared_ptr<std::vector<int>> v) : before(pre), visits(std::move(v)) {}
    void run(IrModule &module, std::vector<Diagnostic> &diagnostics) const override {
        visits->push_back(before ? 1 : 2);
        if (before) {
            for (auto &i : module.instructions)
                if (i.op == Op::Sin)
                    i.op = Op::Cos;
        } else
            diagnostics.push_back(
                {Severity::Info, "host-pass", "Host post-optimization pass executed", 0, 0});
    }
};
class HostSpec final : public ICodegenSpec {
  public:
    std::shared_ptr<std::vector<int>> visits = std::make_shared<std::vector<int>>();
    std::string operation(const Instruction &instruction, std::span<const std::string> args,
                          ShaderLanguage) const override {
        return instruction.op == Op::Conversion && instruction.symbol == "host_centimeters"
                   ? "(" + args[0] + " * 2.0)"
                   : "";
    }
    std::string preamble(const IrModule &, ShaderLanguage) const override {
        return "// Host preamble\n";
    }
    std::string shaderTemplate(ShaderLanguage) const override {
        return "// Host template\n{{preamble}}\n{{declarations}}\n{{function}}\n{{entry}}\n";
    }
    ResourceBinding binding(ResourceBinding b, ShaderLanguage) const override {
        b.binding += 7;
        b.set = 3;
        return b;
    }
    std::vector<std::shared_ptr<ISpecialLoweringPass>> passes(PassPhase phase) const override {
        return {std::make_shared<HostPass>(phase == PassPhase::BeforeOptimization, visits)};
    }
};
} // namespace
int main() {
    try {
        auto gen = compiler();
        gen.conversions.add(std::make_shared<CentimeterRule>());
        check(!gen.conversions.find(Float(1, SemanticTag::Custom), Float(1, SemanticTag::UnitMeters), 1),
              "Conversion hop limit ignored");
        auto path = gen.conversions.find(Float(1, SemanticTag::Custom), Float(1, SemanticTag::UnitMeters));
        check(path && path->size() == 2, "Extensible two-hop conversion missing");
        NodeGraph graph;
        auto input = graph.input("HostDistance", Float(1, SemanticTag::Custom));
        auto wave = graph.add(Op::Sin, Float(), {input});
        graph.at(wave).inputTypes[0] = Float(1, SemanticTag::UnitMeters);
        auto gain = graph.uniform("Gain");
        graph.outputs["OutColor"] = graph.add(Op::Multiply, Float(), {wave, gain});
        for (auto language : languages()) {
            auto spec = std::make_shared<HostSpec>();
            auto options = defaults();
            options.language = language;
            options.specs.push_back(spec);
            auto shader = gen.generate(graph, options);
            success(shader);
            check(*spec->visits == std::vector<int>{1, 2}, "Host pass ordering changed");
            check(shader.source.starts_with("// Host template"), "Source template missing");
            check(shader.source.find("cos(") != std::string::npos &&
                      shader.source.find("0.01") != std::string::npos,
                  "Host lowering/conversion missing");
            check(shader.bindings.front().binding == 7 && shader.bindings.front().set == 3,
                  "Binding policy ignored");
            check(shader.uniformTypes.contains("Gain"), "Uniform reflection missing");
        }
        ShaderLibraryRegistry registry;
        registry.loadDescriptor(
            R"({"functions":[{"id":"host.identity","name":"hostIdentity","result":[4,1,1,0,"0"],"parameters":[[4,1,1,0,"0"]],"dependencies":{"slang":"import host_math;","glsl":"#include \"host_math.glsl\"","hlsl":"#include \"host_math.hlsl\""}}]})");
        check(registry.find("host.identity") != nullptr, "Library descriptor missing");
        std::cout << "Conversion/spec/pass/template/binding contracts: PASS\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
