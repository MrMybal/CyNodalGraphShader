#include <CyNodalGraphShader/Generator/Backends/SlangBackend.h>
#include <CyNodalGraphShader/Generator/Generator.h>
#include <iostream>
#ifdef CYNG_CONSUMER_UI
#include <CyNodalGraphShader/UI/EditorSession.h>
#include <imgui.h>
#endif
int main() {
    using namespace CyNodalGraphShader;
    NodeGraph graph;
    auto input = graph.input("UV", Float(2));
    graph.outputs["OutColor"] = graph.add(Op::Sin, Float(2), {input});
    CyNodalGraphShaderGenerator generator;
    generator.backends.add(std::make_shared<SlangBackend>());
    auto shader = generator.generate(graph);
    if (!shader.success)
        return 1;
#ifdef CYNG_CONSUMER_UI
    ImGui::CreateContext();
    {
        UI::EditorSession session;
        session.graph = graph;
        session.generator = generator;
        if (!session.update(true) || !session.generated.success)
            return 3;
    }
    ImGui::DestroyContext();
#endif
    std::cout << shader.source;
    return shader.source.find("EvalGraph") == std::string::npos ? 2 : 0;
}
