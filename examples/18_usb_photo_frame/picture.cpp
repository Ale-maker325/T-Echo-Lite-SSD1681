#include "picture.h"

#include <EchoDisplay.h>

static const int WHITE = 255; // яркость точки: 0 - чёрная, 255 - белая

// Готовая картинка размером с экран, один байт яркости на точку (40 КБ)
static uint8_t brightness[DISPLAY_HEIGHT][DISPLAY_WIDTH];

// Уменьшенная картинка. При уменьшении в одну её точку попадает несколько
// точек из файла: складываем их яркость, а в конце делим на количество. Так
// мелочи не пропадают. Сумма 16 x 16 точек по 255 ещё помещается в 16 бит,
// отсюда и предел PICTURE_MAX_SIDE: 200 x 16 = 3200.
static uint16_t sum[DISPLAY_HEIGHT][DISPLAY_WIDTH];

static int sourceWidth, sourceHeight; // размер картинки в файле
static int turnedWidth, turnedHeight; // он же после поворота
static int smallWidth, smallHeight;   // размер уменьшенной картинки
static bool swapSides, mirrorX, mirrorY;

// Разделить с округлением вверх
static int divideUp(int value, int divider)
{
    return (value + divider - 1) / divider;
}

// Вписать картинку в экран: длинная сторона займёт его целиком
static void fitToScreen(int width, int height, int &shownWidth, int &shownHeight)
{
    if (width * DISPLAY_HEIGHT >= height * DISPLAY_WIDTH)
    {
        shownWidth = DISPLAY_WIDTH;
        shownHeight = divideUp(height * DISPLAY_WIDTH, width);
    }
    else
    {
        shownHeight = DISPLAY_HEIGHT;
        shownWidth = divideUp(width * DISPLAY_HEIGHT, height);
    }
}

bool canvasBegin(int width, int height, int rotation)
{
    if (width < 1 || height < 1 || width > PICTURE_MAX_SIDE || height > PICTURE_MAX_SIDE)
    {
        return false;
    }
    sourceWidth = width;
    sourceHeight = height;

    // Телефон не поворачивает снимок, а только пишет в файл, как его держали:
    //   1 - ровно, 3 - вверх ногами, 6 и 8 - на боку, 2, 4, 5, 7 - то же
    //   самое, но в зеркале. Поворот на бок меняет местами ширину и высоту.
    swapSides = rotation >= 5 && rotation <= 8;
    mirrorX = rotation == 2 || rotation == 3 || rotation == 7 || rotation == 8;
    mirrorY = rotation == 3 || rotation == 4 || rotation == 6 || rotation == 7;
    turnedWidth = swapSides ? height : width;
    turnedHeight = swapSides ? width : height;

    smallWidth = turnedWidth;
    smallHeight = turnedHeight;
    if (turnedWidth > DISPLAY_WIDTH || turnedHeight > DISPLAY_HEIGHT)
    {
        fitToScreen(turnedWidth, turnedHeight, smallWidth, smallHeight);
    }
    memset(sum, 0, sizeof(sum));
    return true;
}

void canvasAddPixel(int x, int y, uint8_t value)
{
    if (x < 0 || y < 0 || x >= sourceWidth || y >= sourceHeight)
    {
        return;
    }
    if (mirrorX)
    {
        x = sourceWidth - 1 - x;
    }
    if (mirrorY)
    {
        y = sourceHeight - 1 - y;
    }
    int column = (swapSides ? y : x) * smallWidth / turnedWidth;
    int row = (swapSides ? x : y) * smallHeight / turnedHeight;
    sum[row][column] += value;
}

// Сколько точек файла попало в точку number уменьшенной картинки
static int pixelsInside(int number, int bigSize, int smallSize)
{
    return divideUp((number + 1) * bigSize, smallSize) - divideUp(number * bigSize, smallSize);
}

// Старые фото выцветают: чёрное становится серым, белое - жёлтым. Находим
// самое тёмное и самое светлое место и растягиваем яркость между ними от
// чёрного до белого. По 1 % точек с краёв не считаем: это блики и пылинки.
static void improveContrast()
{
    static uint32_t pixelsWithValue[256];
    memset(pixelsWithValue, 0, sizeof(pixelsWithValue));
    for (int y = 0; y < smallHeight; y++)
    {
        for (int x = 0; x < smallWidth; x++)
        {
            pixelsWithValue[sum[y][x]]++;
        }
    }
    uint32_t extremePixels = smallWidth * smallHeight / 100;
    int darkest = 0, lightest = WHITE;
    for (uint32_t passed = pixelsWithValue[0]; darkest < WHITE && passed <= extremePixels;)
    {
        passed += pixelsWithValue[++darkest];
    }
    for (uint32_t passed = pixelsWithValue[WHITE]; lightest > 0 && passed <= extremePixels;)
    {
        passed += pixelsWithValue[--lightest];
    }
    if (lightest - darkest < PICTURE_MIN_CONTRAST)
    {
        return; // почти ровный цвет: усиливать нечего, вылезет только шум
    }
    for (int y = 0; y < smallHeight; y++)
    {
        for (int x = 0; x < smallWidth; x++)
        {
            int value = (sum[y][x] - darkest) * WHITE / (lightest - darkest);
            sum[y][x] = constrain(value, 0, WHITE);
        }
    }
}

