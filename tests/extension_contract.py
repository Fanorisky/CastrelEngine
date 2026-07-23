#!/usr/bin/env python3
"""Check that public Rook extern declarations match the native extension table."""
from __future__ import annotations

import re
import sys
from pathlib import Path


ROOK_ARGUMENT_TAGS = {
    "Int": "i",
    "Float": "f",
    "Bool": "b",
    "String": "s",
    "Bytes": "y",
}
ROOK_RETURN_TAGS = {
    "Void": "CV_VOID",
    "Int": "CV_INT",
    "Float": "CV_FLOAT",
    "Float32": "CV_FLOAT32",
    "Bool": "CV_BOOL",
    "String": "CV_STRING",
    "Bytes": "CV_BYTES",
}
EXTENSION_ARGUMENT_TYPES = {
    "i": "Int",
    "f": "Float",
    "b": "Bool",
    "s": "String",
    "a": "Array",
    "y": "Bytes",
}
EXTENSION_RETURN_TYPES = {
    "CV_VOID": "Void",
    "CV_INT": "Int",
    "CV_FLOAT": "Float",
    "CV_FLOAT32": "Float32",
    "CV_BOOL": "Bool",
    "CV_STRING": "String",
    "CV_BYTES": "Bytes",
    "CV_ARRAY": "Array",
    "CV_OBJECT": "Object",
}
EXTERN_START = re.compile(r"\bextern\s+fn\s+([A-Za-z_]\w*)\s*\(")
EXTENSION_START = re.compile(r"(?m)^[ \t]*EXT[ \t]*\(")


def rook_tag(type_name: str, *, result: bool, path: Path, line: int) -> str:
    type_name = "".join(type_name.split())
    if type_name.startswith("[") and type_name.endswith("]"):
        return "CV_ARRAY" if result else "a"
    if result:
        tag = ROOK_RETURN_TAGS.get(type_name)
    else:
        tag = ROOK_ARGUMENT_TAGS.get(type_name)
    if tag is None:
        raise ValueError(f"{path}:{line}: unsupported extern type {type_name!r}")
    return tag


def split_parameters(parameters: str) -> list[str]:
    """Split Rook parameters while preserving any commas inside array types."""
    result = []
    start = 0
    brackets = 0
    for index, char in enumerate(parameters):
        if char == "[":
            brackets += 1
        elif char == "]":
            brackets -= 1
            if brackets < 0:
                raise ValueError("unbalanced array type in extern parameters")
        elif char == "," and brackets == 0:
            result.append(parameters[start:index].strip())
            start = index + 1
    if brackets:
        raise ValueError("unbalanced array type in extern parameters")
    if parameters[start:].strip():
        result.append(parameters[start:].strip())
    return result


def rook_externals(rook_lib: Path) -> dict[str, tuple[str, str, dict[str, str], str]]:
    declarations: dict[str, tuple[str, str, dict[str, str], str]] = {}
    for path in sorted(rook_lib.rglob("*.rook")):
        source = path.read_text(encoding="utf-8")
        # The public library declarations are line comments only. Removing
        # them keeps a commented example from being treated as an ABI entry.
        source = "\n".join(line.split("//", 1)[0] for line in source.splitlines())
        offset = 0
        while match := EXTERN_START.search(source, offset):
            name = match.group(1)
            open_paren = source.find("(", match.start())
            close_paren = source.find(")", open_paren + 1)
            if close_paren < 0:
                raise ValueError(f"{path}: unterminated extern declaration for {name}")
            params = source[open_paren + 1 : close_paren]
            after = source[close_paren + 1 :].lstrip()
            result_type = "Void"
            if after.startswith("->"):
                result_type = after[2:].splitlines()[0].strip()
            param_tags = []
            array_types = {}
            for index, parameter in enumerate(split_parameters(params)):
                if ":" not in parameter:
                    line = source.count("\n", 0, match.start()) + 1
                    raise ValueError(f"{path}:{line}: malformed extern parameter {parameter!r}")
                type_name = "".join(parameter.split(":", 1)[1].split())
                line = source.count("\n", 0, match.start()) + 1
                param_tags.append(rook_tag(type_name, result=False, path=path, line=line))
                if type_name.startswith("[") and type_name.endswith("]"):
                    array_types[f"arg{index}"] = type_name
            line = source.count("\n", 0, match.start()) + 1
            signature = "".join(param_tags)
            return_tag = rook_tag(result_type, result=True, path=path, line=line)
            result_type = "".join(result_type.split())
            if result_type.startswith("[") and result_type.endswith("]"):
                array_types["result"] = result_type
            location = f"{path}:{line}"
            if name in declarations:
                raise ValueError(f"duplicate Rook extern {name}: {declarations[name][3]} and {location}")
            declarations[name] = (signature, return_tag, array_types, location)
            offset = close_paren + 1
    return declarations


