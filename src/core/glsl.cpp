#include "effectprogram.h"
#include <cctype>
#include <cstring>

namespace effects {
namespace {

struct Type {
    std::string name;
    bool isArray = false;
};

class Rewriter {
public:
    Rewriter(const std::string &in, bool isVertex) : in_(in), isVertex_(isVertex) {}

    Shader Run() {
        while (at_ < in_.size()) Step();
        return {out_, samplers_};
    }

private:
    struct Value {
        size_t start = std::string::npos;
        Type type;
        bool IsKnown() const { return start != std::string::npos && !type.name.empty(); }
    };
    struct Open {
        char bracket;
        Value value;
    };

    static bool IsWord(char c) { return isalnum(static_cast<unsigned char>(c)) || c == '_'; }
    static bool IsScalar(const std::string &type) { return type == "float" || type == "int" || type == "uint" || type == "bool"; }
    static int Components(const std::string &type) {
        const size_t vec = type.find("vec");
        return vec == std::string::npos || vec > 1 || type.size() != vec + 4 ? 0 : type.back() - '0';
    }
    static std::string ScalarOf(const std::string &vector) {
        return vector[0] == 'v' ? "float" : vector[0] == 'i' ? "int" : vector[0] == 'u' ? "uint" : "bool";
    }
    static std::string VectorOf(const std::string &scalar, size_t size) {
        const std::string prefix = scalar == "float" ? "" : scalar.substr(0, 1);
        return prefix + "vec" + std::to_string(size);
    }
    bool IsType(const std::string &word) const { return IsScalar(word) || Components(word) || word.rfind("mat", 0) == 0 || structs_.count(word); }

    static Type ElementOf(const Type &type) {
        if (type.isArray) return {type.name};
        if (Components(type.name)) return {ScalarOf(type.name)};
        const bool isMatrix = type.name.rfind("mat", 0) == 0 && type.name.size() == 6;
        return {isMatrix ? "vec" + type.name.substr(5) : ""};
    }

    size_t SkipSpace(size_t at) const {
        while (at < in_.size() && isspace(static_cast<unsigned char>(in_[at]))) at++;
        return at;
    }
    std::string WordAt(size_t at) const {
        size_t end = at;
        while (end < in_.size() && IsWord(in_[end])) end++;
        return in_.substr(at, end - at);
    }

    void Step() {
        const char c = in_[at_];
        const bool startsLine = !at_ || in_[at_ - 1] == '\n';
        if (startsLine && in_[SkipSpace(at_)] == '#') return TakeDirective();
        if (isdigit(static_cast<unsigned char>(c)) || (c == '.' && isdigit(static_cast<unsigned char>(in_[at_ + 1])) && !last_.IsKnown())) return TakeNumber();
        if (IsWord(c)) return TakeWord();
        if (c == '.' && last_.IsKnown()) return TakeMember();
        at_++;
        if (isspace(static_cast<unsigned char>(c))) {
            out_ += c;
            return;
        }
        if (c == '(' || c == '[') {
            open_.push_back({c, c == '[' ? Value{last_.start, ElementOf(last_.type)} : called_});
            out_ += c;
            last_ = called_ = {};
            return;
        }
        if ((c == ')' || c == ']') && !open_.empty()) {
            out_ += c;
            last_ = open_.back().value;
            open_.pop_back();
            return;
        }
        if (c == '}') inStruct_.clear();
        out_ += c;
        last_ = {};
    }

    void TakeDirective() {
        const size_t end = std::min(in_.find('\n', at_), in_.size() - 1) + 1;
        std::string line = in_.substr(at_, end - at_);
        at_ = end;
        if (line.rfind("#version", 0) == 0) line = "#version 410 core\n";
        else if (line.find("GL_EXT_control_flow_attributes") != std::string::npos) line = line.rfind("#extension", 0) == 0 ? "" : "#if 0\n";
        else if (line.find("GL_ARB_derivative_control") != std::string::npos)
            line += "#ifndef GL_ARB_derivative_control\n#define dFdxFine dFdx\n#define dFdyFine dFdy\n#define fwidthFine fwidth\n"
                    "#define dFdxCoarse dFdx\n#define dFdyCoarse dFdy\n#define fwidthCoarse fwidth\n#endif\n";
        out_ += line;
    }

