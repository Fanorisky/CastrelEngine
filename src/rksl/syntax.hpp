#pragma once
#include "rksl.hpp"
#include <memory>
#include <optional>

namespace castrel::rksl {
struct Loc {
    int line = 1, column = 1;
};
struct Expr;
using ExprPtr = std::unique_ptr<Expr>;
struct Expr {
    enum Kind { Int, Float, Bool, Name, Field, Index, Call, Unary, Binary };
    // What a name or call means, filled in by the checker.
    enum Ref { None, Local, Uniform, EngineTexture, Constant, Varying, Function, Builtin, Construct };
    Kind kind;
    Loc loc;
    std::string text; // A name, field, or operator.
    double number = 0;
    std::vector<ExprPtr> args{};
    Type type = Type::Void;
    Ref ref = None;
    int id = -1; // The local or function that a name refers to.
};
struct Stmt;
using Block = std::vector<Stmt>;
struct Stmt {
    enum Kind { Declare, Assign, Evaluate, If, While, For, Return, Break, Continue, Discard, Scope };
    Kind kind;
    Loc loc;
    std::string text; // A name or an assignment operator.
    bool mutates = false;
    std::optional<Type> declared{};
    ExprPtr target{}, value{}, end{};
    Block body{}, other{};
    int id = -1;
};
struct Param {
    std::string name;
    Type type;
    Loc loc;
};
struct Function {
    enum Stage { Helper, Vertex, Fragment };
    Stage stage = Helper;
    std::string name;
    Loc loc;
    std::vector<Param> params;
    Type result = Type::Void;
    Block body;
    std::vector<int> calls{};
    // The first use of an operation that only fragment shaders support.
    std::optional<Loc> fragmentOnly{};
    std::string fragmentReason{};
    std::vector<int> uniforms{};
    bool texture = false;
};
struct Global {
    enum Kind { Uniform, Constant, Varying };
    Kind kind;
    std::string name;
    Loc loc;
    std::optional<Type> declared{};
    ExprPtr value{};
    Type type = Type::Void;
};
// The checker turns the syntax tree into typed IR in place.
struct Module {
    std::string file, name;
    Loc loc;
    std::vector<Global> globals;
    std::vector<Function> functions;
    int vertex = -1, fragment = -1;
    Shader info;
};

[[noreturn]] inline void fail(const std::string& file, Loc at, const std::string& message) {
    throw Error(file, at.line, at.column, message);
}
std::optional<Type> typeNamed(std::string_view name);
Module parse(std::string_view source, const std::string& file);
void check(Module&);
void emit(Module&);
struct FieldInfo {
    const char* name;
    Type type;
};
std::vector<FieldInfo> fields(Type);
} // namespace castrel::rksl
