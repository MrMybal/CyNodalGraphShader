#include <CyNodalGraphShader/Bridge/ConverterBridge.h>
#include <CyShaderConverter/Converter.h>
#include <bit>
#include <cstring>
#include <regex>
namespace CyNodalGraphShader {
namespace {
std::uint64_t xxh64(std::string_view text) {
    constexpr std::uint64_t p1 = 11400714785074694791ull, p2 = 14029467366897019727ull,
                            p3 = 1609587929392839161ull, p4 = 9650029242287828579ull,
                            p5 = 2870177450012600261ull;
    const auto *begin = reinterpret_cast<const unsigned char *>(text.data());
    auto *cursor = begin;
    auto *end = begin + text.size();
    auto read64 = [](const unsigned char *p) {
        std::uint64_t v = 0;
        for (unsigned i = 0; i < 8; ++i)
            v |= std::uint64_t(p[i]) << (8 * i);
        return v;
    };
    auto read32 = [](const unsigned char *p) {
        std::uint32_t v = 0;
        for (unsigned i = 0; i < 4; ++i)
            v |= std::uint32_t(p[i]) << (8 * i);
        return v;
    };
    auto round = [&](std::uint64_t a, std::uint64_t b) { return std::rotl(a + b * p2, 31) * p1; };
    std::uint64_t hash;
    if (text.size() >= 32) {
        std::uint64_t a = p1 + p2, b = p2, c = 0, d = 0 - p1;
        do {
            a = round(a, read64(cursor));
            b = round(b, read64(cursor + 8));
            c = round(c, read64(cursor + 16));
            d = round(d, read64(cursor + 24));
            cursor += 32;
        } while (end - cursor >= 32);
        hash = std::rotl(a, 1) + std::rotl(b, 7) + std::rotl(c, 12) + std::rotl(d, 18);
        for (auto v : {a, b, c, d})
            hash = (hash ^ round(0, v)) * p1 + p4;
    } else
        hash = p5;
    hash += text.size();
    while (end - cursor >= 8) {
        hash = std::rotl(hash ^ round(0, read64(cursor)), 27) * p1 + p4;
        cursor += 8;
    }
    if (end - cursor >= 4) {
        hash = std::rotl(hash ^ (std::uint64_t(read32(cursor)) * p1), 23) * p2 + p3;
        cursor += 4;
    }
    while (cursor < end) {
        hash = std::rotl(hash ^ (std::uint64_t(*cursor++) * p5), 11) * p1;
    }
    hash ^= hash >> 33;
    hash *= p2;
    hash ^= hash >> 29;
    hash *= p3;
    return hash ^ (hash >> 32);
}
struct Callable {
    std::string name, wrapper;
};
std::optional<Callable> wrapCallable(std::string_view text, ShaderLanguage language) {
    std::string source(text);
    std::smatch match;
    if (!std::regex_search(source, match, std::regex(R"(^\s*(\w+)\s+(cy_custom_[0-9]+)\(([^)]*)\))")))
        return std::nullopt;
    const bool glsl = language == ShaderLanguage::Glsl;
    std::string resultType = match[1], name = match[2], parameters = match[3], args;
    // Every argument is built from one vec4 varying. Per-argument varyings cannot carry bool,
    // and matrices/doubles span several locations; constructors and casts accept any numeric type.
    std::regex param(R"((\w+)\s+(a[0-9]+))");
    std::size_t index = 0;
    for (auto it = std::sregex_iterator(parameters.begin(), parameters.end(), param);
         it != std::sregex_iterator(); ++it, ++index) {
        std::string type = (*it)[1], lane = std::string("cy_bridge_seed.") + "xyzw"[index % 4];
        if (index)
            args += ", ";
        args += glsl ? type + "(" + lane + ")" : "(" + type + ")" + lane;
    }
    std::string call = name + "(" + args + ")";
    // Reduce the result to at most four lanes so that it can feed the color output.
    std::smatch shape;
    unsigned lanes = 1;
    if (std::regex_match(resultType, shape, std::regex(R"([dbiu]?vec([234]))")) ||
        std::regex_match(resultType, shape,
                         std::regex(R"((?:float|half|double|int|uint|bool|min16float)([234]))")))
        lanes = unsigned(shape.str(1)[0] - '0');
    else if (std::regex_match(resultType, shape, std::regex(R"(d?mat([234])(?:x([234]))?)"))) {
        call += "[0]"; // first column: matCxR has R rows
        lanes = unsigned((shape[2].matched ? shape.str(2) : shape.str(1))[0] - '0');
    } else if (std::regex_match(
                   resultType, shape,
                   std::regex(R"((?:float|half|double|int|uint|bool|min16float)[234]x([234]))"))) {
        call += "[0]"; // first row: TRxC has C columns
        lanes = unsigned(shape.str(1)[0] - '0');
    }
    std::string color = (glsl ? "vec4(" : "float4(") + call +
                        (lanes == 1   ? ", 0.0, 0.0, 1.0)"
                         : lanes == 2 ? ", 0.0, 1.0)"
                         : lanes == 3 ? ", 1.0)"
                                      : ")");
    if (glsl)
        return Callable{name, "#version 450\n" + source +
                                  "\nlayout(location = 0) in vec4 cy_bridge_seed;\n"
                                  "layout(location = 0) out vec4 cy_bridge_color;\n"
                                  "void main() { cy_bridge_color = " +
                                  color + "; }\n"};
    return Callable{
        name, source + "\n" + (language == ShaderLanguage::Slang ? "[shader(\"fragment\")]\n" : "") +
                  "float4 main(float4 cy_bridge_seed : TEXCOORD0) : SV_Target0 { return " + color + "; }\n"};
}
std::optional<std::string> extractCallable(const std::string &source, const std::string &name) {
    std::smatch match;
    auto pattern = std::regex("\\b[[:alnum:]_]+[ \\t\\n]+" + name + "\\s*\\([^)]*\\)\\s*\\{");
    if (!std::regex_search(source, match, pattern))
        return std::nullopt;
    auto start = static_cast<std::size_t>(match.position()),
         pos = start + static_cast<std::size_t>(match.length());
    unsigned depth = 1;
    while (pos < source.size() && depth) {
        if (source[pos] == '{')
            ++depth;
        else if (source[pos] == '}')
            --depth;
        ++pos;
    }
    if (depth)
        return std::nullopt;
    auto function = source.substr(start, pos - start) + "\n";
    auto body = function.find('{');
    auto signature = function.substr(0, body);
    signature = std::regex_replace(signature, std::regex("\\binout\\s+"), "");
    function.replace(0, body, signature);
    return function;
}
} // namespace
ConverterBridge::ConverterBridge(std::shared_ptr<CyShaderConverter::ShaderConverter> c)
    : converter_(std::move(c)) {
    if (!converter_)
        throw std::invalid_argument("ConverterBridge requires a converter");
}
std::optional<std::string> ConverterBridge::transpile(std::string_view source, ShaderLanguage from,
                                                      ShaderLanguage to,
                                                      std::vector<Diagnostic> &diagnostics) {
    auto key = std::to_string(int(from)) + ":" + std::to_string(int(to)) + ":" + std::string(source);
    auto hash = xxh64(key);
    {
        std::lock_guard lock(mutex_);
        auto it = cache_.find(hash);
        if (it != cache_.end())
            for (const auto &entry : it->second)
                if (entry.key == key)
                    return entry.source;
    }
    auto lang = [](ShaderLanguage l) {
        return l == ShaderLanguage::Slang  ? CyShaderConverter::ShaderLanguage::Slang
               : l == ShaderLanguage::Glsl ? CyShaderConverter::ShaderLanguage::Glsl
                                           : CyShaderConverter::ShaderLanguage::Hlsl;
    };
    CyShaderConverter::ConvertOptions options;
    options.sourceLanguage = lang(from);
    options.targetLanguage = lang(to);
    options.stage = CyShaderConverter::ShaderStage::Fragment;
    options.emitReflection = false;
    auto callable = wrapCallable(source, from);
    // Validate the full wrapper through the converter, then retain only its callable helper.
    // Slang output is still usable without a local slang compiler; the source SPIR-V is validated.
    if (to == ShaderLanguage::Slang && !CyShaderConverter::ShaderConverter::Backends().slang)
        options.verifyOutput = false;
    auto result = converter_->Convert(callable ? callable->wrapper : std::string(source), options);
    for (const auto &d : result.diagnostics)
        diagnostics.push_back({d.severity == CyShaderConverter::DiagnosticSeverity::Error ? Severity::Error
                               : d.severity == CyShaderConverter::DiagnosticSeverity::Warning
                                   ? Severity::Warning
                                   : Severity::Info,
                               "converter", d.message, 0, static_cast<int>(d.line)});
    if (!result.success)
        return std::nullopt;
    if (callable) {
        auto helper = extractCallable(result.targetSource, callable->name);
        if (!helper) {
            diagnostics.push_back(
                {Severity::Error, "converter-callable",
                 "Converter did not preserve the callable helper; supply a target-language variant", 0, 0});
            return std::nullopt;
        }
        result.targetSource = *helper;
    }
    {
        std::lock_guard lock(mutex_);
        // Another thread may have converted the same key meanwhile: keep a single entry.
        if (auto it = cache_.find(hash); it != cache_.end())
            for (const auto &entry : it->second)
                if (entry.key == key)
                    return entry.source;
        if (cache_.size() >= 1024)
            cache_.clear();
        cache_[hash].push_back({key, result.targetSource});
    }
    return result.targetSource;
}
std::size_t ConverterBridge::cacheSize() const {
    std::lock_guard lock(mutex_);
    std::size_t count = 0;
    for (const auto &[hash, entries] : cache_) {
        (void)hash;
        count += entries.size();
    }
    return count;
}
} // namespace CyNodalGraphShader
