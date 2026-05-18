#include "stickers.h"
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#define STB_DXT_IMPLEMENTATION
#include "stb_image.h"
#include "stb_image_write.h"
#include "stb_image_resize.h"
#include "stb_dxt.h"

struct BlockInfo {
    size_t offset;
    size_t size;
    int sideSize;
};

std::vector<BlockInfo> blocksInfoArray = {
    {0, 168, -1},
    {168, 16, 4},
    {184, 16, 4},
    {200, 16, 4},
    {216, 64, 8},
    {280, 256, 16},
    {536, 1024, 32},
    {1560, 4096, 64},
    {5656, 16384, 128},
    {22040, 65536, 256},
    {0, 262144, 512}
};

bool resizeAndCompressToDXT(const std::string& inputPath, int sideSize, unsigned char** outputData, size_t* outputSize) {
    int width, height, channels;

    // Зŕăđуćŕĺě čзобđŕćĺнčĺ ń ďоěоůьţ stb_image
    unsigned char* image = stbi_load(inputPath.c_str(), &width, &height, &channels, 4); // 4 ęŕнŕлŕ дл˙ RGBA
    if (!image) {
        return false;
    }

    // Čзěĺн˙ĺě đŕзěĺđ čзобđŕćĺнč˙ до нуćноăо (sideSize x sideSize)
    unsigned char* resizedImage = new unsigned char[sideSize * sideSize * 4];
    stbir_resize_uint8(image, width, height, 0, resizedImage, sideSize, sideSize, 0, 4);
    stbi_image_free(image); // Čńőодноĺ čзобđŕćĺнčĺ больřĺ нĺ нуćно

    // DXT5 (BC3) đŕбоňŕĺň ń блоęŕěč 4x4 ďčęńĺл˙
    // Вűчčńл˙ĺě đŕзěĺđ вűőодноăо буфĺđŕ: (width * height) дл˙ BC3 (8 bpp)
    *outputSize = (sideSize * sideSize); // 1 бŕйň нŕ ďčęńĺль дл˙ BC3
    *outputData = new unsigned char[*outputSize];

    // Ńćčěŕĺě čзобđŕćĺнčĺ блоęŕěč ďо 4x4 ďčęńĺл˙
    for (int y = 0; y < sideSize; y += 4) {
        for (int x = 0; x < sideSize; x += 4) {
            // Čзвлĺęŕĺě блоę 4x4 RGBA
            unsigned char block[4 * 4 * 4];
            for (int row = 0; row < 4; ++row) {
                for (int col = 0; col < 4; ++col) {
                    int srcX = x + col;
                    int srcY = y + row;
                    int srcIndex = (srcY * sideSize + srcX) * 4;
                    int blockIndex = (row * 4 + col) * 4;

                    // Ęоďčđуĺě ďčęńĺль (R, G, B, A) в блоę
                    if (srcX < sideSize && srcY < sideSize) {
                        block[blockIndex + 0] = resizedImage[srcIndex + 0]; // R
                        block[blockIndex + 1] = resizedImage[srcIndex + 1]; // G
                        block[blockIndex + 2] = resizedImage[srcIndex + 2]; // B
                        block[blockIndex + 3] = resizedImage[srcIndex + 3]; // A
                    }
                    else {
                        // Дл˙ ďčęńĺлĺй зŕ ăđŕнčцĺй čзобđŕćĺнč˙ ěоćно čńďользовŕňь чĺđнűй цвĺň ń нулĺвой ŕльфой
                        block[blockIndex + 0] = 0;
                        block[blockIndex + 1] = 0;
                        block[blockIndex + 2] = 0;
                        block[blockIndex + 3] = 0;
                    }
                }
            }
            // Ńćčěŕĺě блоę в DXT5
            int outputBlockIndex = ((y / 4) * (sideSize / 4) + (x / 4)) * 16; // Ńěĺůĺнčĺ дл˙ ńćŕňоăо блоęŕ (16 бŕйň нŕ блоę DXT5)
            stb_compress_dxt_block(*outputData + outputBlockIndex, block, 1, STB_DXT_HIGHQUAL);
        }
    }

    delete[] resizedImage;
    return true;
}

const uint8_t tfhHeader[168] = {
    0x01, 0x20, 0x00, 0x08, 0x01, 0xD0, 0x74, 0x00, 0xA8, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00,
    0x10, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0xB8, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00,
    0x10, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0xC8, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00,
    0x10, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0xD8, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00,
    0x20, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0x18, 0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00,
    0x40, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x18, 0x02, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00,
    0x80, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x18, 0x06, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00,
    0x00, 0x01, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x18, 0x16, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00,
    0x00, 0x02, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x18, 0x56, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00,
    0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00,
    0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00,
};
void stickers::ExportPics(const std::string& pic_path, const std::string& tfh_path) {
    int errcount = 0;

    // Вűчčńл˙ĺě đŕзěĺđ .tfh фŕйлŕ: ěŕęńčěŕльнűй offset + đŕзěĺđ блоęŕ дл˙ эňоăо offset
    size_t maxOffset = 0;
    for (const auto& block : blocksInfoArray) {
        if (block.offset != 0 && block.offset + block.size > maxOffset) {
            maxOffset = block.offset + block.size;
        }
    }

    // Ńоздŕĺě буфĺđ дл˙ .tfh фŕйлŕ, čнčцčŕлčзčđовŕннűй нул˙ěč
    std::vector<uint8_t> tfhBuffer(maxOffset, 0);

    // Ęоďčđуĺě зŕăоловоę в нŕчŕло
    memcpy(tfhBuffer.data(), tfhHeader, sizeof(tfhHeader));

    for (size_t i = 0; i < blocksInfoArray.size(); ++i) {
        size_t size = blocksInfoArray[i].size;
        size_t offset = blocksInfoArray[i].offset;
        int sideSize = blocksInfoArray[i].sideSize;

        unsigned char* compressedData = nullptr;
        size_t compressedSize = 0;

        if (!resizeAndCompressToDXT(pic_path, sideSize, &compressedData, &compressedSize)) {
            errcount++;
            continue;
        }

        // Ďđовĺđ˙ĺě đŕзěĺđ дŕннűő
        if (compressedSize != size) {
            errcount++;
            delete[] compressedData;
            continue;
        }

        if (offset == 0) { // if tfd
            std::string exportPathTFD = tfh_path;
            size_t dotPos = exportPathTFD.find_last_of('.');
            if (dotPos != std::string::npos) {
                exportPathTFD = exportPathTFD.substr(0, dotPos) + ".tfd";
            }
            else {
                exportPathTFD += ".tfd";
            }

            std::ofstream tfdFile(exportPathTFD, std::ios::binary);
            if (tfdFile) {
                tfdFile.write(reinterpret_cast<const char*>(compressedData), size);
            }
        }
        else {
            // Ęоďčđуĺě дŕннűĺ в буфĺđ .tfh ďо уęŕзŕнноěу ńěĺůĺнčţ
            if (offset + size <= tfhBuffer.size()) {
                memcpy(tfhBuffer.data() + offset, compressedData, size);
            }
        }

        delete[] compressedData;
    }

    // Зŕďčńűвŕĺě .tfh фŕйл
    std::ofstream tfhFile(tfh_path, std::ios::binary);
    if (tfhFile) {
        tfhFile.write(reinterpret_cast<const char*>(tfhBuffer.data()), tfhBuffer.size());
    }
}