def macro_arguments(source: str, start: int) -> tuple[list[str], int]:
    """Read one EXT invocation, splitting only on commas between arguments."""
    depth = 1
    braces = 0
    brackets = 0
    quoted = False
    escaped = False
    arguments = []
    arg_start = start
    index = start
    while index < len(source):
        char = source[index]
        if quoted:
            if escaped:
                escaped = False
            elif char == "\\":
                escaped = True
            elif char == '"':
                quoted = False
            index += 1
            continue
        if char == '"':
            quoted = True
        elif char == "(":
            depth += 1
        elif char == ")":
            depth -= 1
            if depth == 0:
                arguments.append(source[arg_start:index].strip())
                return arguments, index + 1
        elif char == "{":
            braces += 1
        elif char == "}":
            braces -= 1
        elif char == "[":
            brackets += 1
        elif char == "]":
            brackets -= 1
        elif char == "," and depth == 1 and braces == 0 and brackets == 0:
            arguments.append(source[arg_start:index].strip())
            arg_start = index + 1
        if braces < 0 or brackets < 0:
            raise ValueError("unbalanced expression in native extension table")
        index += 1
    raise ValueError("unterminated EXT invocation in native extension table")


def extension_entries(table: Path) -> dict[str, tuple[str, str, dict[str, str], str]]:
    entries: dict[str, tuple[str, str, dict[str, str], str]] = {}
    source = table.read_text(encoding="utf-8")
    offset = 0
    while match := EXTENSION_START.search(source, offset):
        open_paren = source.find("(", match.start())
        args, offset = macro_arguments(source, open_paren + 1)
        line_number = source.count("\n", 0, match.start()) + 1
        location = f"{table}:{line_number}"
        if len(args) not in (4, 5):
            raise ValueError(f"{location}: EXT expects four arguments and optional array metadata")
        name_match = re.fullmatch(r"([A-Za-z_]\w*)", args[0])
        signature_match = re.fullmatch(r'"([a-z]*)"', args[1])
        if not name_match or not signature_match:
            raise ValueError(f"{location}: malformed EXT name or argument signature")
        name = name_match.group(1)
        signature = signature_match.group(1)
        return_tag = args[2]
        if name in entries:
            raise ValueError(f"duplicate extension {name}: {entries[name][3]} and {location}")
        if return_tag not in EXTENSION_RETURN_TYPES:
            raise ValueError(f"{location}: unsupported return tag {return_tag}")
        if any(tag not in EXTENSION_ARGUMENT_TYPES for tag in signature):
            raise ValueError(f"{location}: unsupported argument signature {signature!r}")
        array_types = {}
        if len(args) == 5:
            metadata = re.fullmatch(r'"([^"]+)"', args[4])
            if not metadata:
                raise ValueError(f"{location}: malformed array type metadata")
            for item in metadata.group(1).split(";"):
                key, separator, type_name = item.partition(":")
                type_name = "".join(type_name.split())
                if not separator or (
                    key != "result" and not re.fullmatch(r"arg\d+", key)
                ):
                    raise ValueError(f"{location}: malformed array type item {item!r}")
                if not type_name.startswith("[") or not type_name.endswith("]"):
                    raise ValueError(f"{location}: expected an array type for {key}, got {type_name!r}")
                if key in array_types:
                    raise ValueError(f"{location}: duplicate array type metadata for {key}")
                array_types[key] = type_name
        entries[name] = (signature, return_tag, array_types, location)
    return entries


def check(rook_lib: Path, table: Path) -> list[str]:
    declarations = rook_externals(rook_lib)
    entries = extension_entries(table)
    errors = []
    for name in sorted(declarations.keys() - entries.keys()):
        errors.append(f"missing native extension for Rook extern {name} ({declarations[name][3]})")
    for name in sorted(entries.keys() - declarations.keys()):
        errors.append(f"native extension {name} has no public Rook extern ({entries[name][3]})")
    for name in sorted(declarations.keys() & entries.keys()):
        rook_signature, rook_return, rook_arrays, rook_location = declarations[name]
        native_signature, native_return, native_arrays, native_location = entries[name]
        if rook_signature != native_signature:
            expected = "".join(EXTENSION_ARGUMENT_TYPES[tag] for tag in native_signature)
            errors.append(
                f"{name}: parameter types differ: Rook {rook_signature!r} at {rook_location}; "
                f"native {native_signature!r} ({expected}) at {native_location}"
            )
        if rook_return != native_return:
            errors.append(
                f"{name}: return type differs: Rook {rook_return} at {rook_location}; "
                f"native {native_return} at {native_location}"
            )
        if rook_arrays != native_arrays:
            errors.append(
                f"{name}: array element types differ: Rook {rook_arrays} at {rook_location}; "
                f"native {native_arrays} at {native_location}"
            )
    return errors


def main() -> int:
    if len(sys.argv) != 3:
        print(f"usage: {Path(sys.argv[0]).name} ROOK_LIB EXTENSIONS_INC", file=sys.stderr)
        return 2
    rook_lib, table = map(Path, sys.argv[1:])
    if not rook_lib.is_dir():
        print(f"Rook library directory does not exist: {rook_lib}", file=sys.stderr)
        return 2
    if not table.is_file():
        print(f"extension table does not exist: {table}", file=sys.stderr)
        return 2
    try:
        errors = check(rook_lib, table)
    except (OSError, ValueError) as error:
        print(error, file=sys.stderr)
        return 1
    if errors:
        print("Castrel extension contract mismatch:", file=sys.stderr)
        for error in errors:
            print(f"  {error}", file=sys.stderr)
        return 1
    count = len(rook_externals(rook_lib))
    print(f"Castrel extension contract verified: {count} externs")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
