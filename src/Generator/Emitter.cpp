#include <CyNodalGraphShader/Generator/Backend.h>
#include <cmath>
#include <functional>
#include <iomanip>
#include <set>
#include <sstream>
#include <unordered_map>

namespace CyNodalGraphShader {
namespace {
class Emitter {
    ShaderLanguage language;
    const IrModule &m;
    BackendOptions options;
    std::span<const std::shared_ptr<ICodegenSpec>> specs;
    const ShaderLibraryRegistry *libraries;
    ICodeConverter *converter;
    std::span<const VertexHoist> hoists;
    EmissionResult result;
    std::vector<unsigned> uses;
    std::map<std::string, PinType> inputs, uniforms, resources;
    std::map<ValueId, std::string> hoisted;
    std::set<ValueId> fragmentNeeded;
    std::string helpers;
    bool glsl() const {
        return language == ShaderLanguage::Glsl;
    }
    bool slang() const {
        return language == ShaderLanguage::Slang;
    }
    bool vulkan() const {
        return options.glslFlavor == GlslFlavor::Vulkan450 || options.glslFlavor == GlslFlavor::Vulkan460;
    }
    std::string type(PinType t) const {
        for (const auto &spec : specs) {
            auto name = spec->typeName(t, language);
            if (!name.empty())
                return name;
        }
        std::string scalar;
        switch (t.base) {
        case BaseType::Bool:
            scalar = "bool";
            break;
        case BaseType::Int:
            scalar = "int";
            break;
        case BaseType::UInt:
            scalar = "uint";
            break;
        case BaseType::Half:
            scalar = glsl() ? "float" : "half";
            break;
        case BaseType::Float:
            scalar = "float";
            break;
        case BaseType::Double:
            scalar = "double";
            break;
        case BaseType::Texture2D:
            return glsl() ? (vulkan() ? "texture2D" : "sampler2D") : "Texture2D<float4>";
        case BaseType::TextureCube:
            return glsl() ? (vulkan() ? "textureCube" : "samplerCube") : "TextureCube<float4>";
        case BaseType::Sampler:
            return glsl() ? "sampler" : "SamplerState";
        case BaseType::RWTexture2D:
            return glsl() ? "image2D" : "RWTexture2D<float4>";
        case BaseType::Buffer:
            return glsl() ? "uint" : "RWStructuredBuffer<uint>";
        default:
            throw std::runtime_error("A codegen spec must name the custom/struct type");
        }
        if (t.cols > 1) {
            if (glsl()) {
                std::string prefix = t.base == BaseType::Double ? "dmat" : "mat";
                return prefix + std::to_string(t.cols) +
                       (t.rows == t.cols ? "" : "x" + std::to_string(t.rows));
            }
            return scalar + std::to_string(t.rows) + "x" + std::to_string(t.cols);
        }
        if (t.rows > 1) {
            if (!glsl())
                return scalar + std::to_string(t.rows);
            std::string prefix = t.base == BaseType::Bool     ? "bvec"
                                 : t.base == BaseType::Int    ? "ivec"
                                 : t.base == BaseType::UInt   ? "uvec"
                                 : t.base == BaseType::Double ? "dvec"
                                                              : "vec";
            return prefix + std::to_string(t.rows);
        }
        return scalar;
    }
    std::string number(double v, BaseType base) const {
        if (!std::isfinite(v))
            throw std::runtime_error("Nonfinite shader constant");
        if (base == BaseType::Bool)
            return v != 0 ? "true" : "false";
        std::ostringstream s;
        if (base == BaseType::Int) {
            s << static_cast<std::int32_t>(v);
            return s.str();
        }
        if (base == BaseType::UInt) {
            s << static_cast<std::uint32_t>(v) << 'u';
            return s.str();
        }
        s << std::setprecision(base == BaseType::Double ? 17 : 9) << v;
        auto text = s.str();
        if (text.find_first_of(".eE") == std::string::npos)
            text += ".0";
        if (base == BaseType::Double)
            text += glsl() ? "lf" : "L";
        return text;
    }
    std::string literal(const Value &v, PinType t) const {
        if (t.lanes() == 1)
            return number(v.data[0], t.base);
        std::string out = type(t) + "(";
        for (std::size_t j = 0; j < t.lanes(); ++j) {
            if (j)
                out += ", ";
            auto index = glsl() && t.cols > 1 ? (j % t.rows) * t.cols + j / t.rows : j;
            out += number(v.at(index), t.base);
        }
        return out + ")";
    }
    std::string uniformName(const std::string &name) const {
        return language == ShaderLanguage::Hlsl ? name : "cy_uniforms." + name;
    }
    bool inlineValue(const Instruction &i) const {
        if (i.op == Op::Constant || i.op == Op::Uniform || i.op == Op::Input)
            return true;
        if (!options.inlineSingleUse || uses[i.id] != 1 || !i.pure || i.op == Op::GetVar)
            return false;
        return i.op == Op::Add || i.op == Op::Subtract || i.op == Op::Multiply || i.op == Op::Negate ||
               i.op == Op::Swizzle || i.op == Op::Cast;
    }
    std::string ref(ValueId id) {
        if (hoisted.contains(id))
            return "cy_in." + hoisted.at(id);
        const auto &i = m.at(id);
        if (inlineValue(i))
            return expression(i);
        return "cy_v" + std::to_string(id);
    }
    std::string call(const std::string &name, const std::vector<std::string> &args) const {
        std::string out = name + "(";
        for (std::size_t j = 0; j < args.size(); ++j) {
            if (j)
                out += ", ";
            out += args[j];
        }
        return out + ")";
    }
    std::string expression(const Instruction &i) {
        std::vector<std::string> a;
        for (auto arg : i.args)
            a.push_back(ref(arg));
        for (const auto &spec : specs) {
            auto text = spec->operation(i, a, language);
            if (!text.empty())
                return text;
        }
        auto binary = [&](const char *op) { return "(" + a.at(0) + " " + op + " " + a.at(1) + ")"; };
        auto argType = [&](std::size_t k) { return m.at(i.args.at(k)).type; };
        // GLSL has no vector `?:`, `&&`, `||` or `!`: use the component-wise built-ins instead.
        auto glslBoolVector = glsl() && i.type.base == BaseType::Bool && i.type.rows > 1 && i.type.cols == 1;
        auto boolMask = [&](const char *op) {
            auto u = "uvec" + std::to_string(i.type.rows);
            return "notEqual(" + u + "(" + a.at(0) + ") " + op + " " + u + "(" + a.at(1) + "), " + u +
                   "(0u))";
        };
        switch (i.op) {
        case Op::Constant:
            return literal(i.literal, i.type);
        case Op::Input:
            return i.type.numeric() || i.type.base == BaseType::Custom || i.type.base == BaseType::Struct
                       ? "cy_in." + i.symbol
                       : i.symbol;
        case Op::Uniform:
            return i.type.numeric() || i.type.base == BaseType::Custom || i.type.base == BaseType::Struct
                       ? uniformName(i.symbol)
                       : i.symbol;
        case Op::GetVar:
            return "cy_var" + std::to_string(i.variable);
        case Op::Add:
            return binary("+");
        case Op::Subtract:
            return binary("-");
        case Op::Multiply:
            // Op::Multiply is component-wise (HLSL `*`, CPU folding); GLSL `*` on matrices is a product.
            if (glsl() && i.args.size() == 2 && argType(0).cols > 1 && argType(1).cols > 1)
                return call("matrixCompMult", a);
            return binary("*");
        case Op::Divide:
            return binary("/");
        case Op::Less:
            return glsl() && i.type.rows > 1 ? call("lessThan", a) : binary("<");
        case Op::Greater:
            return glsl() && i.type.rows > 1 ? call("greaterThan", a) : binary(">");
        case Op::Equal:
            return glsl() && i.type.rows > 1 ? call("equal", a) : binary("==");
        case Op::And:
            return glslBoolVector ? boolMask("&") : binary("&&");
        case Op::Or:
            return glslBoolVector ? boolMask("|") : binary("||");
        case Op::BitAnd:
            return binary("&");
        case Op::BitOr:
            return binary("|");
        case Op::BitXor:
            return binary("^");
        case Op::ShiftLeft:
            return binary("<<");
        case Op::Negate:
            return "(-(" + a.at(0) + "))"; // a negative literal operand must not form `--`
        case Op::Not:
            return glslBoolVector ? call("not", a) : "(!" + a.at(0) + ")";
        case Op::Select:
            if (glsl() && argType(0).rows > 1) // mix(false-value, true-value, bvec) selects per component
                return call("mix", {a.at(2), a.at(1), a.at(0)});
            if (slang() && argType(0).rows > 1) // Slang rejects the non-short-circuiting vector `?:`
                return call("select", a);
            return "(" + a.at(0) + " ? " + a.at(1) + " : " + a.at(2) + ")";
        case Op::Cast: {
            const auto &from = m.at(i.args.at(0)).type;
            if (from.rows > i.type.rows && i.type.cols == 1)
                a[0] += "." + std::string("xyzw").substr(0, i.type.rows);
            return call(type(i.type), a);
        }
        case Op::Construct:
            // Values are row-major (HLSL order); GLSL constructors fill columns. Build the transposed
            // matrix from the same components, then transpose it.
            if (glsl() && i.type.cols > 1 && std::all_of(i.args.begin(), i.args.end(), [&](ValueId v) {
                    return m.at(v).type.cols == 1;
                })) {
                auto transposed = i.type;
                std::swap(transposed.rows, transposed.cols);
                return "transpose(" + call(type(transposed), a) + ")";
            }
            return call(type(i.type), a);
        case Op::Swizzle:
            if (i.symbol.empty() || i.symbol.find_first_not_of("xyzw") != std::string::npos)
                throw std::runtime_error("Invalid swizzle");
            return "(" + a.at(0) + ")." + i.symbol;
        case Op::Sin:
            return call("sin", a);
        case Op::Cos:
            return call("cos", a);
        case Op::Tan:
            return call("tan", a);
        case Op::Abs:
            return call("abs", a);
        case Op::Floor:
            return call("floor", a);
        case Op::Ceil:
            return call("ceil", a);
        case Op::Fract:
            return call(glsl() ? "fract" : "frac", a);
        case Op::Sqrt:
            return call("sqrt", a);
        case Op::Rsqrt:
            return call(glsl() ? "inversesqrt" : "rsqrt", a);
        case Op::Exp:
            return call("exp", a);
        case Op::Log:
            return call("log", a);
        case Op::Pow:
            return call("pow", a);
        case Op::Min:
            return call("min", a);
        case Op::Max:
            return call("max", a);
        case Op::Clamp:
            return call("clamp", a);
        case Op::Saturate:
            if (glsl()) {
                a.push_back("0.0");
                a.push_back("1.0");
                return call("clamp", a);
            }
            return call("saturate", a);
        case Op::Lerp:
            return call(glsl() ? "mix" : "lerp", a);
        case Op::Dot:
            return call("dot", a);
        case Op::Cross:
            return call("cross", a);
        case Op::Length:
            return call("length", a);
        case Op::Normalize:
            return call("normalize", a);
        case Op::Fma:
            // GLSL fma needs version 400 and floating-point operands.
            if (glsl() && (options.glslFlavor == GlslFlavor::OpenGL330 ||
                           (i.type.base != BaseType::Float && i.type.base != BaseType::Double)))
                return "(" + a.at(0) + " * " + a.at(1) + " + " + a.at(2) + ")";
            return call(glsl() ? "fma" : "mad", a);
        case Op::MatrixMultiply:
            return glsl() ? binary("*") : call("mul", a);
        case Op::Ddx:
            return call(glsl() ? "dFdx" : "ddx", a);
        case Op::Ddy:
            return call(glsl() ? "dFdy" : "ddy", a);
        case Op::Sample:
        case Op::SampleLevel:
        case Op::SampleGrad: {
            if (a.size() < 3)
                throw std::runtime_error("Texture sample needs texture, sampler and coordinates");
            if (i.op == Op::SampleLevel && a.size() == 3)
                a.push_back("0.0");
            if (glsl()) {
                std::string texture = a[0];
                if (vulkan())
                    texture =
                        (m.at(i.args[0]).type.base == BaseType::TextureCube ? "samplerCube(" : "sampler2D(") +
                        a[0] + ", " + a[1] + ")";
                std::vector<std::string> args{texture};
                args.insert(args.end(), a.begin() + 2, a.end());
                return call(i.op == Op::Sample        ? "texture"
                            : i.op == Op::SampleLevel ? "textureLod"
                                                      : "textureGrad",
                            args);
            }
            std::vector<std::string> args(a.begin() + 1, a.end());
            return call(a[0] + (i.op == Op::Sample        ? ".Sample"
                                : i.op == Op::SampleLevel ? ".SampleLevel"
                                                          : ".SampleGrad"),
                        args);
        }
        case Op::CustomCode:
            return call("cy_custom_" + std::to_string(i.id), a);
        case Op::LibraryCall: {
            auto *f = libraries ? libraries->find(i.symbol) : nullptr;
            if (!f)
                throw std::runtime_error("Unknown shader library function: " + i.symbol);
            return call(f->name, a);
        }
        case Op::Conversion: {
            if (i.symbol == "cm_to_m")
                return "(" + a.at(0) + " * 0.01)";
            if (i.symbol == "m_to_cm")
                return "(" + a.at(0) + " * 100.0)";
            if (i.symbol == "deg_to_rad")
                return "(" + a.at(0) + " * 0.017453292519943295)";
            if (i.symbol == "rad_to_deg")
                return "(" + a.at(0) + " * 57.29577951308232)";
            return call("cy_" + i.symbol, a);
        }
        default:
            throw std::runtime_error("No backend lowering for " + opName(i.op));
        }
    }
    std::string indent(unsigned depth) const {
        return std::string(depth * 4, ' ');
    }
    std::string block(const IrBlock &b, unsigned depth) {
        std::string out;
        auto line = [&](const std::string &text) { out += indent(depth) + text + "\n"; };
        for (const auto &s : b.statements) {
            if (s.kind == StatementKind::Value) {
                const auto &i = m.at(s.value);
                if (!i.live || hoisted.contains(i.id) || !fragmentNeeded.contains(i.id) || inlineValue(i))
                    continue;
                line(type(i.type) + " cy_v" + std::to_string(i.id) + " = " + expression(i) + ";");
                continue;
            }
            switch (s.kind) {
            case StatementKind::SetVar:
                line("cy_var" + std::to_string(s.variable) + " = " + ref(s.value) + ";");
                break;
            case StatementKind::Output:
                line((s.symbol == "cy_loop_condition" ? "cy_loop_condition" : "cy_out." + s.symbol) + " = " +
                     ref(s.value) + ";");
                break;
            case StatementKind::If:
                line("if (" + ref(s.value) + ") {");
                out += block(s.regions.at(0), depth + 1);
                line("} else {");
                out += block(s.regions.at(1), depth + 1);
                line("}");
                break;
            case StatementKind::Switch:
                line("switch (" + ref(s.value) + ") {");
                for (std::size_t j = 0; j < s.regions.size(); ++j) {
                    line(j < s.labels.size() ? "case " + std::to_string(s.labels[j]) + ": {" : "default: {");
                    out += block(s.regions[j], depth + 1);
                    line("    break;");
                    line("}");
                }
                line("}");
                break;
            case StatementKind::ForLoop: {
                auto v = "cy_var" + std::to_string(s.variable), count = "cy_count" + std::to_string(s.source);
                auto start = ref(s.args.at(0)), end = ref(s.args.at(1)), step = ref(s.args.at(2));
                line(v + " = " + start + ";");
                if (!glsl())
                    line(s.unroll ? "[unroll]" : "[loop]");
                line("for (uint " + count + " = 0u; " + count + " < " + std::to_string(s.maxIterations) +
                     "u && ((" + step + " > 0) ? (" + v + " < " + end + ") : ((" + step + " < 0) && (" + v +
                     " > " + end + "))); ++" + count + ", " + v + " += " + step + ") {");
                out += block(s.regions.at(0), depth + 1);
                line("}");
                break;
            }
            case StatementKind::WhileLoop: {
                auto count = "cy_count" + std::to_string(s.source);
                if (!glsl())
                    line("[loop]");
                line("for (uint " + count + " = 0u; " + count + " < " + std::to_string(s.maxIterations) +
                     "u; ++" + count + ") {");
                out += indent(depth + 1) + "bool cy_loop_condition = false;\n";
                out += block(s.regions.at(0), depth + 1);
                out += indent(depth + 1) + "if (!cy_loop_condition) break;\n";
                out += block(s.regions.at(1), depth + 1);
                line("}");
                break;
            }
            case StatementKind::Break:
                line("break;");
                break;
            case StatementKind::Continue:
                line("continue;");
                break;
            case StatementKind::Return:
                if (!s.args.empty())
                    line("cy_out." + m.outputTypes.begin()->first + " = " + ref(s.args.front()) + ";");
                line("return cy_out;");
                break;
            case StatementKind::Discard:
                line("discard;");
                break;
            case StatementKind::Barrier:
                line(glsl() ? "memoryBarrier(); barrier();" : "GroupMemoryBarrierWithGroupSync();");
                break;
            case StatementKind::ImageStore:
                if (glsl())
                    line("imageStore(" + ref(s.args.at(0)) + ", ivec2(" + ref(s.args.at(1)) + "), " +
                         ref(s.args.at(2)) + ");");
                else
                    line(ref(s.args.at(0)) + "[uint2(" + ref(s.args.at(1)) + ")] = " + ref(s.args.at(2)) +
                         ";");
                break;
            case StatementKind::AtomicAdd:
                if (glsl())
                    line("atomicAdd(" + ref(s.args.at(0)) + "[uint(" + ref(s.args.at(1)) + ")], " +
                         ref(s.args.at(2)) + ");");
                else
                    line("InterlockedAdd(" + ref(s.args.at(0)) + "[" + ref(s.args.at(1)) + "], " +
                         ref(s.args.at(2)) + ");");
                break;
            default:
                break;
            }
        }
        return out;
    }
    ResourceBinding bind(std::string name, PinType t, ResourceKind kind, unsigned index) {
        ResourceBinding b{std::move(name), t, kind, index, 0};
        for (const auto &s : specs)
            b = s->binding(b, language);
        result.bindings.push_back(b);
        return b;
    }
    std::string layout(const ResourceBinding &b) const {
        return "layout(" + std::string(vulkan() ? "set = " + std::to_string(b.set) + ", " : "") +
               "binding = " + std::to_string(b.binding) + ") ";
    }
    std::string registerText(const ResourceBinding &b, char kind) const {
        return "register(" + std::string(1, kind) + std::to_string(b.binding) +
               (b.set && options.hlslShaderModel != HlslShaderModel::SM5_0 ? ", space" + std::to_string(b.set)
                                                                           : "") +
               ")";
    }
    std::string declarations() {
        std::string out;
        if (!uniforms.empty()) {
            auto b = bind("CyUniforms", Float(), ResourceKind::UniformBuffer, 0);
            if (glsl())
                out += (vulkan() || options.glslFlavor != GlslFlavor::OpenGL330 ? layout(b) : "") +
                       "uniform CyUniformBlock {\n";
            else if (slang())
                out += "struct CyUniformBlock {\n";
            else
                out += "cbuffer CyUniformBlock : " + registerText(b, 'b') + " {\n";
            for (const auto &[name, t] : uniforms)
                out += "    " + type(t) + " " + name + ";\n";
            if (glsl())
                out += "} cy_uniforms;\n";
            else if (slang())
                out += "};\n[[vk::binding(" + std::to_string(b.binding) + ", " + std::to_string(b.set) +
                       ")]] ConstantBuffer<CyUniformBlock> cy_uniforms;\n";
            else
                out += "};\n";
        }
        unsigned index = 1;
        for (const auto &[name, t] : resources) {
            if (glsl() && !vulkan() && t.base == BaseType::Sampler)
                continue;
            auto kind = t.base == BaseType::Buffer        ? ResourceKind::StorageBuffer
                        : t.base == BaseType::Sampler     ? ResourceKind::Sampler
                        : t.base == BaseType::RWTexture2D ? ResourceKind::StorageImage
                                                          : ResourceKind::Texture;
            auto b = bind(name, t, kind, index++);
            if (glsl()) {
                if (t.base == BaseType::Buffer)
                    out += layout(b) + "buffer " + name + "Block { uint " + name + "[]; };\n";
                else if (t.base == BaseType::RWTexture2D)
                    out += "layout(" + std::string(vulkan() ? "set = " + std::to_string(b.set) + ", " : "") +
                           "binding = " + std::to_string(b.binding) + ", rgba32f) uniform " + type(t) + " " +
                           name + ";\n";
                else
                    out += (vulkan() || options.glslFlavor != GlslFlavor::OpenGL330 ? layout(b) : "") +
                           "uniform " + type(t) + " " + name + ";\n";
            } else if (slang())
                out += "[[vk::binding(" + std::to_string(b.binding) + ", " + std::to_string(b.set) + ")]] " +
                       type(t) + " " + name + ";\n";
            else
                out +=
                    type(t) + " " + name + " : " +
                    registerText(b, t.base == BaseType::Sampler                                     ? 's'
                                    : t.base == BaseType::RWTexture2D || t.base == BaseType::Buffer ? 'u'
                                                                                                    : 't') +
                    ";\n";
        }
        return out;
    }
    std::string function() {
        std::string out = "struct GraphInput {\n";
        if (inputs.empty())
            out += "    float unused;\n";
        for (const auto &[name, t] : inputs)
            out += "    " + type(t) + " " + name + ";\n";
        out += "};\nstruct GraphOutput {\n";
        for (const auto &[name, t] : m.outputTypes)
            out += "    " + type(t) + " " + name + ";\n";
        out += "};\n";
        out += typeFunctions();
        out += "GraphOutput " + options.functionName + "(GraphInput cy_in) {\n    GraphOutput cy_out;\n";
        for (const auto &[name, t] : m.outputTypes) {
            std::string zero;
            for (const auto &spec : specs) {
                zero = spec->zeroValue(t, language);
                if (!zero.empty())
                    break;
            }
            if (zero.empty())
                zero = t.numeric() ? literal(Value(0), t) : glsl() ? "" : "(" + type(t) + ")0";
            if (!zero.empty())
                out += "    cy_out." + name + " = " + zero + ";\n";
        }
        for (const auto &[id, v] : m.variables)
            out += "    " + type(v.type) + " cy_var" + std::to_string(id) + " = " +
                   literal(v.initial, v.type) + ";\n";
        out += block(m.body, 1);
        out += "    return cy_out;\n}\n";
        return out;
    }
    std::string typeFunctions() {
        std::string out;
        std::set<std::string> deps, functions;
        auto fn = [&](const std::string &name, PinType resultType, const std::vector<PinType> &args,
                      const std::string &body) {
            std::string text = type(resultType) + " " + name + "(";
            for (std::size_t j = 0; j < args.size(); ++j) {
                if (j)
                    text += ", ";
                text += type(args[j]) + " a" + std::to_string(j);
            }
            return text + ") {\n" + body + "\n}\n";
        };
        bool srgb = false, aces = false;
        for (const auto &i : m.instructions)
            if (i.live && fragmentNeeded.contains(i.id)) {
                if (i.op == Op::Conversion) {
                    srgb = srgb || i.symbol == "srgb_to_linear" || i.symbol == "linear_to_srgb";
                    aces = aces || i.symbol == "linear_to_aces" || i.symbol == "aces_to_linear";
                }
                if (i.op == Op::CustomCode) {
                    std::vector<PinType> args;
                    for (auto id : i.args)
                        args.push_back(m.at(id).type);
                    auto it = i.custom.variants.find(language);
                    std::string body;
                    if (it != i.custom.variants.end())
                        body = it->second;
                    else {
                        if (!converter || i.custom.variants.empty())
                            throw std::runtime_error(
                                "Custom code has no target-language variant and no ConverterBridge");
                        const auto &[from, code] = *i.custom.variants.begin();
                        Emitter sourceEmitter(from, m, options, specs, libraries, nullptr, {});
                        std::string original =
                            sourceEmitter.type(i.type) + " cy_custom_" + std::to_string(i.id) + "(";
                        for (std::size_t j = 0; j < args.size(); ++j) {
                            if (j)
                                original += ", ";
                            original += sourceEmitter.type(args[j]) + " a" + std::to_string(j);
                        }
                        original += ") {\n" + code + "\n}\n";
                        const auto firstDiagnostic = result.diagnostics.size();
                        auto converted = converter->transpile(original, from, language, result.diagnostics);
                        // Attribute converter diagnostics to the custom node so editors can locate them.
                        for (auto d = firstDiagnostic; d < result.diagnostics.size(); ++d)
                            if (!result.diagnostics[d].node)
                                result.diagnostics[d].node = i.source;
                        if (!converted) {
                            // Keep the converter's diagnostics: an exception would discard them.
                            result.diagnostics.push_back({Severity::Error, "custom-code-transpile",
                                                          "Custom code transpilation failed; supply a "
                                                          "target-language variant",
                                                          i.source, 0});
                            continue;
                        }
                        out += *converted;
                        continue;
                    }
                    if (!i.custom.dependency.empty())
                        deps.insert(i.custom.dependency);
                    out += fn("cy_custom_" + std::to_string(i.id), i.type, args, body);
                }
                if (i.op == Op::LibraryCall) {
                    auto *f = libraries ? libraries->find(i.symbol) : nullptr;
                    if (!f)
                        throw std::runtime_error("Missing shader library function");
                    if (functions.insert(f->id).second) {
                        auto dep = f->dependencies.find(language);
                        if (dep != f->dependencies.end())
                            deps.insert(dep->second);
                        auto body = f->bodies.find(language);
                        if (body != f->bodies.end())
                            out += fn(f->name, f->result, f->parameters, body->second);
                        else if (dep == f->dependencies.end())
                            throw std::runtime_error("Shader library has no variant for target");
                    }
                }
            }
        auto f3 = type(Float(3));
        if (srgb) { // scalar channel helpers avoid GLSL/HLSL vector-select differences
            out += "float cy_srgb_channel(float x) { return x <= 0.04045 ? x / 12.92 : pow((x + 0.055) / "
                   "1.055, 2.4); }\nfloat cy_linear_channel(float x) { return x <= 0.0031308 ? x * 12.92 : "
                   "1.055 * pow(x, 1.0 / 2.4) - 0.055; }\n";
            for (const auto &name : {std::string("srgb_to_linear"), std::string("linear_to_srgb")}) {
                auto channel = name == "srgb_to_linear" ? "cy_srgb_channel" : "cy_linear_channel";
                out += f3 + " cy_" + name + "(" + f3 + " x) { return " + f3 + "(" + channel + "(x.x), " +
                       channel + "(x.y), " + channel + "(x.z)); }\n";
            }
        }
        if (aces)
            out += f3 + " cy_linear_to_aces(" + f3 + " x) { return " + f3 + "(dot(x, " + f3 +
                   "(0.6131324, 0.3395380, 0.0474167)), dot(x, " + f3 +
                   "(0.0701244, 0.9163940, 0.0134515)), dot(x, " + f3 +
                   "(0.0205877, 0.1095746, 0.8697854))); }\n" + f3 + " cy_aces_to_linear(" + f3 +
                   " x) { return " + f3 + "(dot(x, " + f3 + "(1.7048587, -0.6217160, -0.0832994)), dot(x, " +
                   f3 + "(-0.1300768, 1.1407358, -0.0105598)), dot(x, " + f3 +
                   "(-0.0239641, -0.1289755, 1.1530140))); }\n";
        for (const auto &dep : deps)
            helpers += dep + "\n";
        return out;
    }
    std::string color(const std::string &value, PinType t) const {
        auto f4 = type(Float(4));
        if (t.rows == 4)
            return value;
        if (t.rows == 3)
            return f4 + "(" + value + ", 1.0)";
        if (t.rows == 2)
            return f4 + "(" + value + ", 0.0, 1.0)";
        return f4 + "(" + value + ", " + value + ", " + value + ", 1.0)";
    }
    PinType transport(PinType t) const {
        if (t.base == BaseType::Bool)
            t.base = BaseType::UInt;
        return t;
    }
    std::string inputRead(const std::string &name, PinType t) const {
        if (t.base != BaseType::Bool)
            return name;
        if (t.rows == 1)
            return "(" + name + " != 0u)";
        return glsl() ? "notEqual(" + name + ", " + type(transport(t)) + "(0u))"
                      : "(" + name + " != " + type(transport(t)) + "(0u))";
    }
    std::string entry() {
        if (options.mode == EmissionMode::CallableModule)
            return {};
        std::string out, setup = "    GraphInput cy_in;\n";
        if (inputs.empty())
            setup += "    cy_in.unused = 0.0;\n";
        const bool compute = options.stage == ShaderStage::Compute;
        unsigned location = 0;
        if (glsl()) {
            if (compute) {
                out += "layout(local_size_x = " + std::to_string(options.workgroupSize[0]) +
                       ", local_size_y = " + std::to_string(options.workgroupSize[1]) +
                       ", local_size_z = " + std::to_string(options.workgroupSize[2]) + ") in;\n";
                auto b = bind("CyResult", Float(4), ResourceKind::StorageBuffer,
                              static_cast<unsigned>(resources.size() + 1));
                out += layout(b) + "buffer CyResultBlock { vec4 cy_result[]; };\n";
            } else if (options.stage == ShaderStage::Fragment)
                out += "layout(location = 0) out vec4 cy_color;\n";
            for (const auto &[name, t] : inputs) {
                if (compute)
                    setup += "    cy_in." + name + " = " + type(t) + "(gl_GlobalInvocationID" +
                             (t.rows == 1   ? ".x"
                              : t.rows == 2 ? ".xy"
                              : t.rows == 3 ? ".xyz"
                                            : ".xyzz") +
                             ");\n";
                else {
                    out +=
                        (options.glslFlavor == GlslFlavor::OpenGL330 && options.stage == ShaderStage::Fragment
                             ? ""
                             : "layout(location = " + std::to_string(location++) + ") ") +
                        (t.base == BaseType::Int || t.base == BaseType::UInt || t.base == BaseType::Bool
                             ? "flat "
                             : "") +
                        "in " + type(transport(t)) + " cy_attr_" + name + ";\n";
                    setup += "    cy_in." + name + " = " + inputRead("cy_attr_" + name, t) + ";\n";
                }
            }
            out += "void " + options.entryPoint + "() {\n" + setup +
                   "    GraphOutput cy_value = " + options.functionName + "(cy_in);\n";
            auto value = color("cy_value." + m.outputTypes.begin()->first, m.outputTypes.begin()->second);
            out += compute ? "    cy_result[(gl_GlobalInvocationID.z * cy_uniforms.DispatchExtent.y + "
                             "gl_GlobalInvocationID.y) * cy_uniforms.DispatchExtent.x + "
                             "gl_GlobalInvocationID.x] = " +
                                 value + ";\n"
                   : options.stage == ShaderStage::Vertex ? "    gl_Position = " + value + ";\n"
                                                          : "    cy_color = " + value + ";\n";
            return out + "}\n";
        }
        if (compute) {
            auto b = bind("CyResult", Float(4), ResourceKind::StorageBuffer,
                          static_cast<unsigned>(resources.size() + 1));
            out += (slang()
                        ? "[[vk::binding(" + std::to_string(b.binding) + ", " + std::to_string(b.set) + ")]] "
                        : "") +
                   "RWStructuredBuffer<float4> cy_result" + (slang() ? "" : " : " + registerText(b, 'u')) +
                   ";\n";
        }
        if (slang())
            out += "[shader(\"" +
                   std::string(compute                                ? "compute"
                               : options.stage == ShaderStage::Vertex ? "vertex"
                                                                      : "fragment") +
                   "\")]\n";
        if (compute)
            out += "[numthreads(" + std::to_string(options.workgroupSize[0]) + ", " +
                   std::to_string(options.workgroupSize[1]) + ", " +
                   std::to_string(options.workgroupSize[2]) + ")]\n";
        out += (compute ? "void " : "float4 ") + options.entryPoint + "(";
        if (compute)
            out += "uint3 cy_dispatch : SV_DispatchThreadID";
        else
            for (const auto &[name, t] : inputs) {
                if (location)
                    out += ", ";
                out += (t.base == BaseType::Int || t.base == BaseType::UInt || t.base == BaseType::Bool
                            ? "nointerpolation "
                            : "") +
                       type(transport(t)) + " cy_attr_" + name + " : TEXCOORD" + std::to_string(location++);
            }
        out += ")" +
               std::string(compute                                ? ""
                           : options.stage == ShaderStage::Vertex ? " : SV_Position"
                                                                  : " : SV_Target0") +
               " {\n";
        for (const auto &[name, t] : inputs)
            setup += "    cy_in." + name + " = " +
                     (compute ? type(t) + "(cy_dispatch" +
                                    (t.rows == 1   ? ".x"
                                     : t.rows == 2 ? ".xy"
                                     : t.rows == 3 ? ".xyz"
                                                   : ".xyzz") +
                                    ")"
                              : inputRead("cy_attr_" + name, t)) +
                     ";\n";
        out += setup + "    GraphOutput cy_value = " + options.functionName + "(cy_in);\n";
        auto value = color("cy_value." + m.outputTypes.begin()->first, m.outputTypes.begin()->second);
        return out +
               (compute ? "    cy_result[(cy_dispatch.z * " + uniformName("DispatchExtent") +
                              ".y + cy_dispatch.y) * " + uniformName("DispatchExtent") +
                              ".x + cy_dispatch.x] = " + value + ";\n"
                        : "    return " + value + ";\n") +
               "}\n";
    }

