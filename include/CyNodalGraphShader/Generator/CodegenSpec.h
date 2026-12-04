#pragma once
#include "Ir.h"

namespace CyNodalGraphShader {
enum class PassPhase { BeforeOptimization, AfterOptimization };
class ISpecialLoweringPass {
  public:
    virtual ~ISpecialLoweringPass() = default;
    virtual void run(IrModule &, std::vector<Diagnostic> &) const = 0;
};
enum class ResourceKind { UniformBuffer, Texture, Sampler, StorageBuffer, StorageImage };
struct ResourceBinding {
    std::string name;
    PinType type;
    ResourceKind kind = ResourceKind::UniformBuffer;
    std::uint32_t binding = 0, set = 0;
};
class ICodegenSpec {
  public:
    virtual ~ICodegenSpec() = default;
    virtual bool requiresFp64(const IrModule &) const {
        return false;
    }
    virtual std::string preamble(const IrModule &, ShaderLanguage) const {
        return {};
    }
    virtual std::string typeName(PinType, ShaderLanguage) const {
        return {};
    }
    virtual std::string zeroValue(PinType, ShaderLanguage) const {
        return {};
    }
    virtual std::string operation(const Instruction &, std::span<const std::string>, ShaderLanguage) const {
        return {};
    }
    virtual ResourceBinding binding(ResourceBinding b, ShaderLanguage) const {
        return b;
    }
    virtual std::vector<std::shared_ptr<ISpecialLoweringPass>> passes(PassPhase) const {
        return {};
    }
    // Optional source template with {{preamble}}, {{declarations}}, {{function}}, {{entry}} tokens.
    virtual std::string shaderTemplate(ShaderLanguage) const {
        return {};
    }
};
class ICodeConverter {
  public:
    virtual ~ICodeConverter() = default;
    virtual std::optional<std::string> transpile(std::string_view functionSource, ShaderLanguage from,
                                                 ShaderLanguage to, std::vector<Diagnostic> &) = 0;
};
} // namespace CyNodalGraphShader