// Место точки экрана на маленькой картинке, в долях 1/256 точки
static int placeInSmall(int position, int shownSize, int smallSize)
{
    int place = (2 * position + 1) * smallSize * 128 / shownSize - 128;
    return constrain(place, 0, (smallSize - 1) * 256);
}

void canvasFinish(bool isPhoto)
{
    // Из суммы получаем среднюю яркость
    for (int y = 0; y < smallHeight; y++)
    {
        int rows = pixelsInside(y, turnedHeight, smallHeight);
        for (int x = 0; x < smallWidth; x++)
        {
            sum[y][x] /= rows * pixelsInside(x, turnedWidth, smallWidth);
        }
    }

    int shownWidth = smallWidth, shownHeight = smallHeight;
    if (isPhoto)
    {
        if (PICTURE_AUTO_CONTRAST)
        {
            improveContrast();
        }
        fitToScreen(smallWidth, smallHeight, shownWidth, shownHeight);
    }

    // Ставим в середину экрана. Если фото меньше экрана, растягиваем: яркость
    // новой точки берём между четырьмя соседними, тогда нет "кубиков".
    memset(brightness, WHITE, sizeof(brightness));
    int left = (DISPLAY_WIDTH - shownWidth) / 2;
    int top = (DISPLAY_HEIGHT - shownHeight) / 2;
    for (int y = 0; y < shownHeight; y++)
    {
        int placeY = placeInSmall(y, shownHeight, smallHeight);
        int row = placeY / 256, partY = placeY % 256;
        int nextRow = min(row + 1, smallHeight - 1);
        for (int x = 0; x < shownWidth; x++)
        {
            int placeX = placeInSmall(x, shownWidth, smallWidth);
            int column = placeX / 256, partX = placeX % 256;
            int nextColumn = min(column + 1, smallWidth - 1);
            int upper = sum[row][column] * (256 - partX) + sum[row][nextColumn] * partX;
            int lower = sum[nextRow][column] * (256 - partX) + sum[nextRow][nextColumn] * partX;
            brightness[top + y][left + x] = (upper * (256 - partY) + lower * partY) / 65536;
        }
    }
}

const char *pictureRead(File32 &file)
{
    // Вид картинки узнаём по первым байтам: имя файла может и обмануть
    uint8_t start[12] = {0};
    file.read(start, sizeof(start));
    file.seekSet(0);
    if (start[0] == 0xFF && start[1] == 0xD8)
    {
        return readJpg(file);
    }
    if (start[0] == 'B' && start[1] == 'M')
    {
        return readBmp(file);
    }
    return "Save it as JPG"; // HEIC, PNG, WEBP и прочее
}

void pictureDraw()
{
    // Экран умеет только чёрное и белое. Серый получаем частыми точками,
    // как в газете. Метод Флойда - Стейнберга: точку округляем до чёрной или
    // белой, а ошибку округления раздаём соседям справа и снизу.
    // Две строки ошибок: текущая и следующая. По краям запас в одну точку.
    static int errors[2][DISPLAY_WIDTH + 2];
    memset(errors, 0, sizeof(errors));

    display.fillScreen(GxEPD_WHITE);
    for (int y = 0; y < DISPLAY_HEIGHT; y++)
    {
        int *current = errors[y % 2] + 1;
        int *next = errors[(y + 1) % 2] + 1;
        memset(next - 1, 0, sizeof(errors[0]));
        for (int x = 0; x < DISPLAY_WIDTH; x++)
        {
            int wanted = brightness[y][x] + current[x] / 16;
            bool black = wanted < 128;
            if (black)
            {
                display.drawPixel(x, y, GxEPD_BLACK);
            }
            int error = wanted - (black ? 0 : WHITE);
            current[x + 1] += error * 7; // доли ошибки: 7/16, 3/16, 5/16 и 1/16
            next[x - 1] += error * 3;
            next[x] += error * 5;
            next[x + 1] += error * 1;
        }
    }
}