    void TakeNumber() {
        const size_t start = at_;
        while (at_ < in_.size() && (IsWord(in_[at_]) || in_[at_] == '.' || (strchr("+-", in_[at_]) && strchr("eE", in_[at_ - 1]) && in_.compare(start, 2, "0x")))) at_++;
        out_ += in_.substr(start, at_ - start);
        last_ = {};
    }

    void TakeWord() {
        const std::string word = WordAt(at_);
        const size_t start = out_.size(), next = SkipSpace(at_ + word.size());
        at_ += word.size();
        last_ = called_ = {};
        if (word == "layout") return TakeLayout();
        if (word == "struct") {
            inStruct_ = WordAt(next);
            structs_[inStruct_];
        }
        if (word == "return" || word == "in" || word == "out" || word == "inout" || word == "const") {
            out_ += word;
            return;
        }
        if (IsType(word)) {
            out_ += word;
            if (in_[next] == '(') called_ = {start, {word}};
            else if (IsWord(in_[next])) TakeDeclared(word, next);
            return;
        }
        out_ += Renamed(word);
        const auto variable = variables_.find(word);
        if (variable != variables_.end()) last_ = {start, variable->second};
    }

    void TakeDeclared(const std::string &type, size_t next) {
        const std::string name = WordAt(next);
        const size_t after = SkipSpace(next + name.size());
        if (in_[after] == '(') return;
        const Type declared{type, in_[after] == '['};
        if (inStruct_.empty()) variables_[name] = declared;
        else structs_[inStruct_][name] = declared;
        out_ += in_.substr(at_, next - at_) + Renamed(name);
        at_ = next + name.size();
    }

    void TakeLayout() {
        const size_t open = in_.find('(', at_), close = in_.find(')', at_);
        std::string kept;
        int binding = -1;
        for (size_t from = open + 1; from < close;) {
            const size_t comma = std::min(in_.find(',', from), close);
            const size_t first = SkipSpace(from);
            const std::string one = in_.substr(first, comma - first);
            if (one.rfind("binding", 0) == 0) binding = atoi(one.c_str() + one.find('=') + 1);
            else kept += (kept.empty() ? "" : ", ") + one;
            from = comma + 1;
        }
        at_ = close + 1;
        if (!kept.empty()) out_ += "layout(" + kept + ")";
        const std::string rest = in_.substr(at_, in_.find_first_of(";{", at_) - at_);
        if (binding < 0 || rest.find("sampler") == std::string::npos) return;
        samplers_.push_back({rest.substr(rest.find_last_of(' ') + 1), binding});
    }

    void TakeMember() {
        const std::string name = WordAt(at_ + 1);
        at_ += 1 + name.size();
        if (const auto known = structs_.find(last_.type.name); known != structs_.end()) {
            const auto member = known->second.find(name);
            last_.type = member == known->second.end() ? Type{} : member->second;
            out_ += "." + name;
            return;
        }
        const bool isNumber = !last_.type.isArray && IsScalar(last_.type.name);
        if (isNumber && name.size() > 1) {
            last_.type.name = VectorOf(last_.type.name, name.size());
            out_.insert(last_.start, last_.type.name + "(");
            out_ += ")";
        } else if (!isNumber) {
            out_ += "." + name;
            const std::string scalar = Components(last_.type.name) ? ScalarOf(last_.type.name) : "";
            last_.type = {scalar.empty() || name.size() == 1 ? scalar : VectorOf(scalar, name.size())};
        }
    }

    std::string Renamed(const std::string &word) const {
        const std::string between = isVertex_ ? "_out_" : "_in_";
        return word.rfind(between, 0) == 0 ? "_between_" + word.substr(between.size()) : word;
    }

    const std::string &in_;
    const bool isVertex_;
    size_t at_ = 0;
    std::string out_, inStruct_;
    std::map<std::string, Type> variables_;
    std::map<std::string, std::map<std::string, Type>> structs_;
    std::vector<Open> open_;
    Value last_, called_;
    std::vector<std::pair<std::string, int>> samplers_;
};

}

Shader ToOpenGl41(const std::string &text, bool isVertex) { return Rewriter(text, isVertex).Run(); }

}
