#include <CyNodalGraphShader/Generator/Backends/HlslBackend.h>
namespace CyNodalGraphShader {
EmissionResult HlslBackend::emit(const IrModule &m, const BackendOptions &o,
                                 std::span<const std::shared_ptr<ICodegenSpec>> s,
                                 const ShaderLibraryRegistry *l, ICodeConverter *c,
                                 std::span<const VertexHoist> v) const {
    return emitShader(language(), m, o, s, l, c, v);
}
} // namespace CyNodalGraphShader
