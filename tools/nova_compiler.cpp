/* ============================================================================
   NOVACPP NATIVE SINGLE-FILE COMPONENT COMPILER (tools/nova_compiler.cpp)
   100% Pure ISO C++17 — Zero Node.js or external dependencies required.
   Transpiles src/**\/*.nova -> build/generated/**\/*.nova.hpp + render/dist/scoped.css

   Supported SFC Blocks:
     <cpp>...</cpp>                  Raw C++17 includes, structs, state, helpers
     <template id="..." class="..." props="...">
       {{ expr }}                    Auto-XSS-escaped C++ expression
       {{{ expr }}}                  Raw unescaped HTML expression
       @if (...) { / @for (...) {    Native C++17 control flow blocks
     </template>
     <style scoped>...</style>       Deterministic hash-scoped CSS
   ============================================================================ */

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static std::string readFile(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return "";
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

static bool writeFileIfChanged(const fs::path& p, const std::string& content) {
    if (fs::exists(p) && readFile(p) == content) return false;
    fs::create_directories(p.parent_path());
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out << content;
    return true;
}

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

static std::string fnv1aHex6(const std::string& input) {
    uint32_t h = 2166136261u;
    for (unsigned char c : input) {
        h ^= c;
        h *= 16777619u;
    }
    std::ostringstream ss;
    ss << std::hex << std::setfill('0') << std::setw(6) << (h & 0xFFFFFFu);
    return ss.str();
}

static std::string toPascalCase(const std::string& stem) {
    std::string out;
    bool cap = true;
    for (unsigned char c : stem) {
        if (std::isalnum(c)) {
            out.push_back(cap ? static_cast<char>(std::toupper(c)) : static_cast<char>(c));
            cap = false;
        } else {
            cap = true;
        }
    }
    return out.empty() ? "NovaComponent" : out;
}

static std::string toKebabCase(const std::string& stem) {
    std::string out;
    for (unsigned char c : stem) {
        if (std::isalnum(c)) out.push_back(static_cast<char>(std::tolower(c)));
        else if (!out.empty() && out.back() != '-') out.push_back('-');
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    return out.empty() ? "nova-comp" : out;
}

static std::string escapeCppRaw(const std::string& str) {
    std::string delim = "nova";
    while (str.find(")" + delim + "\"") != std::string::npos) {
        delim += "x";
    }
    return "R\"" + delim + "(" + str + ")" + delim + "\"";
}

static bool extractTagBlock(const std::string& src, const std::string& tag,
                            std::string& outAttrs, std::string& outBody, size_t& outStartLine) {
    std::string openPrefix = "<" + tag;
    size_t openPos = src.find(openPrefix);
    if (openPos == std::string::npos) return false;

    size_t openEnd = src.find('>', openPos + openPrefix.size());
    if (openEnd == std::string::npos) return false;

    std::string closeTag = "</" + tag + ">";
    size_t closePos = src.find(closeTag, openEnd + 1);
    if (closePos == std::string::npos) return false;

    outAttrs = src.substr(openPos + openPrefix.size(), openEnd - (openPos + openPrefix.size()));
    outBody = src.substr(openEnd + 1, closePos - (openEnd + 1));

    outStartLine = 1;
    for (size_t i = 0; i <= openEnd; ++i) {
        if (src[i] == '\n') outStartLine++;
    }
    return true;
}

static std::map<std::string, std::string> parseAttrs(const std::string& attrStr) {
    std::map<std::string, std::string> attrs;
    std::regex re(R"re(([a-zA-Z0-9_-]+)\s*=\s*(?:"([^"]*)"|'([^']*)'))re");
    for (auto it = std::sregex_iterator(attrStr.begin(), attrStr.end(), re);
         it != std::sregex_iterator(); ++it) {
        std::string key = (*it)[1].str();
        std::string val = (*it)[2].matched ? (*it)[2].str() : (*it)[3].str();
        attrs[key] = val;
    }
    return attrs;
}

static std::string scopeCss(const std::string& css, const std::string& scopeAttr) {
    std::ostringstream out;
    size_t i = 0;
    while (i < css.size()) {
        size_t brace = css.find('{', i);
        if (brace == std::string::npos) {
            out << css.substr(i);
            break;
        }
        std::string selectorPart = trim(css.substr(i, brace - i));
        size_t closeBrace = css.find('}', brace + 1);
        if (closeBrace == std::string::npos) {
            out << css.substr(i);
            break;
        }
        std::string body = css.substr(brace, closeBrace - brace + 1);
        if (selectorPart.empty() || selectorPart[0] == '@' || selectorPart == "from" || selectorPart == "to") {
            out << selectorPart << " " << body << "\n";
        } else {
            std::stringstream ss(selectorPart);
            std::string seg;
            bool first = true;
            while (std::getline(ss, seg, ',')) {
                std::string s = trim(seg);
                if (s.empty()) continue;
                if (!first) out << ", ";
                out << "[" << scopeAttr << "] " << s;
                if (s[0] == '.' || s[0] == '#' || s[0] == ':') {
                    out << ", [" << scopeAttr << "]" << s;
                }
                first = false;
            }
            out << " " << body << "\n";
        }
        i = closeBrace + 1;
    }
    return out.str();
}

static void emitInterpolated(const std::string& line, std::vector<std::string>& out, const std::string& indent) {
    size_t pos = 0;
    while (pos < line.size()) {
        size_t rawStart = line.find("{{{", pos);
        size_t escStart = line.find("{{", pos);
        size_t next = std::min(rawStart, escStart);

        if (next == std::string::npos) {
            out.push_back(indent + "np << " + escapeCppRaw(line.substr(pos)) + ";");
            break;
        }
        if (next > pos) {
            out.push_back(indent + "np << " + escapeCppRaw(line.substr(pos, next - pos)) + ";");
        }
        if (rawStart != std::string::npos && rawStart == next) {
            size_t end = line.find("}}}", rawStart + 3);
            if (end == std::string::npos) {
                out.push_back(indent + "np << " + escapeCppRaw(line.substr(rawStart)) + ";");
                break;
            }
            std::string expr = trim(line.substr(rawStart + 3, end - (rawStart + 3)));
            out.push_back(indent + "np << (" + expr + ");");
            pos = end + 3;
        } else {
            size_t end = line.find("}}", escStart + 2);
            if (end == std::string::npos) {
                out.push_back(indent + "np << " + escapeCppRaw(line.substr(escStart)) + ";");
                break;
            }
            std::string expr = trim(line.substr(escStart + 2, end - (escStart + 2)));
            out.push_back(indent + "np << np::escapeHtml(novaToStr(" + expr + "));");
            pos = end + 2;
        }
    }
}

static bool compileNovaFile(const fs::path& filePath, const std::string& relPath,
                            std::string& outHeader, std::string& outScopedCss) {
    std::string src = readFile(filePath);
    std::string normPath = relPath;
    std::replace(normPath.begin(), normPath.end(), '\\', '/');

    std::string scopeAttr = "data-nv-" + fnv1aHex6(normPath);

    std::string cppAttrs, cppBody;
    size_t cppLine = 1;
    extractTagBlock(src, "cpp", cppAttrs, cppBody, cppLine);
    cppBody = trim(cppBody);

    std::string tplAttrsRaw, tplBody;
    size_t tplStartLine = 1;
    if (!extractTagBlock(src, "template", tplAttrsRaw, tplBody, tplStartLine)) {
        std::cerr << "[nova_compiler] ERROR: " << normPath << ": Missing <template> block.\n";
        return false;
    }

    auto tplAttrs = parseAttrs(tplAttrsRaw);
    std::string stem = filePath.stem().string();
    std::string className = tplAttrs.count("class") ? tplAttrs["class"] : toPascalCase(stem);
    std::string compId    = tplAttrs.count("id")    ? tplAttrs["id"]    : toKebabCase(stem);
    std::string propsDecl = tplAttrs.count("props") ? trim(tplAttrs["props"]) : "";

    std::string styleAttrs, styleBody;
    size_t styleLine = 1;
    bool hasScopedStyle = false;
    if (extractTagBlock(src, "style", styleAttrs, styleBody, styleLine)) {
        styleBody = trim(styleBody);
        if (!styleBody.empty()) {
            hasScopedStyle = (styleAttrs.find("scoped") != std::string::npos);
            outScopedCss = hasScopedStyle ? scopeCss(styleBody, scopeAttr) : styleBody;
        }
    }

    std::vector<std::string> emitted;
    if (hasScopedStyle) {
        emitted.push_back("        np << \"<div " + scopeAttr + ">\";");
    }

    std::istringstream iss(tplBody);
    std::string rawLine;
    size_t lineNum = tplStartLine;
    int braceDepth = 0;

    while (std::getline(iss, rawLine)) {
        if (!rawLine.empty() && rawLine.back() == '\r') rawLine.pop_back();
        std::string t = trim(rawLine);
        if (!t.empty()) {
            if (t.rfind("@if", 0) == 0 || t.rfind("@for", 0) == 0) {
                emitted.push_back("#line " + std::to_string(lineNum) + " \"" + normPath + "\"");
                emitted.push_back("        " + t.substr(1));
                if (!t.empty() && t.back() == '{') braceDepth++;
            } else if (t.rfind("} @else", 0) == 0 || t.rfind("}@else", 0) == 0) {
                size_t atPos = t.find("@else");
                std::string fixed = t;
                fixed.replace(atPos, 5, "else");
                emitted.push_back("#line " + std::to_string(lineNum) + " \"" + normPath + "\"");
                emitted.push_back("        " + fixed);
            } else if (t.rfind("@else", 0) == 0) {
                emitted.push_back("#line " + std::to_string(lineNum) + " \"" + normPath + "\"");
                emitted.push_back("        " + t.substr(1));
            } else if (t == "}" && braceDepth > 0) {
                emitted.push_back("        }");
                braceDepth--;
            } else {
                emitted.push_back("#line " + std::to_string(lineNum) + " \"" + normPath + "\"");
                emitInterpolated(rawLine + "\n", emitted, "        ");
            }
        }
        lineNum++;
    }

    if (braceDepth != 0) {
        std::cerr << "[nova_compiler] ERROR: " << normPath << ": Unbalanced @if/@for braces.\n";
        return false;
    }

    if (hasScopedStyle) {
        emitted.push_back("        np << \"</div>\";");
    }

    std::ostringstream hdr;
    hdr << "// AUTO-GENERATED by native C++17 nova_compiler from " << normPath << "\n"
        << "#pragma once\n"
        << "#include \"novacpp/html.hpp\"\n"
        << "#include <sstream>\n"
        << "#include <string>\n"
        << "#include <type_traits>\n\n"
        << "namespace {\n"
        << "template <typename T>\n"
        << "inline std::string novaToStr(const T& v) {\n"
        << "    if constexpr (std::is_same_v<std::decay_t<T>, std::string>) return v;\n"
        << "    else if constexpr (std::is_convertible_v<T, std::string>) return std::string(v);\n"
        << "    else { std::ostringstream oss; oss << v; return oss.str(); }\n"
        << "}\n"
        << "} // anonymous namespace\n\n";

    if (!cppBody.empty()) hdr << cppBody << "\n\n";

    hdr << "class " << className << " : public np::Component {\n"
        << "public:\n"
        << "    " << className << "() : Component(\"" << compId << "\") {}\n\n"
        << "    void render(np::RenderContext& np) override {\n";
    if (propsDecl.empty()) {
        for (const auto& l : emitted) hdr << l << "\n";
    } else {
        hdr << "        (void)np;\n";
    }
    hdr << "    }\n";

    if (!propsDecl.empty()) {
        hdr << "\n    static void renderWithProps(np::RenderContext& np, " << propsDecl << ") {\n";
        for (const auto& l : emitted) hdr << l << "\n";
        hdr << "    }\n";
    }
    hdr << "};\n";

    outHeader = hdr.str();
    return true;
}

int main(int argc, char** argv) {
    fs::path srcDir       = (argc > 1) ? fs::path(argv[1]) : fs::path("src");
    fs::path outGenDir    = (argc > 2) ? fs::path(argv[2]) : fs::path("build/generated");
    fs::path scopedCssOut = (argc > 3) ? fs::path(argv[3]) : fs::path("render/dist/scoped.css");

    if (!fs::exists(srcDir)) return 0;

    std::vector<fs::path> novaFiles;
    for (const auto& entry : fs::recursive_directory_iterator(srcDir)) {
        if (entry.is_regular_file() && entry.path().extension() == ".nova") {
            novaFiles.push_back(entry.path());
        }
    }
    std::sort(novaFiles.begin(), novaFiles.end());

    std::ostringstream allCss;
    int compiled = 0;

    for (const auto& file : novaFiles) {
        std::string rel = fs::relative(file, srcDir).string();
        std::string header, css;
        if (!compileNovaFile(file, rel, header, css)) {
            return 1;
        }
        fs::path outPath = outGenDir / (rel + ".hpp");
        writeFileIfChanged(outPath, header);
        if (!css.empty()) {
            allCss << "/* Scoped styles from " << rel << " */\n" << css << "\n";
        }
        compiled++;
    }

    if (compiled > 0) {
        writeFileIfChanged(scopedCssOut, allCss.str());
        std::cout << "[nova_compiler] Compiled " << compiled
                  << " .nova component(s) into " << outGenDir.string() << std::endl;
    }
    return 0;
}
