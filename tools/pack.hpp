// Writes the packs that src/runtime/pack.hpp describes.
#pragma once
#include "../src/runtime/pack.hpp"
#include "convert.hpp"
#include "platform.hpp"
#include <atomic>
#include <iostream>
#include <map>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

namespace castrel::tools {
class Pack {
    struct Item {
        std::string name;
        fs::path path;
        std::optional<std::string> data;
        uint64_t before = 0;
        bool plain = false;
        std::string load() const { return data ? *data : read(path); }
    };
    std::vector<Item> items;
    std::vector<std::string> removed, unused;

  public:
    struct Part {
        int64_t size;
        uint32_t checksum;
        bool operator==(const Part&) const = default;
    };
    using Index = std::map<std::string, Part>;

    void add(std::string name, std::string data) {
        items.push_back({std::move(name), {}, std::move(data), 0});
    }
    void addFile(std::string name, fs::path path) {
        items.push_back({std::move(name), std::move(path), std::nullopt, 0});
    }
    void addAssets(const fs::path& from) {
        for (auto& name : assetNames(from)) {
            const auto path = from / file(name);
            if (isShader(path))
                add("assets/" + name, shaderArtifact(path, "assets/" + name));
            else
                addFile("assets/" + name, path);
        }
    }
    // Makes a release smaller. Files keep their names, because the engine looks at their content.
    void convert(Conversion settings) {
        for (auto* list : {&settings.keep, &settings.compress})
        for (auto& kept : *list)
            if (std::ranges::none_of(items, [&](const Item& item) {
                    return item.name.starts_with("assets/" + kept);
                }))
                throw std::runtime_error(std::string("rook.json: '") + (list == &settings.keep ? "keep" : "compress") + "' names " + kept +
                                         ", which is not in assets");
        if (!settings.compress.empty())
            for (auto& item : items)
                if (item.name.starts_with("assets/") && item.name.ends_with(".gltf"))
                    for (auto& name : normalMaps(std::string_view(item.name).substr(7), item.load()))
                        settings.normals.push_back(name);
        std::vector<Item*> work;
        for (auto& item : items)
            if (item.name.starts_with("assets/") && settings.wants(item.name.substr(7)))
                work.push_back(&item);
        // SDL keeps the text of a variable for the thread that asks, and never frees it for these.
        const auto cache = cacheFolder();
        std::atomic<size_t> next = 0;
        std::vector<std::thread> threads;
        std::vector<std::string> errors(work.size());
        const auto count =
            std::min<size_t>(work.size(), std::max(1u, std::thread::hardware_concurrency()));
        for (size_t i = 0; i < count; ++i)
            threads.emplace_back([&] {
                for (size_t at; (at = next++) < work.size();) {
                    try {
                        auto& item = *work[at];
                        const auto original = item.load();
                        if (auto smaller = tools::convert(item.name, original, settings, cache)) {
                            item.before = original.size();
                            item.data = std::move(smaller);
                        } else {
                            item.plain = settings.compresses(item.name.substr(7));
                        }
                    } catch (const std::exception& error) {
                        errors[at] = error.what();
                    }
                }
            });
        for (auto& thread : threads)
            thread.join();
        for (auto& error : errors)
            if (!error.empty()) throw std::runtime_error(error);
    }
    // Shows what takes the space, and which files no code names.
    void report(std::ostream& out, const std::vector<std::string>& unused) const {
        struct Sum {
            uint64_t size = 0;
            size_t files = 0;
        };
        const auto readable = [](uint64_t bytes) {
            char value[32];
            if (bytes < 1000)
                SDL_snprintf(value, sizeof value, "%d B", int(bytes));
            else if (bytes < 1000 * 1000)
                SDL_snprintf(value, sizeof value, "%.1f kB", double(bytes) / 1e3);
            else
                SDL_snprintf(value, sizeof value, "%.1f MB", double(bytes) / 1e6);
            return std::string(value);
        };
        const auto line = [&](uint64_t size, const std::string& label) {
            const auto value = readable(size);
            out << std::string(value.size() < 12 ? 12 - value.size() : 0, ' ') << value << "  "
                << label << "\n";
        };
        Sum all;
        uint64_t before = 0;
        std::map<std::string, Sum> folders;
        std::vector<std::pair<uint64_t, std::string>> files;
        std::string mentions;
        for (auto& item : items) {
            if (!item.name.starts_with("assets/")) continue;
            const auto name = item.name.substr(7);
            const uint64_t size = item.data ? item.data->size() : fs::file_size(item.path);
            const auto slash = name.find('/');
            for (auto* sum :
                 {&all, &folders[slash == std::string::npos ? "" : name.substr(0, slash + 1)]}) {
                sum->size += size;
                ++sum->files;
            }
            before += item.before ? item.before : size;
            files.emplace_back(size, name);
            const auto type = fs::path(name).extension();
            if (!unused.empty() &&
                (type == ".json" || type == ".gltf" || type == ".tmj" || type == ".ldtk"))
                mentions += item.load();
        }
        if (files.empty()) return;
        out << "Assets: " << readable(all.size) << " in " << all.files
            << (all.files == 1 ? " file" : " files");
        if (readable(before) != readable(all.size))
            out << ", " << readable(before) << " before conversion";
        out << "\n";
        if (folders.size() > 1)
            for (auto& [name, sum] : folders)
                line(sum.size, name.empty() ? "beside the folders" : name);
        std::ranges::sort(files, [](auto& a, auto& b) {
            return a.first != b.first ? a.first > b.first : a.second < b.second;
        });
        out << "Largest files:\n";
        for (size_t i = 0; i < std::min<size_t>(5, files.size()); ++i)
            line(files[i].first, files[i].second);
        bool first = true;
        for (auto& item : items)
            if (item.plain) {
                if (std::exchange(first, false)) out << "Not compressed. The sides of a picture must be multiples of four:\n";
                out << "  " << item.name.substr(7) << "\n";
            }
        std::vector<std::string> unnamed;
        for (auto& name : unused)
            if (std::ranges::find(files, name, &std::pair<uint64_t, std::string>::second) !=
                    files.end() &&
                mentions.find(text(file(name).filename())) == std::string::npos)
                unnamed.push_back(name);
        if (unnamed.empty()) return;
        out << "Not named in the code, unless the game builds the name while it runs:\n";
        for (size_t i = 0; i < std::min<size_t>(10, unnamed.size()); ++i)
            out << "  " << unnamed[i] << "\n";
        if (unnamed.size() > 10) out << "  and " << unnamed.size() - 10 << " more\n";
    }
    // Reads the settings and names that `rook` puts into project.json.
    void prepare(const Json& project, BlockFamily family) {
        auto settings = Conversion::parse(project.value("packing", Json()));
        settings.family = family;
        convert(std::move(settings));
        unused = project.value("unused", std::vector<std::string>());
    }
    void report() const { report(std::cerr, unused); }
    // Keeps what differs from earlier packs and hides what is gone.
    size_t subtract(const Index& before) {
        for (auto& [name, part] : before)
            if (std::ranges::find(items, name, &Item::name) == items.end()) removed.push_back(name);
        std::erase_if(items, [&](const Item& item) {
            const auto old = before.find(item.name);
            if (old == before.end()) return false;
            const auto data = item.load();
            return old->second == Part{int64_t(data.size()), crc32(data)};
        });
        return items.size() + removed.size();
    }
    // The same files always give the same bytes. Equal files are stored once.
    void save(const fs::path& path) const {
        Json index = Json::array();
        std::vector<size_t> stored;
        std::multimap<std::pair<size_t, uint32_t>, std::pair<size_t, uint64_t>> known;
        uint64_t offset = 0;
        for (size_t i = 0; i < items.size(); ++i) {
            const auto data = items[i].load();
            const auto checksum = crc32(data);
            auto entry = Json{items[i].name, data.size(), checksum};
            const auto [first, last] = known.equal_range({data.size(), checksum});
            const auto twin = std::find_if(
                first, last, [&](auto& other) { return items[other.second.first].load() == data; });
            if (twin != last) {
                entry.push_back(twin->second.second);
            } else {
                known.emplace(std::pair{data.size(), checksum}, std::pair{i, offset});
                stored.push_back(i);
                offset += data.size();
            }
            index.push_back(std::move(entry));
        }
        for (auto& name : removed)
            index.push_back({name, -1});
        const auto head = index.dump();
        std::ofstream out(path, std::ios::binary);
        out << "CSTL";
        for (int shift = 0; shift < 32; shift += 8)
            out.put(char(uint32_t(head.size()) >> shift & 255));
        out << head;
        for (const auto i : stored)
            out << items[i].load();
        out.close();
        if (!out) throw std::runtime_error("cannot write " + text(path));
    }
    // Adds the files of a finished pack to an index.
    static void load(const fs::path& path, Index& index) {
        std::ifstream in(path, std::ios::binary);
        unsigned char head[8]{};
        in.read(reinterpret_cast<char*>(head), 8);
        const auto fail = [&] {
            throw std::runtime_error(text(path) + " is not a pack with checksums");
        };
        if (!in || std::string_view(reinterpret_cast<char*>(head), 4) != "CSTL") fail();
        const auto length = uint64_t(head[4]) | uint64_t(head[5]) << 8 | uint64_t(head[6]) << 16 |
                            uint64_t(head[7]) << 24;
        if (length > fs::file_size(path)) fail();
        std::string list(size_t(length), '\0');
        in.read(list.data(), std::streamsize(list.size()));
        const auto entries = Json::parse(list, nullptr, false);
        if (!in || !entries.is_array()) fail();
        for (auto& entry : entries) {
            if (!entry.is_array() || entry.size() < 2 || !entry[0].is_string() ||
                !entry[1].is_number_integer())
                fail();
            const auto name = entry[0].get<std::string>();
            const auto size = entry[1].get<int64_t>();
            if (size < 0) {
                index.erase(name);
                continue;
            }
            if (entry.size() < 3 || !entry[2].is_number_unsigned()) fail();
            index[name] = {size, entry[2].get<uint32_t>()};
        }
    }
};
} // namespace castrel::tools
