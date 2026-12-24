#include "syntax.hpp"
#include <cfloat>
#include <charconv>
#include <utility>

namespace castrel::rksl {
namespace {
struct Token {
    enum Kind { End, Name, Int, Float, Symbol, Text };
    Kind kind = End;
    std::string text;
    Loc loc;
    bool newline = false; // Whether a line break comes before the token.
};
bool letter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}
bool digit(char c) {
    return c >= '0' && c <= '9';
}

std::vector<Token> tokenize(std::string_view source, const std::string& file, int index) {
    std::vector<Token> tokens;
    Loc at{1, 1, index};
    size_t i = 0;
    bool newline = false;
    auto step = [&] {
        if (source[i++] == '\n') {
            ++at.line;
            at.column = 1;
            newline = true;
        } else
            ++at.column;
    };
    auto peek = [&](size_t offset) { return i + offset < source.size() ? source[i + offset] : '\0'; };
    if (source.starts_with("\xef\xbb\xbf")) i = 3;
    while (i < source.size()) {
        const char c = source[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            step();
            continue;
        }
        if (c == '/' && peek(1) == '/') {
            while (i < source.size() && source[i] != '\n')
                step();
            continue;
        }
        if (c == '/' && peek(1) == '*') {
            const Loc start = at;
            step();
            step();
            while (i < source.size() && !(source[i] == '*' && peek(1) == '/'))
                step();
            if (i >= source.size()) fail(file, start, "unterminated comment");
            step();
            step();
            continue;
        }
        Token token{Token::Symbol, {}, at, newline};
        newline = false;
        const size_t start = i;
        if (letter(c)) {
            token.kind = Token::Name;
            while (letter(peek(0)) || digit(peek(0)))
                step();
        } else if (digit(c)) {
            token.kind = Token::Int;
            if (c == '0' && (peek(1) == 'x' || peek(1) == 'X')) {
                step();
                step();
                while (digit(peek(0)) || letter(peek(0)))
                    step();
            } else {
                while (digit(peek(0)))
                    step();
                if (peek(0) == '.' && digit(peek(1))) {
                    token.kind = Token::Float;
                    step();
                    while (digit(peek(0)))
                        step();
                }
                if (peek(0) == 'e' || peek(0) == 'E') {
                    token.kind = Token::Float;
                    step();
                    if (peek(0) == '+' || peek(0) == '-') step();
                    if (!digit(peek(0))) fail(file, token.loc, "invalid number");
                    while (digit(peek(0)))
                        step();
                }
                if (letter(peek(0))) fail(file, token.loc, "invalid number");
            }
        } else if (c == '"') {
            token.kind = Token::Text;
            step();
            while (peek(0) != '"') {
                if (peek(0) == '\0' || peek(0) == '\n') fail(file, token.loc, "unterminated string");
                step();
            }
            step();
            token.text = source.substr(start + 1, i - start - 2);
            tokens.push_back(std::move(token));
            continue;
        } else {
            static constexpr std::string_view pairs[] = {"->", "==", "!=", "<=", ">=", "&&", "||",
                                                         "+=", "-=", "*=", "/=", ".."};
            size_t length = 1;
            for (auto pair : pairs)
                if (source.substr(i).starts_with(pair)) length = 2;
            if (length == 1 && std::string_view("(){}[],.:;=<>+-*/%!").find(c) == std::string_view::npos)
                fail(file, at, static_cast<unsigned char>(c) < 128
                                   ? std::string("unexpected character '") + c + "'"
                                   : "names use ASCII letters, digits and _");
            for (; length; --length)
                step();
        }
        token.text = source.substr(start, i - start);
        tokens.push_back(std::move(token));
    }
    tokens.push_back({Token::End, "end of file", at, true});
    return tokens;
}

class Parser {
    const std::string& file;
    std::vector<Token> tokens;
    size_t next = 0;
    int depth = 0, brackets = 0;

