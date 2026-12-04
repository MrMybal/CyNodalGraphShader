#pragma once
#include "../Generator/Generator.h"
#include <cyui/modules/Viewport.h>
#include <functional>

namespace CyNodalGraphShader::UI {
struct PreviewRequest {
    PreviewKind kind = PreviewKind::Frame2D;
    cyui::OrbitCamera camera;
    int width = 512, height = 512;
    std::string mesh = "Sphere";
    std::map<std::string, Value> parameters;
};
class IPreviewRenderer {
  public:
    virtual ~IPreviewRenderer() = default;
    virtual cyui::ImageData render(const GeneratedShader &, const PreviewRequest &) = 0;
};
class NullPreviewRenderer final : public IPreviewRenderer {
  public:
    cyui::ImageData render(const GeneratedShader &, const PreviewRequest &r) override {
        cyui::ImageData image;
        image.width = r.width;
        image.height = r.height;
        return image;
    }
};
// CPU image ownership stays here; the host supplies the GPU upload adapter if desired.
class SoftwarePreviewRenderer final : public IPreviewRenderer {
  public:
    using Upload = std::function<ImTextureID(std::span<const std::uint32_t>, int, int)>;
    explicit SoftwarePreviewRenderer(Upload upload = {}) : upload_(std::move(upload)) {}
    cyui::ImageData render(const GeneratedShader &, const PreviewRequest &) override;
    const std::vector<std::uint32_t> &pixels() const {
        return pixels_;
    }

  private:
    Upload upload_;
    std::vector<std::uint32_t> pixels_;
};
} // namespace CyNodalGraphShader::UI
