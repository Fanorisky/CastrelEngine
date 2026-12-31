#include "text.hpp"
#include "files.hpp"
#include "images.hpp"
#include <ft2build.h>
#include FT_FREETYPE_H
#include <algorithm>
#include <cmath>
#include <deque>
#include <map>
#include <tuple>
#include <optional>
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

// Distance fields hold how far a pixel is from the outline of a letter, so letters stay sharp.
constexpr int fieldSize = 48, fieldFine = 4, fieldReach = 8;

struct Atlas {
    static constexpr int side = 512;
    castrel::Bitmap data{side, side, std::vector<uint8_t>(side* side * 4)};
    int64_t handle = 0;
    int x = 1, y = 1, row = 0;
    SDL_Rect dirty{};

    bool insert(const uint8_t* rows, int pitch, bool bits, Glyph& glyph) {
        if (x + glyph.w + 1 > side) {
            x = 1;
            y += row + 1;
            row = 0;
        }
        if (y + glyph.h + 1 > side || x + glyph.w + 1 > side) return false;
        glyph.x = x;
        glyph.y = y;
        for (int i = 0; i < glyph.h; ++i) {
            auto* in = rows + i * pitch;
            auto* out = data.pixels.data() + ((y + i) * side + x) * 4;
            for (int j = 0; j < glyph.w; ++j) {
                out[0] = out[1] = out[2] = 255;
                out[3] = bits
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

// The squared distance of every pixel to the nearest one that is set, one line at a time.
void spread(std::vector<float>& grid, int w, int h) {
    const int longest = std::max(w, h);
    std::vector<float> line(size_t(longest) + 0), edge(size_t(longest) + 1);
    std::vector<int> hull(static_cast<size_t>(longest));
    const auto pass = [&](size_t start, size_t step, int n) {
        for (int i = 0; i < n; ++i)
            line[size_t(i)] = grid[start + size_t(i) * step];
        int k = 0;
        hull[0] = 0;
        edge[0] = -1e20f;
        edge[1] = 1e20f;
        const auto meet = [&](int a, int b) {
            return ((line[size_t(b)] + float(b * b)) - (line[size_t(a)] + float(a * a))) / float(2 * (b - a));
        };
        for (int i = 1; i < n; ++i) {
            float s = meet(hull[size_t(k)], i);
            while (s <= edge[size_t(k)])
                s = meet(hull[size_t(--k)], i);
            hull[size_t(++k)] = i;
            edge[size_t(k)] = s;
            edge[size_t(k) + 1] = 1e20f;
        }
        k = 0;
        for (int i = 0; i < n; ++i) {
            while (edge[size_t(k) + 1] < float(i))
                ++k;
            const int from = hull[size_t(k)];
            grid[start + size_t(i) * step] = float((i - from) * (i - from)) + line[size_t(from)];
        }
    };
    for (int x = 0; x < w; ++x)
        pass(size_t(x), size_t(w), h);
    for (int y = 0; y < h; ++y)
        pass(size_t(y) * size_t(w), 1, w);
}

// The attributes of one line of a font file, in either of its two text formats.
std::map<std::string, std::string> attributes(std::string_view line, std::string& name) {
    std::map<std::string, std::string> result;
    size_t i = 0;
    const auto space = [&] { return line[i] == ' ' || line[i] == '\t' || line[i] == '\r'; };
    while (i < line.size() && (space() || line[i] == '<')) ++i;
    const size_t first = i;
    while (i < line.size() && !space() && line[i] != '>' && line[i] != '/') ++i;
    name = line.substr(first, i - first);
    while (i < line.size()) {
        while (i < line.size() && space()) ++i;
        const size_t key = i;
        while (i < line.size() && line[i] != '=' && !space()) ++i;
        if (i >= line.size() || line[i] != '=') continue;
        const auto word = std::string(line.substr(key, i++ - key));
        if (i < line.size() && line[i] == '"') {
            const auto end = std::min(line.find('"', i + 1), line.size());
            result[word] = line.substr(i + 1, end - i - 1);
            i = std::min(end + 1, line.size());
        } else {
            const size_t value = i;
            while (i < line.size() && !space() && line[i] != '/' && line[i] != '>') ++i;
            result[word] = line.substr(value, i - value);
        }
    }
    return result;
}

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
    std::vector<Atlas> pages, fields;
    std::unordered_map<uint64_t, Glyph> cache;
    // Glyph addresses stay valid when the atlas grows. A replacement font starts empty.
    struct Placed {
        const Glyph* picture;
        double x, y;
    };
    struct Run {
        Layout metrics{};
        std::vector<Placed> glyphs;
    };
    using Key = std::tuple<std::string, int64_t, double, int64_t, double, double,
                           bool, bool, int64_t, int64_t, double>;
    std::map<Key, Run, std::less<>> runs;
    std::deque<decltype(runs)::iterator> oldest;
    size_t stored = 0;

    // A font whose letters are drawn already.
    struct Drawn {
        double size = 0, height = 0, ascent = 0;
        std::vector<castrel::Bitmap> images;
        std::vector<int64_t> handles;
        std::unordered_map<uint32_t, Glyph> letters;
        std::map<std::pair<uint32_t, uint32_t>, double> pairs;
    };
    std::optional<Drawn> drawn;

    void readDrawn(std::string_view text, const std::filesystem::path& path) {
        drawn = Drawn{};
        auto& font = *drawn;
        while (!text.empty()) {
            // An XML file may keep all of its tags in one line.
            const auto end = text.find_first_of("\n>");
            const auto line = text.substr(0, end);
            text.remove_prefix(end == text.npos ? text.size() : end + 1);
            std::string kind;
            const auto values = attributes(line, kind);
            const auto number = [&](const char* key) {
                const auto found = values.find(key);
                try {
                    if (found != values.end()) return std::stoi(found->second);
                } catch (const std::exception&) {
                }
                throw std::runtime_error("invalid " + kind + " in font: " + path.string());
            };
            if (kind == "info") {
                font.size = std::abs(number("size"));
            } else if (kind == "common") {
                font.height = number("lineHeight");
                font.ascent = number("base");
            } else if (kind == "page") {
                const auto file = values.find("file");
                if (file == values.end() || font.images.size() >= 64)
                    throw std::runtime_error("invalid page in font: " + path.string());
                font.images.push_back(castrel::readImage(path.parent_path() / file->second));
            } else if (kind == "char") {
                Glyph g;
                g.index = FT_UInt(number("id"));
                g.x = number("x");
                g.y = number("y");
                g.w = number("width");
                g.h = number("height");
                g.bearingX = number("xoffset");
                g.bearingY = number("yoffset");
                g.advance = number("xadvance");
                g.page = size_t(number("page"));
                if (g.page >= font.images.size() || g.x < 0 || g.y < 0 || g.w < 0 || g.h < 0 ||
                    g.x + g.w > font.images[g.page].width || g.y + g.h > font.images[g.page].height)
                    throw std::runtime_error("letter outside its image in font: " + path.string());
                font.letters[g.index] = g;
            } else if (kind == "kerning") {
                font.pairs[{uint32_t(number("first")), uint32_t(number("second"))}] = number("amount");
            }
        }
        if (!(font.size > 0 && font.height > 0) || font.letters.empty())
            throw std::runtime_error("font without a size or letters: " + path.string());
        for (auto& [code, g] : font.letters)
            g.bearingY = int(font.ascent) - g.bearingY;
    }
    const Glyph& letter(uint32_t code) const {
        static const Glyph nothing;
        for (uint32_t wanted : {code, uint32_t(0xfffd), uint32_t('?')})
            if (const auto found = drawn->letters.find(wanted); found != drawn->letters.end())
                return found->second;
        return nothing;
    }

    static void place(std::vector<Atlas>& atlas, const uint8_t* rows, int pitch, bool bits, Glyph& g) {
        if (atlas.empty() || !atlas.back().insert(rows, pitch, bits, g)) {
            if (atlas.size() >= 64) throw std::runtime_error("glyph atlas capacity exceeded");
            atlas.emplace_back();
            if (!atlas.back().insert(rows, pitch, bits, g))
                throw std::runtime_error("glyph exceeds atlas page");
        }
        g.page = atlas.size() - 1;
    }
    // Measures the outline without fitting it to pixels, so that every size has the same shape.
    const Glyph& field(uint32_t code) {
        const FT_UInt index = FT_Get_Char_Index(face, code);
        if (const auto it = cache.find(index); it != cache.end()) return it->second;
        FT_Set_Pixel_Sizes(face, 0, fieldSize * fieldFine);
        if (FT_Load_Glyph(face, index, FT_LOAD_RENDER | FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP))
            throw std::runtime_error("cannot rasterize glyph");
        const auto slot = face->glyph;
        const auto& b = slot->bitmap;
        Glyph g;
        g.index = index;
        g.advance = double(slot->linearHoriAdvance) / 65536 / fieldFine;
        if (b.width && b.rows) {
            constexpr int pad = fieldReach * fieldFine;
            // Starts at a whole pixel of the small picture.
            const int left = int(std::floor(double(slot->bitmap_left - pad) / fieldFine)),
                      top = int(std::ceil(double(slot->bitmap_top + pad) / fieldFine));
            const int dx = slot->bitmap_left - left * fieldFine, dy = top * fieldFine - slot->bitmap_top;
            g.w = (dx + int(b.width) + pad + fieldFine - 1) / fieldFine;
            g.h = (dy + int(b.rows) + pad + fieldFine - 1) / fieldFine;
            g.bearingX = left;
            g.bearingY = top;
            const int w = g.w * fieldFine, h = g.h * fieldFine;
            std::vector<float> outside(size_t(w) * size_t(h), 1e12f), inside(outside.size(), 0.f);
            for (int y = 0; y < int(b.rows); ++y)
                for (int x = 0; x < int(b.width); ++x) {
                    const float cover = float(b.buffer[y * b.pitch + x]) / 255;
                    const size_t at = size_t(y + dy) * size_t(w) + size_t(x + dx);
                    const float out = std::max(0.f, 0.5f - cover), in = std::max(0.f, cover - 0.5f);
                    outside[at] = cover <= 0 ? 1e12f : out * out;
                    inside[at] = cover >= 1 ? 1e12f : in * in;
                }
            spread(outside, w, h);
            spread(inside, w, h);
            std::vector<uint8_t> small(size_t(g.w) * size_t(g.h));
            for (int y = 0; y < g.h; ++y)
                for (int x = 0; x < g.w; ++x) {
                    float sum = 0;
                    for (int j = 1; j < 3; ++j)
                        for (int i = 1; i < 3; ++i) {
                            const size_t at = size_t(y * fieldFine + j) * size_t(w) + size_t(x * fieldFine + i);
                            sum += std::sqrt(inside[at]) - std::sqrt(outside[at]);
                        }
                    const float distance = sum / 4 / fieldFine / fieldReach;
                    small[size_t(y) * size_t(g.w) + size_t(x)] =
                        uint8_t(std::lround(std::clamp(distance * 0.5f + 0.5f, 0.f, 1.f) * 255));
                }
            place(fields, small.data(), g.w, false, g);
        }
        FT_Set_Pixel_Sizes(face, 0, fieldSize);
        return cache.emplace(index, g).first->second;
    }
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
            place(pages, b.buffer, b.pitch, b.pixel_mode == FT_PIXEL_MODE_MONO, g);
        }
        return cache.emplace(key, g).first->second;
    }
    double kern(FT_UInt prev, FT_UInt next) const {
        if (drawn) {
            const auto found = drawn->pairs.find({prev, next});
            return found == drawn->pairs.end() ? 0 : found->second;
        }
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
    const std::string_view start(reinterpret_cast<const char*>(font->bytes.data()), font->bytes.size());
    if (start.starts_with("info ") || start.starts_with("<")) {
        font->readDrawn(start, path);
        return font;
    }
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
    for (auto* atlas : {&it->second->pages, &it->second->fields})
        for (auto& page : *atlas)
            if (page.handle) canvas.release(page.handle);
    if (it->second->drawn)
        for (auto handle : it->second->drawn->handles)
            canvas.release(handle);
    fonts.erase(it);
}
int64_t Fonts::size(int64_t id) const {
    const auto it = fonts.find(id);
    if (it == fonts.end()) throw std::runtime_error("invalid font handle");
    return it->second->drawn ? int64_t(it->second->drawn->size) : 0;
}

Fonts::Layout Fonts::layout(int64_t id, int64_t size, std::string_view text, double wrap,
                            bool draw, double x, double y, int64_t align, uint32_t rgb,
                            double alpha, Spacing spacing, int64_t visible, Look look) {
    auto it = fonts.find(id);
    if (it == fonts.end()) throw std::runtime_error("invalid font handle");
    auto& font = *it->second;
    auto* const ready = font.drawn ? &*font.drawn : nullptr;
    const bool scalable = look.scalable && !ready;
    // The sizes that glyphs are measured with, and how large they become.
    const int64_t measured = scalable ? fieldSize : size;
    const double scale = ready ? double(size) / ready->size : double(size) / double(measured);
    if (size < 1 || size > (scalable || ready ? 2048 : 256) || !(wrap >= 0) ||
        align < 0 || align > 2)
        throw std::runtime_error("invalid text size or alignment");
    if (!(look.outline >= 0 && look.outline <= 64)) throw std::runtime_error("invalid text outline");
    if (!(std::abs(spacing.letters) <= 1024 && std::abs(spacing.lines) <= 1024))
        throw std::runtime_error("invalid text spacing");
    // Finer pictures of the letters, at the places that the coarse ones have.
    const bool fields = scalable && canvas.shapesLetters();
    const double density = canvas.density() * (scalable ? canvas.magnification() : 1);
    const auto fineSize = ready || fields ? size
                          : scalable      ? std::clamp<int64_t>(std::llround(double(size) * density), 1, 256)
                                          : std::clamp<int64_t>(std::llround(double(size) * density), size, 256);
    const bool refined = !ready && !fields && (scalable || fineSize != size);
    const bool aligned = (refined || canvas.uiPixels) && !scalable && canvas.alignsLetters();
    const double shrink = ready || fields ? scale
                          : aligned       ? 1 / density
                                          : double(size) / double(fineSize);
    const auto paint = [&](const Source::Run& line) {
        if (!draw) return line.metrics;
        const auto& placed = line.glyphs;
        const auto stamp = [&](double dx, double dy, uint32_t color, double opacity) {
            for (const auto& [glyph, px, py] : placed) {
                double left = x + px, top = y + py;
                if (aligned) {
                    const auto start = canvas.onPixel(left, top);
                    left = start.x;
                    top = start.y;
                }
                const auto handle = ready    ? ready->handles[glyph->page]
                                    : fields ? font.fields[glyph->page].handle
                                             : font.pages[glyph->page].handle;
                canvas.sprite(handle, {glyph->x, glyph->y, glyph->w, glyph->h}, left + dx, top + dy,
                              glyph->w * shrink, glyph->h * shrink, 0, 0, 0, false, false, color, opacity, true);
            }
        };
        const double outline = look.outline;
        if (outline > 0 && look.outlineAlpha > 0) {
            if (fields) {
                canvas.letters(float(0.5 - std::min(0.47, outline / scale / (2 * fieldReach))));
                stamp(0, 0, look.outlineColor, look.outlineAlpha);
            } else {
                const int copies = std::clamp(int(std::ceil(outline * density * 4)), 8, 32);
                for (int i = 0; i < copies; ++i) {
                    const double angle = i * 6.283185307179586 / copies;
                    stamp(std::cos(angle) * outline, std::sin(angle) * outline, look.outlineColor,
                          look.outlineAlpha);
                }
            }
        }
        if (fields) canvas.letters(0.5f);
        stamp(0, 0, rgb, alpha);
        canvas.letters(0);
        return line.metrics;
    };
    const auto key = std::tuple{text, size, wrap, align, spacing.letters, spacing.lines,
                                scalable, fields, visible, draw ? fineSize : 0, draw ? shrink : 0.};
    if (text.size() <= 1024) {
        if (auto hit = font.runs.find(key); hit != font.runs.end()) return paint(hit->second);
    }
    if (!ready && FT_Set_Pixel_Sizes(font.face, 0, FT_UInt(measured)))
        throw std::runtime_error("invalid text size or alignment");
    const double height = std::max(
        1., (ready ? ready->height : font.face->size->metrics.height / 64.) * scale + spacing.lines);
    const double ascent = (ready ? ready->ascent : font.face->size->metrics.ascender / 64.) * scale;
    const auto glyphOf = [&](uint32_t code) -> const Glyph& {
        return ready ? font.letter(code) : scalable ? font.field(code) : font.glyph(size, code);
    };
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
        auto& glyph = glyphOf(cp == '\t' ? ' ' : cp);
        for (int j = 0; j < n; ++j)
            items.push_back({&glyph, cp == ' ' || cp == '\t', nullptr, cp == '\t' ? ' ' : cp, place});
    }
    if (draw) {
        if (refined) {
            FT_Set_Pixel_Sizes(font.face, 0, FT_UInt(fineSize));
            for (auto& item : items)
                if (item.glyph) item.fine = &font.glyph(fineSize, item.code);
            FT_Set_Pixel_Sizes(font.face, 0, FT_UInt(measured));
        }
        for (auto* atlas : {&font.pages, &font.fields})
            for (auto& page : *atlas) {
                if (!page.dirty.w || (atlas == &font.fields && !fields)) continue;
                if (page.handle) {
                    canvas.update(page.handle, page.data, page.dirty);
                } else {
                    page.handle = canvas.upload(page.data);
                    if (atlas == &font.fields) canvas.smooth(page.handle);
                }
                page.dirty = {};
            }
        if (ready && ready->handles.empty())
            for (auto& page : ready->images)
                ready->handles.push_back(canvas.upload(std::move(page)));
    }
    Source::Run run;
    auto& result = run.metrics;
    auto& placed = run.glyphs;
    result.ascent = ascent;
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
            auto add = (font.kern(prev, g.index) + g.advance) * scale + gap;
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
            double pen = (wrap - width) * align * 0.5;
            double base = height * result.lines + ascent;
            prev = 0;
            for (size_t i = start; i < end; ++i) {
                auto& g = *items[i].glyph;
                pen += font.kern(prev, g.index) * scale + (i == start ? 0 : spacing.letters);
                if (visible >= 0 && items[i].place >= visible) break;
                const auto& picture = refined ? *items[i].fine : g;
                if (picture.w && picture.h) {
                    double left = pen + picture.bearingX * shrink, top = base - picture.bearingY * shrink;
                    placed.push_back({&picture, left, top});
                }
                pen += g.advance * scale;
                prev = g.index;
            }
        }
        ++result.lines;
        start = next;
    } while (start < items.size());
    if (!items.empty() && !items.back().glyph) ++result.lines;
    result.height = result.lines * height;
    if (text.size() <= 1024) {
        // Bound both the number of short labels and the space taken by long paragraphs.
        const auto cost = placed.size() + text.size();
        while (font.runs.size() >= 4096 || font.stored + cost > 65536) {
            auto first = font.oldest.front();
            font.oldest.pop_front();
            font.stored -= first->second.glyphs.size() + std::get<0>(first->first).size();
            font.runs.erase(first);
        }
        auto entry = font.runs.emplace(Source::Key(key), std::move(run)).first;
        font.stored += cost;
        font.oldest.push_back(entry);
        return paint(entry->second);
    }
    return paint(run);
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
