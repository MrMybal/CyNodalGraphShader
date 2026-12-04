#include "../IrInterpreter.h"

NodeGraph controlGraph() {
    NodeGraph graph;
    graph.mode = ExecutionMode::Imperative;
    PinType integer{BaseType::Int, 1, 1, SemanticTag::None, 0},
        boolean{BaseType::Bool, 1, 1, SemanticTag::None, 0};
    auto index = graph.addVariable("Index", integer), accumulator = graph.addVariable("Accumulator");
    auto readIndex = graph.add(Op::GetVar, integer);
    graph.at(readIndex).variable = index;
    auto readAccumulator = graph.add(Op::GetVar);
    graph.at(readAccumulator).variable = accumulator;
    auto skip = graph.add(Op::Continue), stop = graph.add(Op::Break);
    auto skipIf = graph.add(Op::If, boolean,
                            {graph.add(Op::Less, boolean, {readIndex, graph.constant(Value(2), integer)})});
    graph.at(skipIf).branches = {skip, 0};
    auto stopIf = graph.add(
        Op::If, boolean, {graph.add(Op::Greater, boolean, {readIndex, graph.constant(Value(5), integer)})});
    graph.at(stopIf).branches = {stop, 0};
    graph.at(skipIf).next = stopIf;
    auto cast = graph.add(Op::Cast, Float(), {readIndex});
    auto set = graph.add(Op::SetVar, Float(), {graph.add(Op::Add, Float(), {readAccumulator, cast})});
    graph.at(set).variable = accumulator;
    graph.at(stopIf).next = set;
    auto loop = graph.add(Op::ForLoop, integer,
                          {graph.constant(Value(0), integer), graph.constant(Value(8), integer),
                           graph.constant(Value(1), integer)});
    graph.at(loop).variable = index;
    graph.at(loop).branches = {skipIf};
    graph.at(loop).maxIterations = 16;
    graph.entry = loop;
    auto choice = graph.uniform("Choice", integer);
    auto a = graph.add(Op::SetVar, Float(),
                       {graph.add(Op::Add, Float(), {readAccumulator, graph.constant(Value(1))})});
    graph.at(a).variable = accumulator;
    auto b = graph.add(Op::SetVar, Float(),
                       {graph.add(Op::Add, Float(), {readAccumulator, graph.constant(Value(2))})});
    graph.at(b).variable = accumulator;
    auto sw = graph.add(Op::Switch, integer, {choice});
    graph.at(sw).caseLabels = {0};
    graph.at(sw).branches = {a, b};
    graph.at(loop).next = sw;
    auto before = graph.add(Op::Output, Float(), {readAccumulator});
    graph.at(before).symbol = "Before";
    graph.at(sw).next = before;
    auto condition = graph.add(Op::Less, boolean, {readAccumulator, graph.constant(Value(20))});
    auto increment = graph.add(Op::SetVar, Float(),
                               {graph.add(Op::Add, Float(), {readAccumulator, graph.constant(Value(1))})});
    graph.at(increment).variable = accumulator;
    auto wh = graph.add(Op::WhileLoop, boolean, {condition});
    graph.at(wh).branches = {increment};
    graph.at(wh).maxIterations = 32;
    graph.at(before).next = wh;
    graph.outputs["After"] = readAccumulator;
    graph.outputs["Index"] = readIndex;
    return graph;
}
int main() {
    try {
        auto graph = controlGraph();
        auto generator = compiler();
        auto options = defaults();
        options.optimization.enablePreshaderHoisting = false;
        for (auto language : languages())
            for (auto profile : {OptimizationProfile::O0_Debug, OptimizationProfile::O1_Fast,
                                 OptimizationProfile::O2_Aggressive}) {
                options.language = language;
                options.optimization.profile = profile;
                auto shader = generator.generate(graph, options);
                success(shader);
                for (int choice : {0, 1}) {
                    auto result = executeReference(shader.ir, {{"Choice", Value(choice)}});
                    near(result.at("Before").data[0], choice == 0 ? 15 : 16, 0);
                    near(result.at("After").data[0], 20, 0);
                    near(result.at("Index").data[0], 6, 0);
                }
            }
        std::cout << "Structured control semantics: PASS\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
