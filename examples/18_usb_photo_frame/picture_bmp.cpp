/*
 * Чтение картинок BMP: несжатых, от 1 до 32 бит на точку.
 */
#include "picture.h"

// Числа в файле BMP хранятся с младшего байта
static uint32_t number16(const uint8_t *bytes)
{
    return bytes[0] | (bytes[1] << 8);
}
static uint32_t number32(const uint8_t *bytes)
{
    return number16(bytes) | (number16(bytes + 2) << 16);
}

// Яркость цвета. Глаз сильнее всего чувствует зелёный и слабее всего синий,
// поэтому доли разные. В сумме они дают 256.
static uint8_t colorBrightness(const uint8_t *blueGreenRed)
{
    return (blueGreenRed[0] * 29 + blueGreenRed[1] * 150 + blueGreenRed[2] * 77) >> 8;
}

const char *readBmp(File32 &file)
{
    // --- Заголовок: что за картинка ---
    uint8_t header[54];
    if (file.read(header, sizeof(header)) != (int)sizeof(header) || header[0] != 'B' || header[1] != 'M')
    {
        return "Not a BMP file";
    }
    uint32_t pixelsStart = number32(header + 10); // где в файле начинаются точки
    uint32_t headerSize = number32(header + 14);
    int32_t width = (int32_t)number32(header + 18);
    int32_t height = (int32_t)number32(header + 22);
    int bitsPerPixel = number16(header + 28);
    uint32_t compression = number32(header + 30);

    // Обычно строки идут снизу вверх. Отрицательная высота - сверху вниз.
    bool topToBottom = height < 0;
    height = abs(height);

    bool knownFormat = bitsPerPixel == 1 || bitsPerPixel == 4 || bitsPerPixel == 8 ||
                       bitsPerPixel == 24 || bitsPerPixel == 32;
    // 0 - без сжатия, 3 - так часто сохраняют картинки с 32 битами на точку
    bool notCompressed = compression == 0 || (compression == 3 && bitsPerPixel == 32);
    if (headerSize < 40 || !knownFormat || !notCompressed)
    {
        return "BMP type unknown";
    }
    if (!canvasBegin(width, height))
    {
        return "Picture too big";
    }

    // --- Палитра: у картинок до 256 цветов точка - это номер цвета ---
    uint8_t palette[256] = {0};
    if (bitsPerPixel <= 8)
    {
        uint32_t colorCount = number32(header + 46);
        if (colorCount == 0 || colorCount > (1u << bitsPerPixel))
        {
            colorCount = 1u << bitsPerPixel;
        }
        file.seekSet(14 + headerSize);
        for (uint32_t color = 0; color < colorCount; color++)
        {
            uint8_t entry[4]; // синий, зелёный, красный, запас
            if (file.read(entry, sizeof(entry)) != (int)sizeof(entry))
            {
                return "File is cut off";
            }
            palette[color] = colorBrightness(entry);
        }
    }

    // Строка в файле дополняется до числа байтов, кратного 4
    uint32_t rowSize = ((uint32_t)width * bitsPerPixel + 31) / 32 * 4;
    uint8_t *row = (uint8_t *)malloc(rowSize);
    if (row == nullptr)
    {
        return "Not enough RAM";
    }

    const char *error = nullptr;
    file.seekSet(pixelsStart);
    for (int32_t rowNumber = 0; rowNumber < height; rowNumber++)
    {
        int32_t y = topToBottom ? rowNumber : height - 1 - rowNumber;
        if (file.read(row, rowSize) != (int)rowSize)
        {
            error = "File is cut off";
            break;
        }
        for (int32_t x = 0; x < width; x++)
        {
            uint8_t value;
            switch (bitsPerPixel)
            {
            case 1: // 8 точек в байте, первая - старший бит
                value = palette[(row[x / 8] >> (7 - x % 8)) & 1];
                break;
            case 4: // 2 точки в байте
                value = palette[x % 2 == 0 ? row[x / 2] >> 4 : row[x / 2] & 0x0F];
                break;
            case 8:
                value = palette[row[x]];
                break;
            default: // 24 или 32 бита: синий, зелёный, красный
                value = colorBrightness(row + x * (bitsPerPixel / 8));
                break;
            }
            canvasAddPixel(x, y, value);
        }
    }
    free(row);
    if (error == nullptr)
    {
        canvasFinish(false);
    }
    return error;
}
