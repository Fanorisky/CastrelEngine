// Writes the packs that src/runtime/pack.hpp describes.
#pragma once
#include "../src/runtime/pack.hpp"
#include "platform.hpp"
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace castrel::tools {
class Pack {
    struct Item {
        std::string name;
        fs::path path;
        std::optional<std::string> data;
        std::string load() const { return data ? *data : read(path); }
    };
    std::vector<Item> items;
    std::vector<std::string> removed;

  public:
    struct Part {
        int64_t size;
        uint32_t checksum;
        bool operator==(const Part&) const = default;
    };
    using Index = std::map<std::string, Part>;

    void add(std::string name, std::string data) {
        items.push_back({std::move(name), {}, std::move(data)});
    }
    void addFile(std::string name, fs::path path) {
        items.push_back({std::move(name), std::move(path), std::nullopt});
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
