#include <CyNodalGraphShader/Specs/LwcSpec.h>
#include <functional>
#include <iomanip>
#include <sstream>

namespace CyNodalGraphShader {
bool LwcSpec::requiresFp64(const IrModule &m) const {
    return config_.representation == LwcRepresentation::NativeFP64 &&
           std::any_of(m.instructions.begin(), m.instructions.end(), [](const Instruction &i) {
               return i.live && i.type.semantic == SemanticTag::WorldPositionLWC;
           });
}
std::array<double, 3> subtractRelative(DoubleFloat3 a, DoubleFloat3 b) {
    std::array<double, 3> out{};
    for (unsigned j = 0; j < 3; ++j)
        out[j] = (double(a.hi[j]) - b.hi[j]) + (double(a.lo[j]) - b.lo[j]);
    return out;
}
std::array<double, 3> subtractRelative(TileOffset3 a, TileOffset3 b, double tileSize) {
    std::array<double, 3> out{};
    for (unsigned j = 0; j < 3; ++j)
        out[j] = (double(a.tile[j]) - double(b.tile[j])) * tileSize + (double(a.offset[j]) - b.offset[j]);
    return out;
}
std::vector<ConversionStep> LwcConversionRule::candidates(PinType a, PinType b) const {
    if (a.semantic == SemanticTag::WorldPositionLWC && b == Float(3, SemanticTag::RelativeWorldPosition))
        return {{b, "lwc_relative"}};
    return {};
}
namespace {
class LowerLwc final : public ISpecialLoweringPass {
    LwcSpecConfig config;

