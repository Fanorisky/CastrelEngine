#include "syntax.hpp"
#include <cfloat>
#include <charconv>
#include <utility>

namespace castrel::rksl {
namespace {
struct Token {
    enum Kind { End, Name, Int, Float, Symbol };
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

std::vector<Token> tokenize(std::string_view source, const std::string& file) {
    std::vector<Token> tokens;
    Loc at;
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
    Type type() {
        const auto& token = now();
        const auto found = typeNamed(token.text);
        if (token.kind != Token::Name || !found) error("unknown type '" + token.text + "'");
        ++next;
        return *found;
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
        } else {
            result = make(Expr::Name, token.loc, identifier("an expression"));
            if (at("(") && !now().newline) {
                ++next;
                ++brackets;
                result->kind = Expr::Call;
                if (!at(")")) do {
                        if (at(")")) break;
                        result->args.push_back(expression());
                    } while (eat(","));
                expect(")");
                --brackets;
            }
        }
        while (true) {
            const auto loc = now().loc;
            if (eat(".")) {
                const auto name = now().loc;
                auto field = make(Expr::Field, name, identifier("a field name"));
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
        Stmt result{Stmt::If, loc, {}};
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
        Stmt result{Stmt::Evaluate, token.loc, {}};
        if (at("{")) {
            result.kind = Stmt::Scope;
            result.body = block();
            return result;
        }
        if (eat("if")) return conditional(token.loc);
        if (eat("while")) {
            result.kind = Stmt::While;
            result.value = expression();
            result.body = block();
            return result;
        }
        if (eat("for")) {
            result.kind = Stmt::For;
            result.text = identifier("a loop variable");
            expect("in");
            result.value = expression();
            expect("..");
            result.end = expression();
            result.body = block();
            return result;
        }
        if (at("let") || at("var")) {
            result.kind = Stmt::Declare;
            result.mutates = at("var");
            ++next;
            result.loc = now().loc;
            result.text = identifier("a variable name");
            if (eat(":")) result.declared = type();
            expect("=");
            result.value = expression();
        } else if (eat("return")) {
            result.kind = Stmt::Return;
            if (!now().newline && !at("}") && !at(";")) result.value = expression();
        } else if (eat("break")) {
            result.kind = Stmt::Break;
        } else if (eat("continue")) {
            result.kind = Stmt::Continue;
        } else if (eat("discard")) {
            result.kind = Stmt::Discard;
        } else {
            result.value = expression();
            for (auto op : {"=", "+=", "-=", "*=", "/="})
                if (eat(op)) {
                    result.kind = Stmt::Assign;
                    result.text = op;
                    result.target = std::move(result.value);
                    result.value = expression();
                    break;
                }
        }
        endStatement();
        return result;
    }

    Function function(Function::Stage stage) {
        expect("fn");
        Function result{stage, {}, now().loc, {}, Type::Void, {}};
        result.name = identifier("a function name");
        expect("(");
        while (!at(")")) {
            Param param{{}, Type::Void, now().loc};
            param.name = identifier("a parameter name");
            expect(":");
            param.type = type();
            result.params.push_back(std::move(param));
            if (!eat(",")) break;
        }
        expect(")");
        if (eat("->")) result.result = type();
        result.body = block();
        return result;
    }

  public:
    Parser(std::string_view source, const std::string& path)
        : file(path), tokens(tokenize(source, path)) {}
    Module parse() {
        Module module;
        module.file = file;
        module.loc = now().loc;
        expect("shader");
        module.name = identifier("a shader name");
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
            if (at("fn")) {
                module.functions.push_back(function(Function::Helper));
                continue;
            }
            Global global{Global::Uniform, {}, {}};
            if (eat("const")) global.kind = Global::Constant;
            else if (eat("varying")) global.kind = Global::Varying;
            else if (!eat("uniform"))
                error("expected uniform, varying, const, fn, vertex fn, or fragment fn");
            global.loc = now().loc;
            global.name = identifier("a name");
            if (global.kind != Global::Constant || at(":")) {
                expect(":");
                global.declared = type();
            }
            if (global.kind == Global::Constant) expect("=");
            else if (at("=") && global.kind == Global::Varying)
                error("a varying gets its value in the vertex stage");
            if (global.kind == Global::Constant || eat("=")) global.value = expression();
            endStatement();
            module.globals.push_back(std::move(global));
        }
        if (now().kind != Token::End) error("a file holds one shader");
        return module;
    }
};
} // namespace

Module parse(std::string_view source, const std::string& file) {
    if (source.size() > 256 * 1024) fail(file, {}, "the source exceeds 256 KiB");
    return Parser(source, file).parse();
}
} // namespace castrel::rksl
