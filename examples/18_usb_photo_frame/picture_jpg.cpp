/*
 * Чтение фотографий JPG. Распаковывает их библиотека JPEGDEC.
 */
#include "picture.h"

#include <JPEGDEC.h>

static JPEGDEC decoder; // занимает около 18 КБ, поэтому не внутри функции
static bool hasPixels;

// --- Эти функции библиотека вызывает сама, когда ей что-то нужно ---

// Прочитать кусок файла. iPos библиотека просит менять нас.
static int32_t readPart(JPEGFILE *jpegFile, uint8_t *buffer, int32_t length)
{
    File32 *file = (File32 *)jpegFile->fHandle;
    int32_t received = max(0, (int)file->read(buffer, length));
    jpegFile->iPos += received;
    return received;
}

// Перейти на другое место файла
static int32_t moveTo(JPEGFILE *jpegFile, int32_t position)
{
    File32 *file = (File32 *)jpegFile->fHandle;
    file->seekSet(position);
    jpegFile->iPos = position;
    return position;
}

// Яркость цвета, упакованного в 16 бит: 5 бит красный, 6 зелёный, 5 синий
static uint8_t colorBrightness(uint16_t color)
{
    int red = (color >> 11) * 255 / 31;
    int green = ((color >> 5) & 63) * 255 / 63;
    int blue = (color & 31) * 255 / 31;
    return (red * 77 + green * 150 + blue * 29) >> 8; // доли как в picture_bmp.cpp
}

// Готов очередной кусочек картинки: яркость (8 бит на точку) или цвет (16 бит)
static int takePixels(JPEGDRAW *part)
{
    const uint8_t *pixels = (const uint8_t *)part->pPixels;
    bool colored = part->iBpp == 16;
    for (int y = 0; y < part->iHeight; y++)
    {
        for (int x = 0; x < part->iWidthUsed; x++)
        {
            int number = y * part->iWidth + x;
            uint8_t value = colored ? colorBrightness(part->pPixels[number]) : pixels[number];
            canvasAddPixel(part->x + x, part->y + y, value);
        }
    }
    hasPixels = true;
    return 1; // 1 - продолжать
}

const char *readJpg(File32 &file)
{
    // Файл закроет тот, кто открыл, поэтому функцию закрытия не даём
    if (!decoder.open(&file, file.fileSize(), nullptr, readPart, moveTo, takePixels))
    {
        return decoder.getLastError() == JPEG_UNSUPPORTED_FEATURE ? "JPG type unknown" : "JPG is damaged";
    }
    // Библиотека умеет сразу уменьшать в 2, 4 и 8 раз, это намного быстрее.
    // Уменьшаем так, чтобы осталось хотя бы вдвое больше точек, чем на экране.
    int longSide = max(decoder.getWidth(), decoder.getHeight());
    int divider = 8;
    while (divider > 1 && longSide / divider < DISPLAY_WIDTH * 2)
    {
        divider /= 2;
    }
    // "Прогрессивный" JPG (бывает из интернета и мессенджеров) библиотека
    // читает только уменьшенным в 8 раз. Чёткость будет ниже.
    bool progressive = decoder.getJPEGType() == JPEG_MODE_PROGRESSIVE;
    if (progressive)
    {
        divider = 8;
    }
    // Цвет экрану не нужен, просим только яркость. Но у прогрессивных файлов
    // библиотека 1.8.5 при этом портит чужую память, и плата зависает.
    // Поэтому у них берём цвет, а яркость считаем сами.
    decoder.setPixelType(progressive ? RGB565_LITTLE_ENDIAN : EIGHT_BIT_GRAYSCALE);

    Serial.printf("[18] JPG %d x %d, 1/%d, rotation %d%s\n", decoder.getWidth(), decoder.getHeight(), divider,
                  decoder.getOrientation(), progressive ? ", progressive" : "");

    // Размер после уменьшения, с округлением вверх
    int width = (decoder.getWidth() + divider - 1) / divider;
    int height = (decoder.getHeight() + divider - 1) / divider;
    if (!canvasBegin(width, height, decoder.getOrientation()))
    {
        return "Picture too big";
    }

    hasPixels = false;
    // Названия JPEG_SCALE_HALF, _QUARTER, _EIGHTH - это и есть числа 2, 4, 8
    bool success = decoder.decode(0, 0, divider == 1 ? 0 : divider);
    if (!success || !hasPixels)
    {
        return hasPixels ? "JPG is damaged" : "JPG type unknown";
    }
    canvasFinish(true);
    return nullptr;
}