  public:
    explicit LowerLwc(LwcSpecConfig c) : config(c) {}
    void run(IrModule &m, std::vector<Diagnostic> &diagnostics) const override {
        std::function<void(IrBlock &)> walk = [&](IrBlock &block) {
            std::vector<IrStatement> out;
            for (auto &s : block.statements) {
                if (s.kind == StatementKind::Value) {
                    auto id = s.value;
                    auto i = m.at(id);
                    auto lwc = [&](std::size_t n) {
                        return n < i.args.size() &&
                               m.at(i.args[n]).type.semantic == SemanticTag::WorldPositionLWC;
                    };
                    if (i.op == Op::Subtract && lwc(0) && lwc(1)) {
                        m.at(id).op = Op::LwcSubtract;
                        if (i.type.base != BaseType::Float || i.type.rows != 3)
                            diagnostics.push_back({Severity::Error, "lwc-result",
                                                   "LWC subtraction must produce relative float3", i.source,
                                                   0});
                    }
                    if (i.op == Op::Add && lwc(0) && !lwc(1))
                        m.at(id).op = Op::LwcAddOffset;
                    if (i.op == Op::Conversion && i.symbol == "lwc_relative") {
                        Instruction origin;
                        origin.op = Op::Uniform;
                        origin.type = LwcVector3();
                        origin.symbol = "ViewOriginLWC";
                        origin.frequency = Frequency::Uniform;
                        auto value = m.add(origin);
                        IrStatement def;
                        def.value = value;
                        out.push_back(def);
                        m.at(id).op = Op::LwcToRelative;
                        m.at(id).args.push_back(value);
                    }
                    if (config.representation == LwcRepresentation::NativeFP64 && lwc(0))
                        m.at(id).frequency = Frequency::Pixel;
                }
                for (auto &r : s.regions)
                    walk(r);
                out.push_back(std::move(s));
            }
            block.statements = std::move(out);
        };
        walk(m.body);
    }
};
} // namespace
std::vector<std::shared_ptr<ISpecialLoweringPass>> LwcSpec::passes(PassPhase p) const {
    return p == PassPhase::BeforeOptimization
               ? std::vector<std::shared_ptr<ISpecialLoweringPass>>{std::make_shared<LowerLwc>(config_)}
               : std::vector<std::shared_ptr<ISpecialLoweringPass>>{};
}
std::string LwcSpec::typeName(PinType t, ShaderLanguage language) const {
    if (t.semantic != SemanticTag::WorldPositionLWC)
        return {};
    return config_.representation == LwcRepresentation::NativeFP64
               ? (language == ShaderLanguage::Glsl ? "dvec3" : "double3")
               : "CyLwc3";
}
std::string LwcSpec::zeroValue(PinType t, ShaderLanguage language) const {
    if (t.semantic != SemanticTag::WorldPositionLWC)
        return {};
    if (config_.representation == LwcRepresentation::NativeFP64)
        return language == ShaderLanguage::Glsl ? "dvec3(0.0lf)" : "double3(0.0L, 0.0L, 0.0L)";
    if (language != ShaderLanguage::Glsl)
        return "(CyLwc3)0";
    return config_.representation == LwcRepresentation::DoubleFloat ? "CyLwc3(vec3(0.0), vec3(0.0))"
                                                                    : "CyLwc3(ivec3(0), vec3(0.0))";
}
std::string LwcSpec::preamble(const IrModule &m, ShaderLanguage language) const {
    bool used = false, subtract = false, add = false;
    for (const auto &i : m.instructions)
        if (i.live) {
            used = used || i.type.semantic == SemanticTag::WorldPositionLWC;
            subtract = subtract || i.op == Op::LwcSubtract || i.op == Op::LwcToRelative;
            add = add || i.op == Op::LwcAddOffset;
        }
    if (!used)
        return {};
    bool gl = language == ShaderLanguage::Glsl;
    auto f = std::string(gl ? "vec3" : "float3"), d = std::string(gl ? "dvec3" : "double3"),
         iv = std::string(gl ? "ivec3" : "int3");
    std::string out;
    if (config_.representation == LwcRepresentation::NativeFP64) {
        if (subtract)
            out += f + " cy_lwc_sub(" + d + " a, " + d + " b) { return " + f + "(a - b); }\n";
        if (add)
            out += d + " cy_lwc_add(" + d + " a, " + f + " b) { return a + " + d + "(b); }\n";
        return out;
    }
    if (config_.representation == LwcRepresentation::DoubleFloat) {
        out = "struct CyLwc3 { " + f + " hi; " + f + " lo; };\n";
        if (subtract)
            out += f + " cy_lwc_sub(CyLwc3 a, CyLwc3 b) { return (a.hi - b.hi) + (a.lo - b.lo); }\n";
        if (add)
            out += "CyLwc3 cy_lwc_add(CyLwc3 a, " + f + " delta) { CyLwc3 r; " + f + " s = a.hi + delta; " +
                   f + " v = s - a.hi; " + f +
                   " e = (a.hi - (s - v)) + (delta - v) + a.lo; r.hi = s + e; r.lo = e - (r.hi - s); return "
                   "r; }\n";
    } else {
        std::ostringstream tile;
        tile << std::setprecision(17) << config_.tileSize;
        out = "struct CyLwc3 { " + iv + " tile; " + f + " offset; };\n";
        if (subtract)
            out += f + " cy_lwc_sub(CyLwc3 a, CyLwc3 b) { return " + f + "(a.tile - b.tile) * " + tile.str() +
                   " + (a.offset - b.offset); }\n";
        if (add)
            out += "CyLwc3 cy_lwc_add(CyLwc3 a, " + f + " delta) { a.offset += delta; return a; }\n";
    }
    return out;
}
std::string LwcSpec::operation(const Instruction &i, std::span<const std::string> a, ShaderLanguage) const {
    if (i.op == Op::LwcSubtract || i.op == Op::LwcToRelative)
        return "cy_lwc_sub(" + a[0] + ", " + a[1] + ")";
    if (i.op == Op::LwcAddOffset)
        return "cy_lwc_add(" + a[0] + ", " + a[1] + ")";
    return {};
}
} // namespace CyNodalGraphShader
