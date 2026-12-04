#pragma once
#include "../Generator/CodegenSpec.h"
#include <mutex>
#include <unordered_map>
namespace CyShaderConverter {
class ShaderConverter;
}
namespace CyNodalGraphShader {
class ConverterBridge final : public ICodeConverter {
  public:
    explicit ConverterBridge(std::shared_ptr<CyShaderConverter::ShaderConverter>);
    std::optional<std::string> transpile(std::string_view, ShaderLanguage, ShaderLanguage,
                                         std::vector<Diagnostic> &) override;
    std::size_t cacheSize() const;

  private:
    std::shared_ptr<CyShaderConverter::ShaderConverter> converter_;
    mutable std::mutex mutex_;
    struct CacheEntry {
        std::string key, source;
    };
    std::unordered_map<std::uint64_t, std::vector<CacheEntry>> cache_;
};
} // namespace CyNodalGraphShader
