#include <3ds.h>
#include <string>
#include <fstream>
#include <vector>
#include <map>
#include <algorithm>
#include <cmath>
#include "bmp.hpp"
#include "logger.hpp"
#include "lang.hpp"

Logger bmplogger("BmpHandler");

struct Color {
    u8 r, g, b;
    bool operator<(const Color& other) const {
        if (r != other.r) return r < other.r;
        if (g != other.g) return g < other.g;
        return b < other.b;
    }
    bool operator==(const Color& other) const {
        return r == other.r && g == other.g && b == other.b;
    }
};

Result loadBmpAsIcon(std::string filename, tNDSBannerEx* banner) {
    BMPHeader bmpHeader={0};
    std::ifstream f(filename, std::ios::binary);
    if (f.fail()) {
        bmplogger.error(gLang.parseString("bmp_failedToOpen",filename.c_str()));
        return -1;
    }
    f.read((char*)&bmpHeader, sizeof(bmpHeader));
    if (bmpHeader.magic !=0x4D42) {
        f.close();
        bmplogger.error(gLang.parseString("bmp_invalid",filename.c_str()));
        bmplogger.error(std::to_string(bmpHeader.magic));
        return -1;
    }

    int width = bmpHeader.infoHeader.width;
    int height = std::abs((int)bmpHeader.infoHeader.height);
    bool topDown = (int)bmpHeader.infoHeader.height < 0;

    if (width != 32 || height != 32) {
        bmplogger.error(gLang.parseString("bmp_invalidSize",filename.c_str()));
        bmplogger.error(gLang.parseString("bmp_XxY",filename.c_str(),width,height));
        return -1;
    }

    if (bmpHeader.infoHeader.compression != 0) {
        bmplogger.error(gLang.parseString("bmp_isCompressed",filename.c_str()));
        return -1;
    }

    int bpp = bmpHeader.infoHeader.bpp;
    std::vector<Color> pixels(32 * 32);

    if (bpp <= 8) {
        int numColors = bmpHeader.infoHeader.colors;
        if (numColors == 0) numColors = 1 << bpp;
        std::vector<Color> palette(numColors);
        for (int i = 0; i < numColors; ++i) {
            u8 bgr[4];
            f.read((char*)bgr, 4);
            palette[i] = {bgr[2], bgr[1], bgr[0]};
        }

        f.seekg(bmpHeader.dataOffset);
        int rowSize = ((bpp * width + 31) / 32) * 4;
        std::vector<u8> row(rowSize);
        for (int y = 0; y < 32; ++y) {
            f.read((char*)row.data(), rowSize);
            int actualY = topDown ? y : (31 - y);
            for (int x = 0; x < 32; ++x) {
                int index;
                if (bpp == 8) index = row[x];
                else if (bpp == 4) index = (row[x / 2] >> (4 * (1 - (x % 2)))) & 0x0F;
                else if (bpp == 1) index = (row[x / 8] >> (7 - (x % 8))) & 0x01;
                else index = 0;
                pixels[actualY * 32 + x] = palette[index % numColors];
            }
        }
    } else if (bpp == 24 || bpp == 32) {
        f.seekg(bmpHeader.dataOffset);
        int bytesPerPixel = bpp / 8;
        int rowSize = ((bpp * width + 31) / 32) * 4;
        std::vector<u8> row(rowSize);
        for (int y = 0; y < 32; ++y) {
            f.read((char*)row.data(), rowSize);
            int actualY = topDown ? y : (31 - y);
            for (int x = 0; x < 32; ++x) {
                pixels[actualY * 32 + x] = {row[x * bytesPerPixel + 2], row[x * bytesPerPixel + 1], row[x * bytesPerPixel]};
            }
        }
    } else {
        bmplogger.error(gLang.parseString("bmp_invalidDepth",filename.c_str()));
        return -1;
    }
    f.close();

    // Color quantization
    std::map<Color, int> colorCount;
    for (const auto& c : pixels) colorCount[c]++;

    std::vector<std::pair<int, Color>> sortedColors;
    for (auto const& [color, count] : colorCount) sortedColors.push_back({count, color});
    std::sort(sortedColors.rbegin(), sortedColors.rend());

    std::vector<Color> palette;
    for (size_t i = 0; i < std::min((size_t)16, sortedColors.size()); ++i) {
        palette.push_back(sortedColors[i].second);
    }
    while (palette.size() < 16) palette.push_back({0, 0, 0});

    // Map pixels to palette
    u8 indexedPixels[32 * 32];
    for (int i = 0; i < 32 * 32; ++i) {
        int bestIdx = 0;
        int minPadding = 1000000;
        for (int j = 0; j < 16; ++j) {
            int dr = pixels[i].r - palette[j].r;
            int dg = pixels[i].g - palette[j].g;
            int db = pixels[i].b - palette[j].b;
            int dist = dr*dr + dg*dg + db*db;
            if (dist < minPadding) {
                minPadding = dist;
                bestIdx = j;
            }
        }
        indexedPixels[i] = bestIdx;
    }

    // Convert palette to BGR555
    for (int i = 0; i < 16; ++i) {
        u16 r = palette[i].r >> 3;
        u16 g = palette[i].g >> 3;
        u16 b = palette[i].b >> 3;
        banner->palette[i] = (b << 10) | (g << 5) | r;
    }

    // Tiling and packing
    // NDS icon is 4x4 tiles of 8x8 pixels
    // Each byte is two pixels, low nibble is first pixel
    for (int ty = 0; ty < 4; ++ty) {
        for (int tx = 0; tx < 4; ++tx) {
            for (int py = 0; py < 8; ++py) {
                for (int px = 0; px < 8; px += 2) {
                    int x0 = tx * 8 + px;
                    int y0 = ty * 8 + py;
                    int x1 = tx * 8 + px + 1;
                    int y1 = ty * 8 + py;

                    u8 p0 = indexedPixels[y0 * 32 + x0];
                    u8 p1 = indexedPixels[y1 * 32 + x1];

                    banner->icon[ty * 128 + tx * 32 + py * 4 + px / 2] = (p1 << 4) | (p0 & 0x0F);
                }
            }
        }
    }

    return 0;
}