  public:
    Emitter(ShaderLanguage l, const IrModule &ir, BackendOptions o,
            std::span<const std::shared_ptr<ICodegenSpec>> s, const ShaderLibraryRegistry *lib,
            ICodeConverter *c, std::span<const VertexHoist> v)
        : language(l), m(ir), options(std::move(o)), specs(s), libraries(lib), converter(c), hoists(v),
          uses(ir.instructions.size() + 1) {}
    EmissionResult run() {
        if (!validIdentifier(options.functionName) || !validIdentifier(options.entryPoint))
            throw std::runtime_error("Invalid entry/function identifier");
        if (options.stage == ShaderStage::Compute && glsl() && options.glslFlavor == GlslFlavor::OpenGL330)
            throw std::runtime_error("Compute requires GLSL 430 or newer");
        for (const auto &h : hoists)
            hoisted[h.value] = h.name;
        std::function<void(ValueId)> mark = [&](ValueId id) {
            if (!id || !fragmentNeeded.insert(id).second)
                return;
            if (hoisted.contains(id))
                return;
            for (auto a : m.at(id).args)
                mark(a);
        };
        std::function<void(const IrBlock &)> scan = [&](const IrBlock &b) {
            for (const auto &s : b.statements) {
                if (s.kind != StatementKind::Value || !m.at(s.value).pure) {
                    mark(s.value);
                    if (s.value)
                        ++uses[s.value];
                    for (auto a : s.args) {
                        mark(a);
                        ++uses[a];
                    }
                }
                for (const auto &r : s.regions)
                    scan(r);
            }
        };
        scan(m.body);
        for (const auto &i : m.instructions)
            if (i.live && fragmentNeeded.contains(i.id) && !hoisted.contains(i.id))
                for (auto a : i.args)
                    ++uses[a];
        for (const auto &i : m.instructions)
            if (i.live && (i.op == Op::Uniform ||
                           (fragmentNeeded.contains(i.id) && !hoisted.contains(i.id) && i.op == Op::Input))) {
                auto &target =
                    (!i.type.numeric() && i.type.base != BaseType::Struct && i.type.base != BaseType::Custom)
                        ? resources
                    : i.op == Op::Input ? inputs
                                        : uniforms;
                auto [it, inserted] = target.emplace(i.symbol, i.type);
                if (!inserted && it->second != i.type)
                    throw std::runtime_error("Conflicting shader parameter types: " + i.symbol);
            }
        for (const auto &h : hoists)
            inputs[h.name] = h.type;
        std::string preamble;
        if (glsl())
            preamble =
                options.glslFlavor == GlslFlavor::OpenGL330 ? "#version 330 core\n"
                : options.glslFlavor == GlslFlavor::Vulkan460 || options.glslFlavor == GlslFlavor::OpenGL460
                    ? "#version 460\n"
                    : "#version 450\n";
        for (const auto &spec : specs)
            preamble += spec->preamble(m, language);
        if (options.stage == ShaderStage::Compute && options.mode == EmissionMode::CompleteShader)
            uniforms["DispatchExtent"] = {BaseType::UInt, 3, 1, SemanticTag::None, 0};
        result.uniformTypes = uniforms;
        auto decl = declarations();
        auto fn = function();
        auto ep = entry();
        preamble += helpers;
        std::string sourceTemplate;
        for (const auto &spec : specs) {
            auto t = spec->shaderTemplate(language);
            if (!t.empty())
                sourceTemplate = t;
        }
        if (sourceTemplate.empty())
            result.source = preamble + decl + fn + ep;
        else {
            result.source = sourceTemplate;
            for (const auto &[token, text] : std::map<std::string, std::string>{{"{{preamble}}", preamble},
                                                                                {"{{declarations}}", decl},
                                                                                {"{{function}}", fn},
                                                                                {"{{entry}}", ep}}) {
                std::size_t pos = 0;
                while ((pos = result.source.find(token, pos)) != std::string::npos) {
                    result.source.replace(pos, token.size(), text);
                    pos += text.size();
                }
            }
        }
        if (!hoists.empty()) {
            // A companion callable vertex module exports the varying computation. The host chooses
            // mesh attributes/position semantics and wires these fields to the fragment locations.
            IrModule vertex = m;
            vertex.body.statements.clear();
            vertex.outputs.clear();
            vertex.outputTypes.clear();
            vertex.variables.clear();
            std::set<ValueId> needed;
            std::function<void(ValueId)> visit = [&](ValueId id) {
                if (!needed.insert(id).second)
                    return;
                for (auto a : vertex.at(id).args)
                    visit(a);
            };
            for (const auto &h : hoists)
                visit(h.value);
            for (auto &i : vertex.instructions) {
                i.live = needed.contains(i.id);
                if (i.live) {
                    IrStatement s;
                    s.value = i.id;
                    vertex.body.statements.push_back(s);
                }
            }
            for (const auto &h : hoists) {
                IrStatement s;
                s.kind = StatementKind::Output;
                s.value = h.value;
                s.symbol = h.name;
                vertex.body.statements.push_back(s);
                vertex.outputs[h.name] = h.value;
                vertex.outputTypes[h.name] = h.type;
            }
            BackendOptions vo = options;
            vo.mode = EmissionMode::CallableModule;
            vo.functionName = "EvalGraphVertex";
            Emitter vertexEmitter(language, vertex, vo, specs, libraries, converter, {});
            vertexEmitter.uniforms = uniforms;
            vertexEmitter.resources = resources;
            auto companion = vertexEmitter.run();
            result.vertexSource = std::move(companion.source);
            result.diagnostics.insert(result.diagnostics.end(), companion.diagnostics.begin(),
                                      companion.diagnostics.end());
            // Report resources used exclusively by the vertex companion as well.
            for (const auto &binding : companion.bindings)
                if (std::none_of(result.bindings.begin(), result.bindings.end(),
                                 [&](const ResourceBinding &b) { return b.name == binding.name; }))
                    result.bindings.push_back(binding);
        }
        return std::move(result);
    }
};
} // namespace
EmissionResult emitShader(ShaderLanguage l, const IrModule &m, const BackendOptions &o,
                          std::span<const std::shared_ptr<ICodegenSpec>> s, const ShaderLibraryRegistry *lib,
                          ICodeConverter *c, std::span<const VertexHoist> v) {
    return Emitter(l, m, o, s, lib, c, v).run();
}
} // namespace CyNodalGraphShader
