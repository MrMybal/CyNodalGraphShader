#pragma once
#include "CodegenSpec.h"
#include "Optimizer.h"

namespace CyNodalGraphShader {
enum class EmissionMode { CompleteShader, CallableModule };
enum class GlslFlavor { Vulkan450, Vulkan460, OpenGL330, OpenGL450, OpenGL460 };
enum class HlslShaderModel { SM5_0, SM6_0, SM6_6 };
struct BackendOptions {
    EmissionMode mode = EmissionMode::CompleteShader;
    ShaderStage stage = ShaderStage::Fragment;
    std::string functionName = "EvalGraph", entryPoint = "main";
    GlslFlavor glslFlavor = GlslFlavor::Vulkan450;
    HlslShaderModel hlslShaderModel = HlslShaderModel::SM6_0;
    std::array<unsigned, 3> workgroupSize{8, 8, 1};
    bool inlineSingleUse = true;
};
struct EmissionResult {
    std::string source, vertexSource;
    std::vector<ResourceBinding> bindings;
    std::map<std::string, PinType> uniformTypes;
    std::vector<Diagnostic> diagnostics;
};
class IShaderBackend {
  public:
    virtual ~IShaderBackend() = default;
    virtual ShaderLanguage language() const = 0;
    virtual EmissionResult emit(const IrModule &, const BackendOptions &,
                                std::span<const std::shared_ptr<ICodegenSpec>>, const ShaderLibraryRegistry *,
                                ICodeConverter *, std::span<const VertexHoist> = {}) const = 0;
};
class BackendRegistry {
  public:
    void add(std::shared_ptr<IShaderBackend> b) {
        backends_[b->language()] = std::move(b);
    }
    const IShaderBackend *find(ShaderLanguage l) const {
        auto it = backends_.find(l);
        return it == backends_.end() ? nullptr : it->second.get();
    }

  private:
    std::map<ShaderLanguage, std::shared_ptr<IShaderBackend>> backends_;
};
// Shared language-neutral emitter infrastructure; backend modules only select their dialect.
EmissionResult emitShader(ShaderLanguage, const IrModule &, const BackendOptions &,
                          std::span<const std::shared_ptr<ICodegenSpec>>, const ShaderLibraryRegistry *,
                          ICodeConverter *, std::span<const VertexHoist>);
} // namespace CyNodalGraphShader
