#include "text.hpp"
#include "files.hpp"
#include <ft2build.h>
#include FT_FREETYPE_H
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_map>

namespace rook {
namespace {
struct Glyph {
    FT_UInt index = 0;
    int x = 0, y = 0, w = 0, h = 0, bearingX = 0, bearingY = 0;
    double advance = 0;
    size_t page = 0;
};

struct Atlas {
    static constexpr int side = 512;
    castrel::Bitmap data{side, side, std::vector<uint8_t>(side* side * 4)};
    int64_t handle = 0;
    int x = 1, y = 1, row = 0;
    SDL_Rect dirty{};

    bool insert(const FT_Bitmap& bitmap, Glyph& glyph) {
        if (x + glyph.w + 1 > side) {
            x = 1;
            y += row + 1;
            row = 0;
        }
        if (y + glyph.h + 1 > side || x + glyph.w + 1 > side) return false;
        glyph.x = x;
        glyph.y = y;
        for (int i = 0; i < glyph.h; ++i) {
            auto* in = bitmap.buffer + i * bitmap.pitch;
            auto* out = data.pixels.data() + ((y + i) * side + x) * 4;
            for (int j = 0; j < glyph.w; ++j) {
                out[0] = out[1] = out[2] = 255;
                out[3] = bitmap.pixel_mode == FT_PIXEL_MODE_MONO
                             ? ((in[j / 8] & (128 >> (j % 8))) ? 255 : 0)
                             : in[j];
                out += 4;
            }
        }
        x += glyph.w + 1;
        row = std::max(row, glyph.h);
        SDL_Rect added{glyph.x, glyph.y, glyph.w, glyph.h};
        SDL_GetRectUnion(&dirty, &added, &dirty);
        return true;
    }
};

uint32_t decodePoint(std::string_view text, size_t& cursor) {
    unsigned char c = text[cursor++];
    if (c < 128) return c;
    int count = c >= 0xf0 ? 3 : (c >= 0xe0 ? 2 : 1);
    if (c < 0xc2 || c > 0xf4 || cursor + count > text.size()) return 0xfffd;
    uint32_t point = c & (0x7f >> (count + 1));
    for (int i = 0; i < count; ++i) {
        auto byte = uint8_t(text[cursor]);
        if ((byte & 0xc0) != 0x80) return 0xfffd;
        point = (point << 6) | (byte & 63);
        ++cursor;
    }
    if ((count == 2 && point < 2048) || (count == 3 && point < 65536) ||
        (point >= 0xd800 && point <= 0xdfff) || point > 0x10ffff)
        return 0xfffd;
    return point;
}
} // namespace

struct Fonts::Source {
    FT_Library library = nullptr;
    FT_Face face = nullptr;
    std::vector<uint8_t> bytes;
    std::vector<Atlas> pages;
    std::unordered_map<uint64_t, Glyph> cache;
    ~Source() {
        if (face) FT_Done_Face(face);
        if (library) FT_Done_FreeType(library);
    }
    const Glyph& glyph(int64_t size, uint32_t code) {
        FT_UInt index = FT_Get_Char_Index(face, code);
        uint64_t key = (uint64_t(size) << 32) | index;
        if (auto it = cache.find(key); it != cache.end()) return it->second;
        if (FT_Load_Glyph(face, index, FT_LOAD_RENDER | FT_LOAD_TARGET_NORMAL))
            throw std::runtime_error("cannot rasterize glyph");
        auto slot = face->glyph;
        auto& b = slot->bitmap;
        Glyph g{index,
                0,
                0,
                int(b.width),
                int(b.rows),
                slot->bitmap_left,
                slot->bitmap_top,
                slot->advance.x / 64.};
        if (g.w && g.h) {
            if (b.pixel_mode != FT_PIXEL_MODE_GRAY && b.pixel_mode != FT_PIXEL_MODE_MONO)
                throw std::runtime_error("unsupported font bitmap format");
            if (pages.empty() || !pages.back().insert(b, g)) {
                if (pages.size() >= 64) throw std::runtime_error("glyph atlas capacity exceeded");
                pages.emplace_back();
                if (!pages.back().insert(b, g))
                    throw std::runtime_error("glyph exceeds atlas page");
            }
            g.page = pages.size() - 1;
        }
        return cache.emplace(key, g).first->second;
    }
    double kern(FT_UInt prev, FT_UInt next) const {
        FT_Vector offset{};
        if (prev && FT_HAS_KERNING(face))
            FT_Get_Kerning(face, prev, next, FT_KERNING_DEFAULT, &offset);
        return offset.x / 64.;
    }
};

Fonts::Font Fonts::decode(const std::filesystem::path& path) {
    const auto size = castrel::files::size(path);
    if (size == 0 || size > 64 * 1024 * 1024) throw std::runtime_error("invalid font size");
    auto font = std::make_shared<Source>();
    const auto bytes = castrel::files::read(path);
    font->bytes.assign(bytes.begin(), bytes.end());
    if (FT_Init_FreeType(&font->library) ||
        FT_New_Memory_Face(font->library, font->bytes.data(), FT_Long(size), 0, &font->face) ||
        FT_Select_Charmap(font->face, FT_ENCODING_UNICODE))
        throw std::runtime_error("cannot read Unicode font: " + path.string());
    return font;
}
int64_t Fonts::store(Font source, int64_t replace) {
    if (replace) release(replace);
    auto id = replace ? replace : next++;
    fonts.emplace(id, std::move(source));
    return id;
}
void Fonts::release(int64_t id) {
    auto it = fonts.find(id);
    if (it == fonts.end()) throw std::runtime_error("invalid font handle");
    for (auto& page : it->second->pages)
        if (page.handle) canvas.release(page.handle);
    fonts.erase(it);
}

Fonts::Layout Fonts::layout(int64_t id, int64_t size, const std::string& text, double wrap,
                            bool draw, double x, double y, int64_t align, uint32_t rgb,
                            double alpha, Spacing spacing, int64_t visible) {
    auto it = fonts.find(id);
    if (it == fonts.end()) throw std::runtime_error("invalid font handle");
    auto& font = *it->second;
    if (size < 1 || size > 256 || wrap < 0 || align < 0 || align > 2 ||
        FT_Set_Pixel_Sizes(font.face, 0, FT_UInt(size)))
        throw std::runtime_error("invalid text size or alignment");
    if (!(std::abs(spacing.letters) <= 1024 && std::abs(spacing.lines) <= 1024))
        throw std::runtime_error("invalid text spacing");
    const double height = std::max(1., font.face->size->metrics.height / 64. + spacing.lines);
    const double ascent = font.face->size->metrics.ascender / 64.;
    struct Item {
        const Glyph* glyph;
        bool space;
        const Glyph* fine = nullptr;
        uint32_t code = 0;
        int64_t place = 0;
    };
    std::vector<Item> items;
    int64_t place = -1;
    for (size_t cursor = 0; cursor < text.size();) {
        ++place;
        auto cp = decodePoint(text, cursor);
        if (cp == '\r') continue;
        if (cp == '\n') {
            items.push_back({nullptr, false});
            continue;
        }
        int n = cp == '\t' ? 4 : 1;
        auto& glyph = font.glyph(size, cp == '\t' ? ' ' : cp);
        for (int j = 0; j < n; ++j)
            items.push_back({&glyph, cp == ' ' || cp == '\t', nullptr, cp == '\t' ? ' ' : cp, place});
    }
    // Finer pictures of the letters, at the places that the coarse ones have.
    const double density = canvas.density();
    const auto fineSize = std::clamp<int64_t>(std::llround(double(size) * density), size, 256);
    const double shrink = double(size) / double(fineSize);
    if (draw) {
        if (fineSize != size) {
            FT_Set_Pixel_Sizes(font.face, 0, FT_UInt(fineSize));
            for (auto& item : items)
                if (item.glyph) item.fine = &font.glyph(fineSize, item.code);
            FT_Set_Pixel_Sizes(font.face, 0, FT_UInt(size));
        }
        for (auto& page : font.pages) {
            if (!page.dirty.w) continue;
            if (page.handle)
                canvas.update(page.handle, page.data, page.dirty);
            else
                page.handle = canvas.upload(page.data);
            page.dirty = {};
        }
    }
    Layout result{};
    size_t start = 0;
    do {
        size_t end = start, lastSpace = start, next = start;
        double width = 0, beforeSpace = 0;
        FT_UInt prev = 0;
        for (; end < items.size(); ++end) {
            auto item = items[end];
            if (!item.glyph) {
                next = end + 1;
                break;
            }
            auto& g = *item.glyph;
            if (item.space) {
                lastSpace = end;
                beforeSpace = width;
            }
            const double gap = end == start ? 0 : spacing.letters;
            auto add = font.kern(prev, g.index) + g.advance + gap;
            if (wrap > 0 && end != start && width + add > wrap) {
                if (lastSpace != start) {
                    end = lastSpace;
                    next = end + 1;
                    while (next < items.size() && items[next].space)
                        ++next;
                    width = beforeSpace;
                } else
                    next = end;
                break;
            }
            width += add;
            prev = g.index;
            next = end + 1;
        }
        result.width = std::max(result.width, width);
        if (draw) {
            double pen = x + (wrap - width) * align * 0.5;
            double base = y + height * result.lines + ascent;
            prev = 0;
            for (size_t i = start; i < end; ++i) {
                auto& g = *items[i].glyph;
                pen += font.kern(prev, g.index) + (i == start ? 0 : spacing.letters);
                if (visible >= 0 && items[i].place >= visible) break;
                const auto& picture = fineSize == size ? g : *items[i].fine;
                if (picture.w && picture.h) {
                    auto handle = font.pages[picture.page].handle;
                    canvas.sprite(handle, {picture.x, picture.y, picture.w, picture.h},
                                  pen + picture.bearingX * shrink, base - picture.bearingY * shrink,
                                  picture.w * shrink, picture.h * shrink, 0, 0, 0, false, false,
                                  rgb, alpha);
                }
                pen += g.advance;
                prev = g.index;
            }
        }
        ++result.lines;
        start = next;
    } while (start < items.size());
    if (!items.empty() && !items.back().glyph) ++result.lines;
    result.height = result.lines * height;
    return result;
}
int64_t Fonts::boundary(std::string_view text, int64_t cursor, int64_t direction) {
    int64_t length = 0;
    for (size_t offset = 0; offset < text.size();) {
        unsigned char first = uint8_t(text[offset]);
        size_t width = first <= 0x7f ? 1 : first < 0xe0 ? 2 : first < 0xf0 ? 3 : 4;
        if (offset + width > text.size()) width = 1;
        offset += width;
        ++length;
    }
    int64_t i = std::clamp<int64_t>(cursor, 0, length);
    if (direction > 0 && i < length) ++i;
    else if (direction < 0 && i > 0) --i;
    return i;
}
std::string Fonts::backspace(std::string value) {
    size_t offset = value.size();
    while (offset && (uint8_t(value[offset - 1]) & 0xc0) == 0x80)
        --offset;
    if (offset) --offset;
    value.resize(offset);
    return value;
}
} // namespace rook
