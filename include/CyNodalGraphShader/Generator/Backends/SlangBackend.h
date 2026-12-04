#pragma once
#include "../Backend.h"
namespace CyNodalGraphShader {
class SlangBackend final : public IShaderBackend {
  public:
    ShaderLanguage language() const override {
        return ShaderLanguage::Slang;
    }
    EmissionResult emit(const IrModule &, const BackendOptions &,
                        std::span<const std::shared_ptr<ICodegenSpec>>, const ShaderLibraryRegistry *,
                        ICodeConverter *, std::span<const VertexHoist> = {}) const override;
};
} // namespace CyNodalGraphShader
