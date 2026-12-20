#pragma once
#include <string>
#include <utility>
#include <vector>

// What a report says about the computer or phone. It never holds names of people or folders.
namespace rook::report {
std::vector<std::pair<std::string, std::string>> system();
std::vector<std::string> warnings(const std::string& driver);
// Opens the menu of the phone for sharing. False means that the caller keeps the report itself.
bool share(const std::string& name, const std::string& data, const std::string& text);
} // namespace rook::report
