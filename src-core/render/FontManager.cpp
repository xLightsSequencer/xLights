/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "FontManager.h"
#include "../../include/xLightsFontImages.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#define FONT_BITMAP_COLUMNS 8
#define FONT_BITMAP_ROWS 16

xlFont::xlFont(const uint8_t* pngData, size_t pngLen) {
    image.LoadFromMemory(pngData, pngLen);
    char_width = ((image.GetWidth() - 1) / FONT_BITMAP_COLUMNS) - 1;
    char_height = ((image.GetHeight() - 1) / FONT_BITMAP_ROWS) - 1;
    caps_height = char_height;
    GatherInfo();
}

xlFont::~xlFont() {
}

int xlFont::GetCharWidth(int ascii) const {
    if (ascii < 0 || ascii >= XL_FONT_WIDTHS) {
        return 0;
    }
    return widths[ascii];
}

void xlFont::GatherInfo() {
    int index = 0;
    for (int i = 0; i < XL_FONT_WIDTHS; i++) {
        widths[i] = char_width;
    }
    for (int y = 0; y < FONT_BITMAP_ROWS; y++) {
        int y_pos = (y * (char_height + 1)) + 1;
        for (int x = 0; x < FONT_BITMAP_COLUMNS; x++) {
            int x_pos = (x * (char_width + 1)) + 1;
            for (int z = 0; z < char_width; z++) {
                int red = image.GetRed(x_pos + z, y_pos);
                int green = image.GetGreen(x_pos + z, y_pos);
                int blue = image.GetBlue(x_pos + z, y_pos);
                if (red == 0 && green == 255 && blue == 255) {
                    widths[index] = z;
                    break;
                }
            }
            index++;
        }
    }
}

std::vector<std::pair<int, int>> xlFont::GetPixels(const LatinGlyph& glyph) const {
    std::vector<std::pair<int, int>> res;
    const int ch = (unsigned char)glyph.base;
    const int x0 = (ch % FONT_BITMAP_COLUMNS) * (char_width + 1) + 1;
    const int y0 = (ch / FONT_BITMAP_COLUMNS) * (char_height + 1) + 1;
    const int width = GetCharWidth(ch);
    for (int x = 0; x < width; x++) {
        for (int y = 0; y < char_height; y++) {
            if (x0 + x < image.GetWidth() && y0 + y < image.GetHeight() &&
                image.GetRed(x0 + x, y0 + y) == 255 && image.GetGreen(x0 + x, y0 + y) == 255 && image.GetBlue(x0 + x, y0 + y) == 255) {
                res.emplace_back(x, y);
            }
        }
    }
    // the letters of the Vertical fonts lie on their side
    if (glyph.mark == 0 || rotated || res.empty()) {
        return res;
    }

    const char* rows = ""; // '/' between rows
    switch (glyph.mark) {
    case '`': rows = "#./.#"; break;
    case '\'': rows = ".#/#."; break;
    case '^': rows = ".#./#.#"; break;
    case '"': rows = "#.#"; break;
    case '~': rows = ".#.#/#.#."; break;
    case 'o': rows = ".#./#.#/.#."; break;
    case ',': rows = ".#/#."; break;
    default: return res;
    }

    if (glyph.mark != ',' && (glyph.base == 'i' || glyph.base == 'j')) {
        // the accent takes the place of the dot; the capitals-only fonts have none
        auto lit = [&res](int row) { return std::any_of(res.begin(), res.end(), [row](const auto& p) { return p.second == row; }); };
        int row = 0;
        while (row < char_height && !lit(row)) row++;
        while (row < char_height && lit(row)) row++;
        while (row < char_height && !lit(row)) row++;
        if (row < char_height) {
            res.erase(std::remove_if(res.begin(), res.end(), [row](const auto& p) { return p.second < row; }), res.end());
        }
    }

    int left = char_width, right = 0, top = char_height, bottom = 0;
    for (const auto& [x, y] : res) {
        left = std::min(left, x);
        right = std::max(right, x);
        top = std::min(top, y);
        bottom = std::max(bottom, y);
    }
    const int scale = char_height >= 15 ? 2 : 1;
    const char* slash = strchr(rows, '/');
    const int cols = slash == nullptr ? (int)strlen(rows) : (int)(slash - rows);
    const int count = ((int)strlen(rows) + 1) / (cols + 1);
    const int mx = (left + right + 1 - cols * scale) / 2;
    const int my = glyph.mark == ',' ? bottom + 1 : top - 1 - count * scale;
    for (int r = 0; r < count * scale; r++) {
        for (int c = 0; c < cols * scale; c++) {
            if (rows[(r / scale) * (cols + 1) + c / scale] == '#') {
                res.emplace_back(mx + c, my + r);
            }
        }
    }
    return res;
}

FontManager::FontManager() {
}

std::vector<std::unique_ptr<xlFont>> FontManager::fonts;
bool FontManager::initialized = false;
std::vector<std::string> FontManager::names;
std::once_flag FontManager::initOnceFlag;
std::once_flag FontManager::namesOnceFlag;