    struct Nested {
        int& depth;
        Nested(Parser& p, int limit = 64) : depth(p.depth) {
            if (++depth > limit) p.error("the code is nested too deeply");
        }
        ~Nested() { --depth; }
    };
    const Token& now() const { return tokens[next]; }
    [[noreturn]] void error(const std::string& message) const { fail(file, now().loc, message); }
    bool at(std::string_view text) const {
        return now().text == text && (now().kind == Token::Symbol || now().kind == Token::Name);
    }
    bool eat(std::string_view text) {
        if (!at(text)) return false;
        ++next;
        return true;
    }
    void expect(std::string_view text) {
        if (!eat(text)) error("expected '" + std::string(text) + "' before '" + now().text + "'");
    }
    std::string identifier(const char* what) {
        static constexpr std::string_view keywords[] = {
            "shader", "uniform", "varying", "const",  "fn",       "vertex",  "fragment", "let",
            "var",    "if",      "else",    "while",  "for",      "in",      "return",   "break",
            "true",   "false",   "continue", "discard"};
        const auto& token = now();
        if (token.kind != Token::Name) error(std::string("expected ") + what);
        for (auto word : keywords)
            if (token.text == word) error("'" + token.text + "' is a reserved word");
        if (token.text.front() == '_' || token.text.find("__") != std::string::npos ||
            token.text.size() > 64)
            error("names are at most 64 characters, without a leading '_' or a double '__'");
        return tokens[next++].text;
    }
    TypeRef type() {
        TypeRef result{{}, {}, now().loc};
        if (now().kind != Token::Name) error("unknown type '" + now().text + "'");
        result.text = tokens[next++].text;
        if (eat(".")) {
            result.space = std::move(result.text);
            result.text = identifier("a type name");
        }
        if (at("[") && !now().newline) {
            ++next;
            ++brackets;
            result.count = expression();
            expect("]");
            --brackets;
        }
        return result;
    }
    void endStatement() {
        if (eat(";") || now().newline || at("}")) return;
        error("expected a new line or ';' before '" + now().text + "'");
    }
    ExprPtr make(Expr::Kind kind, Loc loc, std::string text) {
        return std::make_unique<Expr>(Expr{kind, loc, std::move(text)});
    }

    ExprPtr number() {
        const auto token = tokens[next++];
        auto result = make(token.kind == Token::Int ? Expr::Int : Expr::Float, token.loc, token.text);
        const auto* begin = token.text.data();
        const auto* end = begin + token.text.size();
        if (token.kind == Token::Float) {
            const auto parsed = std::from_chars(begin, end, result->number);
            if (parsed.ec != std::errc() || parsed.ptr != end || result->number > FLT_MAX)
                fail(file, token.loc, "number outside the Float range");
            return result;
        }
        const bool hex = token.text.size() > 1 && (token.text[1] == 'x' || token.text[1] == 'X');
        int64_t value = 0;
        const auto parsed = std::from_chars(begin + (hex ? 2 : 0), end, value, hex ? 16 : 10);
        if (parsed.ec != std::errc() || parsed.ptr != end || value > INT32_MAX)
            fail(file, token.loc, "integers must fit in 32 bits");
        result->number = double(value);
        return result;
    }
    void arguments(Expr& to, std::string_view close) {
        while (!at(close)) {
            to.args.push_back(expression());
            if (!eat(",")) break;
        }
        expect(close);
        --brackets;
    }
    ExprPtr primary() {
        const auto token = now();
        ExprPtr result;
        if (token.kind == Token::Int || token.kind == Token::Float) {
            result = number();
        } else if (at("true") || at("false")) {
            ++next;
            result = make(Expr::Bool, token.loc, token.text);
        } else if (eat("(")) {
            ++brackets;
            result = expression();
            expect(")");
            --brackets;
        } else if (eat("[")) {
            ++brackets;
            result = make(Expr::List, token.loc, "[");
            arguments(*result, "]");
        } else {
            // Tests call the stages by these words.
            const bool stage = (at("vertex") || at("fragment")) && tokens[next + 1].text == "(";
            result = make(Expr::Name, token.loc, stage ? tokens[next++].text : identifier("an expression"));
            if (at("(") && !now().newline) {
                ++next;
                ++brackets;
                result->kind = Expr::Call;
                arguments(*result, ")");
            }
        }
        while (true) {
            const auto loc = now().loc;
            if (eat(".")) {
                const auto name = now().loc;
                auto field = make(Expr::Field, name, identifier("a field name"));
                if (result->kind == Expr::Name && at("(") && !now().newline) {
                    ++next;
                    ++brackets;
                    field->kind = Expr::Call;
                    field->space = result->text;
                    arguments(*field, ")");
                    result = std::move(field);
                    continue;
                }
                field->args.push_back(std::move(result));
                result = std::move(field);
            } else if (at("[") && (brackets || !now().newline)) {
                ++next;
                ++brackets;
                auto index = make(Expr::Index, loc, "[");
                index->args.push_back(std::move(result));
                index->args.push_back(expression());
                expect("]");
                --brackets;
                result = std::move(index);
            } else
                return result;
        }
    }
    ExprPtr unary() {
        Nested guard(*this);
        const auto token = now();
        if (eat("-") || eat("!")) {
            auto result = make(Expr::Unary, token.loc, token.text);
            result->args.push_back(unary());
            return result;
        }
        return primary();
    }
    static int precedence(std::string_view op) {
        if (op == "||") return 1;
        if (op == "&&") return 2;
        if (op == "==" || op == "!=") return 3;
        if (op == "<" || op == "<=" || op == ">" || op == ">=") return 4;
        if (op == "+" || op == "-") return 5;
        if (op == "*" || op == "/" || op == "%") return 6;
        return 0;
    }
    ExprPtr expression(int minimum = 1) {
        Nested guard(*this);
        auto left = unary();
        int chain = 0;
        while (now().kind == Token::Symbol && (brackets || !now().newline)) {
            const int level = precedence(now().text);
            if (!level || level < minimum) break;
            if (++chain > 256) error("the expression is too long");
            const auto token = tokens[next++];
            auto binary = make(Expr::Binary, token.loc, token.text);
            binary->args.push_back(std::move(left));
            binary->args.push_back(expression(level + 1));
            left = std::move(binary);
        }
        return left;
    }

