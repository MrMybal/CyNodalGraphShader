#include "../TestSupport.h"
#include <algorithm>
#include <chrono>
#include <fstream>
int main() {
    try {
        NodeGraph graph;
        auto x = graph.input("X"), value = x;
        for (int i = 0; i < 85; ++i) {
            auto c = graph.constant(Value(1.0 + double(i) * 0.0001));
            value = graph.add(Op::Add, Float(), {graph.add(Op::Sin, Float(), {value}), c});
        }
        graph.outputs["OutColor"] = value;
        auto gen = compiler();
        auto options = defaults();
        std::vector<double> timings;
        std::size_t before = 0, after = 0;
        for (int i = 0; i < 35; ++i) {
            auto start = std::chrono::steady_clock::now();
            auto result = gen.generate(graph, options);
            auto elapsed =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            success(result);
            before = result.stats.before;
            after = result.stats.after;
            if (i >= 5)
                timings.push_back(elapsed);
        }
        std::sort(timings.begin(), timings.end());
        auto median = timings[timings.size() / 2];
        std::cout << graph.nodes.size() << " nodes: median " << median << " ms; p95 "
                  << timings[timings.size() * 95 / 100] << " ms; IR " << before << " -> " << after << '\n';
        std::ofstream report("measurements.json");
        report << "{\"nodes\":" << graph.nodes.size() << ",\"medianMs\":" << median
               << ",\"p95Ms\":" << timings[timings.size() * 95 / 100] << ",\"before\":" << before
               << ",\"after\":" << after << "}\n";
        check(median < 2.0, "Generation median exceeds 2 ms budget");
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
