#pragma once
#include "ir.hpp"
#include <memory>
#include <optional>

// The untyped tree that the parser hands to the checker.
namespace castrel::rksl {
struct Expr;
using ExprPtr = std::unique_ptr<Expr>;
struct Expr {
    enum Kind { Int, Float, Bool, Name, Field, Index, Call, Unary, Binary, List };
    Kind kind;
    Loc loc;
    std::string text; // A name, field, or operator.
    double number = 0;
    std::vector<ExprPtr> args{};
    std::string space{}; // The module of a call such as noise.fbm().
};
// Vec3, noise.Cell, or either with a length in brackets.
struct TypeRef {
    std::string text, space;
    Loc loc;
    ExprPtr count{};
};
struct Stmt;
using Block = std::vector<Stmt>;
struct Stmt {
    ir::Step::Kind kind;
    Loc loc;
    std::string text; // A name or an assignment operator.
    bool mutates = false;
    std::optional<TypeRef> declared{};
    ExprPtr target{}, value{}, end{};
    Block body{}, other{};
};
struct Param {
    std::string name;
    TypeRef type;
    Loc loc;
};
struct Function {
    enum Stage { Helper, Vertex, Fragment, Compute, Test };
    Stage stage = Helper;
    std::string name;
    Loc loc;
    std::vector<Param> params{};
    std::optional<TypeRef> result{};
    Block body{};
    std::vector<ExprPtr> group{}; // The size of a workgroup.
};
struct Global {
    enum Kind { Uniform, Constant, Varying, Option, Instance, Shared, Buffer, Image, Group };
    Kind kind;
    std::string name;
    Loc loc;
    std::optional<TypeRef> declared{};
    ExprPtr value{}, low{}, high{};
    bool shared = false;  // For varyings.
    bool mutates = false; // For buffers.
};
struct Struct {
    std::string name;
    Loc loc;
    std::vector<Param> fields{};
};
struct Import {
    std::string path; // Empty for modules of the library.
    std::string name; // The name of a library module.
    std::string alias;
    Loc loc;
};
struct Module {
    std::string name;
    Loc loc;
    bool library = false; // module rather than shader.
    bool kernel = false;
    std::vector<Import> imports{};
    std::vector<Struct> structs{};
    std::vector<Global> globals{};
    std::vector<Function> functions{};
};

Module parse(std::string_view source, const std::string& file, int index = 0);
ir::Program check(std::string_view source, const std::string& file, const Reader&, bool module = false,
                  std::vector<Error>* found = nullptr);
} // namespace castrel::rksl
