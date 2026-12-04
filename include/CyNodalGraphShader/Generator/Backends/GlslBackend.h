#pragma once
#include "../Backend.h"
namespace CyNodalGraphShader {
class GlslBackend final : public IShaderBackend {
  public:
    ShaderLanguage language() const override {
        return ShaderLanguage::Glsl;
    }
    EmissionResult emit(const IrModule &, const BackendOptions &,
                        std::span<const std::shared_ptr<ICodegenSpec>>, const ShaderLibraryRegistry *,
                        ICodeConverter *, std::span<const VertexHoist> = {}) const override;
};
} // namespace CyNodalGraphShader