    Block block() {
        Nested guard(*this);
        const int outer = std::exchange(brackets, 0);
        const auto open = now().loc;
        expect("{");
        Block body;
        while (!at("}")) {
            if (now().kind == Token::End) fail(file, open, "this '{' has no matching '}'");
            if (eat(";")) continue;
            body.push_back(statement());
        }
        ++next;
        brackets = outer;
        return body;
    }
    Stmt conditional(Loc loc) {
        Nested guard(*this);
        Stmt result{ir::Step::If, loc, {}};
        result.value = expression();
        result.body = block();
        const auto otherwise = now().loc;
        if (eat("else")) {
            if (eat("if"))
                result.other.push_back(conditional(otherwise));
            else
                result.other = block();
        }
        return result;
    }
    Stmt statement() {
        const auto token = now();
        Stmt result{ir::Step::Evaluate, token.loc, {}};
        if (at("{")) {
            result.kind = ir::Step::Scope;
            result.body = block();
            return result;
        }
        if (eat("if")) return conditional(token.loc);
        if (eat("while")) {
            result.kind = ir::Step::While;
            result.value = expression();
            result.body = block();
            return result;
        }
        if (eat("for")) {
            result.kind = ir::Step::For;
            result.text = identifier("a loop variable");
            expect("in");
            result.value = expression();
            expect("..");
            result.end = expression();
            result.body = block();
            return result;
        }
        if (at("let") || at("var")) {
            result.kind = ir::Step::Declare;
            result.mutates = at("var");
            ++next;
            result.loc = now().loc;
            result.text = identifier("a variable name");
            if (eat(":")) result.declared = type();
            // A declared type without a value starts at zero.
            if (!result.declared || at("=")) {
                expect("=");
                result.value = expression();
            }
        } else if (eat("return")) {
            result.kind = ir::Step::Return;
            if (!now().newline && !at("}") && !at(";")) result.value = expression();
        } else if (eat("break")) {
            result.kind = ir::Step::Break;
        } else if (eat("continue")) {
            result.kind = ir::Step::Continue;
        } else if (eat("discard")) {
            result.kind = ir::Step::Discard;
        } else {
            result.value = expression();
            for (auto op : {"=", "+=", "-=", "*=", "/="})
                if (eat(op)) {
                    result.kind = ir::Step::Assign;
                    result.text = op;
                    result.target = std::move(result.value);
                    result.value = expression();
                    break;
                }
        }
        endStatement();
        return result;
    }

    Param member(const char* what) {
        const auto loc = now().loc;
        auto name = identifier(what);
        expect(":");
        return {std::move(name), type(), loc};
    }
    Struct structure() {
        Struct result{{}, now().loc};
        result.name = identifier("a struct name");
        expect("{");
        while (!at("}")) {
            if (eat(",") || eat(";")) continue;
            result.fields.push_back(member("a field name"));
            if (!at(",")) endStatement();
        }
        ++next;
        return result;
    }
    Import import() {
        Import result{{}, {}, {}, now().loc};
        if (now().kind == Token::Text) {
            result.path = tokens[next++].text;
            if (result.path.empty()) fail(file, result.loc, "the path is empty");
        } else
            result.name = identifier("a module name or a path in quotes");
        if (eat("as")) result.alias = identifier("a name for the module");
        endStatement();
        return result;
    }
    Function test() {
        Function result{Function::Test, {}, now().loc};
        if (now().kind != Token::Text) error("a test needs a name in quotes");
        result.name = tokens[next++].text;
        result.body = block();
        return result;
    }
    // Words that only have a meaning in this place, so older shaders can use them as names.
    bool word(std::string_view text) {
        if (!at(text) || tokens[next + 1].newline) return false;
        ++next;
        return true;
    }
    Function function(Function::Stage stage) {
        expect("fn");
        Function result{stage, {}, now().loc};
        result.name = identifier("a function name");
        expect("(");
        while (!at(")")) {
            result.params.push_back(member("a parameter name"));
            if (!eat(",")) break;
        }
        expect(")");
        if (eat("->")) result.result = type();
        result.body = block();
        return result;
    }