FontManager::~FontManager() {
}

void FontManager::init() {
    // TextEffect::RenderXLText calls this from frame-parallel render worker
    // threads, so the one-time population of the static fonts/names vectors
    // below must be serialized rather than gated by a plain bool check -
    // concurrent first calls used to race on the same push_back'd vectors,
    // corrupting them (xLightsSequencer/xLights headless-render nondeterminism
    // investigation, ACCESS_VIOLATION inside FontManager::init under load).
    std::call_once(initOnceFlag, []() {
        get_font_names(); // ensure names are populated

        fonts.push_back(std::make_unique<xlFont>(font_5_5x5_thin_system_png, sizeof(font_5_5x5_thin_system_png)));
        fonts.push_back(std::make_unique<xlFont>(font_5_5x5_full_system_png, sizeof(font_5_5x5_full_system_png)));
        fonts.push_back(std::make_unique<xlFont>(font_6_5x6_thin_system_png, sizeof(font_6_5x6_thin_system_png)));
        fonts.push_back(std::make_unique<xlFont>(font_6_5x6_thin_vertical_system_png, sizeof(font_6_5x6_thin_vertical_system_png)));
        fonts.push_back(std::make_unique<xlFont>(font_6_6x6_thin_system_png, sizeof(font_6_6x6_thin_system_png)));
        fonts.push_back(std::make_unique<xlFont>(font_6_6x6_thin_vertical_system_png, sizeof(font_6_6x6_thin_vertical_system_png)));
        fonts.push_back(std::make_unique<xlFont>(font_7_7x9_thin_png, sizeof(font_7_7x9_thin_png)));
        fonts.push_back(std::make_unique<xlFont>(font_7_7x9_thinnarrow_png, sizeof(font_7_7x9_thinnarrow_png)));
        fonts.push_back(std::make_unique<xlFont>(font_7_7x9_bold_png, sizeof(font_7_7x9_bold_png)));
        fonts.push_back(std::make_unique<xlFont>(font_8_8x8_thin_system_png, sizeof(font_8_8x8_thin_system_png)));
        fonts.push_back(std::make_unique<xlFont>(font_8_8x8_thin_vertical_system_png, sizeof(font_8_8x8_thin_vertical_system_png)));
        fonts.push_back(std::make_unique<xlFont>(font_10_12x12_bold_system_png, sizeof(font_10_12x12_bold_system_png)));
        fonts.push_back(std::make_unique<xlFont>(font_10_12x12_bold_vertical_system_png, sizeof(font_10_12x12_bold_vertical_system_png)));
        fonts.push_back(std::make_unique<xlFont>(font_10_12x12_thin_system_png, sizeof(font_10_12x12_thin_system_png)));
        fonts.push_back(std::make_unique<xlFont>(font_10_12x12_thin_vertical_system_png, sizeof(font_10_12x12_thin_vertical_system_png)));
        fonts.push_back(std::make_unique<xlFont>(font_12_15x15_bold_system_png, sizeof(font_12_15x15_bold_system_png)));
        fonts.push_back(std::make_unique<xlFont>(font_12_15x15_bold_vertical_system_png, sizeof(font_12_15x15_bold_vertical_system_png)));

        for (size_t i = 0; i < fonts.size(); i++) {
            auto dash = names[i].find('-');
            if (dash != std::string::npos) {
                fonts[i]->SetCapsHeight(std::strtol(names[i].c_str(), nullptr, 10));
            }
            fonts[i]->SetRotated(names[i].find("Vertical") != std::string::npos);
        }

        initialized = true;
    });
}

const std::vector<std::string>& FontManager::get_font_names() {
    std::call_once(namesOnceFlag, []() {
        names.push_back("5-5x5 Thin");
        names.push_back("5-5x5 Mono");
        names.push_back("6-5x6 Thin");
        names.push_back("6-5x6 Thin Vertical");
        names.push_back("6-6x6 Thin");
        names.push_back("6-6x6 Thin Vertical");
        names.push_back("7-7x9 Thin");
        names.push_back("7-7x9 Thin Narrow");
        names.push_back("7-7x9 Bold");
        names.push_back("8-8x8 Thin");
        names.push_back("8-8x8 Thin Vertical");
        names.push_back("10-12x12 Bold");
        names.push_back("10-12x12 Bold Vertical");
        names.push_back("10-12x12 Thin");
        names.push_back("10-12x12 Thin Vertical");
        names.push_back("12-15x15 Bold");
        names.push_back("12-15x15 Bold Vertical");
    });

    return names;
}

xlFont* FontManager::get_font(const std::string& font_name) {
    for (size_t i = 0; i < fonts.size(); i++) {
        if (names[i] == font_name) {
            return fonts[i].get();
        }
    }
    return nullptr;
}

int FontManager::get_length(xlFont* font, const std::string& text) {
    if (text.empty()) return 0;
    int length = 0;
    ForEachLatinGlyph(text, [&](const LatinGlyph& g) {
        if (g.base != 0) {
            length += font->GetCharWidth(g.base);
        }
    });
    return length;
}