  public:
    Parser(std::string_view source, const std::string& path, int index)
        : file(path), tokens(tokenize(source, path, index)) {}
    Module parse() {
        Module module;
        while (eat("import"))
            module.imports.push_back(import());
        module.loc = now().loc;
        if (eat("module")) module.library = true;
        else if (word("kernel"))
            module.kernel = true;
        else expect("shader");
        module.name = identifier(module.library  ? "a module name"
                                 : module.kernel ? "a kernel name"
                                                 : "a shader name");
        expect("{");
        while (!eat("}")) {
            if (eat(";")) continue;
            const auto token = now();
            if (at("vertex") || at("fragment")) {
                ++next;
                module.functions.push_back(
                    function(token.text == "vertex" ? Function::Vertex : Function::Fragment));
                continue;
            }
            if (at("compute") && !tokens[next + 1].newline) {
                ++next;
                std::vector<ExprPtr> group;
                if (eat("(")) {
                    do
                        group.push_back(expression());
                    while (eat(","));
                    expect(")");
                    if (group.size() > 3)
                        fail(file, token.loc, "a workgroup has up to three sizes");
                }
                module.functions.push_back(function(Function::Compute));
                module.functions.back().group = std::move(group);
                continue;
            }
            if (at("fn")) {
                module.functions.push_back(function(Function::Helper));
                continue;
            }
            if (word("struct")) {
                module.structs.push_back(structure());
                continue;
            }
            if (word("test")) {
                module.functions.push_back(test());
                continue;
            }
            Global global{Global::Uniform, {}, {}};
            if (eat("const")) global.kind = Global::Constant;
            else if (eat("varying")) global.kind = Global::Varying;
            else if (word("shared")) {
                global.shared = true;
                global.kind = eat("varying") ? Global::Varying : Global::Shared;
            } else if (word("buffer")) {
                global.kind = Global::Buffer;
                global.mutates = at("mut") && tokens[next + 1].kind == Token::Name;
                if (global.mutates) ++next;
            } else if (word("image")) {
                expect("mut");
                global.kind = Global::Image;
            } else if (word("workgroup"))
                global.kind = Global::Group;
            else if (word("option")) global.kind = Global::Option;
            else if (word("instance")) global.kind = Global::Instance;
            else if (!eat("uniform"))
                error("expected uniform, varying, shared, buffer, image, workgroup, const, option, "
                      "instance, "
                      "struct, fn, vertex fn, fragment fn, compute fn, or test");
            global.loc = now().loc;
            global.name = identifier("a name");
            if (global.kind == Global::Image) {
            } else if (global.kind != Global::Constant || at(":")) {
                expect(":");
                const bool list = global.kind == Global::Buffer;
                if (list) expect("[");
                global.declared = type();
                if (list) expect("]");
            }
            if (global.kind == Global::Constant || global.kind == Global::Option) expect("=");
            else if (at("=") && global.kind == Global::Varying && !global.shared)
                error("a varying gets its value in the vertex stage");
            if (global.kind == Global::Constant || global.kind == Global::Option || eat("="))
                global.value = expression();
            if (global.kind == Global::Option && eat("in")) {
                global.low = expression();
                expect("..");
                global.high = expression();
            }
            endStatement();
            module.globals.push_back(std::move(global));
        }
        if (now().kind != Token::End)
            error(module.library  ? "a file holds one module"
                  : module.kernel ? "a file holds one kernel"
                                  : "a file holds one shader");
        return module;
    }
};
} // namespace

Module parse(std::string_view source, const std::string& file, int index) {
    if (source.size() > 256 * 1024) fail(file, {}, "the source exceeds 256 KiB");
    return Parser(source, file, index).parse();
}
} // namespace castrel::rksl
