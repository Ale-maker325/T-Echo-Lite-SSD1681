#include "EchoDisplay.h"

#include <Fonts/FreeSansBold12pt7b.h> // шрифты из библиотеки Adafruit GFX:
#include <Fonts/FreeSansBold18pt7b.h> // чем больше число, тем крупнее буквы
#include <Fonts/FreeSansBold24pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <SPI.h>

// Экран сидит на своей шине SPI (блок SPIM2), а радио - на другой (SPIM3),
// поэтому они не мешают друг другу.
static SPIClass displaySpi(NRF_SPIM2, PIN_EPD_MISO_UNUSED, PIN_EPD_SCLK, PIN_EPD_MOSI);

EchoScreen display(EchoPanel(PIN_EPD_CS, PIN_EPD_DC, PIN_EPD_RST, PIN_EPD_BUSY));

void displayBegin()
{
    // Выбрать обычный 4-проводной SPI
    pinMode(PIN_EPD_BS1, OUTPUT);
    digitalWrite(PIN_EPD_BS1, LOW);

    // 0 = без отладочных сообщений, true = первый вывод сделать полным,
    // 10 = длина импульса сброса в мс, false = обычный режим ножки RST
    display.init(0, true, 10, false, displaySpi, SPISettings(DISPLAY_SPI_HZ, MSBFIRST, SPI_MODE0));

    display.setRotation(DISPLAY_ROTATION);
    display.setTextColor(GxEPD_BLACK);
    display.setTextWrap(false); // длинный текст обрезать, а не переносить
    display.fillScreen(GxEPD_WHITE);
}

void displayTitle(const char *title)
{
    display.fillScreen(GxEPD_WHITE);
    display.fillRect(0, 0, display.width(), 24, GxEPD_BLACK);
    display.setFont();      // встроенный шрифт
    display.setTextSize(2); // размер 2: символ занимает 12x16 пикселей
    display.setTextColor(GxEPD_WHITE);
    display.setCursor(4, 5);
    display.print(title);
    display.setTextColor(GxEPD_BLACK); // дальше снова пишем чёрным
}

// Сколько быстрых обновлений прошло после последнего полного
static uint8_t fastUpdates = 0;
// Когда экран обновляли последний раз: вообще и полностью (мс от запуска)
static uint32_t lastShowTime = 0, lastFullTime = 0;

void displayShow(bool full)
{
    lastShowTime = millis();

    if (full || fastUpdates >= DISPLAY_MAX_FAST_UPDATES)
    {
        display.display(false); // полное обновление
        lastFullTime = lastShowTime;
        fastUpdates = 0;
    }
    else
    {
        display.display(true); // быстрое обновление
        fastUpdates++;
    }

    // Снять высокое напряжение с экрана: картинка на нём сохранится и так
    display.powerOff();
}

ScreenPlan displayPlanSlow(bool bigChange)
{
    // Датчики измеряют раз в 10 секунд, а само измерение занимает время.
    // Запас в 1 секунду нужен, чтобы минута не превращалась в 70 секунд.
    const uint32_t reserve = 1000;

    if (millis() - lastFullTime + reserve >= SLOW_FULL_MS)
    {
        return SCREEN_FULL;
    }
    if (!bigChange && millis() - lastShowTime + reserve < SLOW_SHOW_MS)
    {
        return SCREEN_WAIT;
    }
    // Быстрых обновлений было уже много - пора освежить экран
    return fastUpdates >= SLOW_MAX_FAST_UPDATES ? SCREEN_FULL : SCREEN_FAST;
}

ScreenPlan displayPlanMotion(bool changed)
{
    if (changed)
    {
        return millis() - lastShowTime >= MOTION_SHOW_MS ? SCREEN_FAST : SCREEN_WAIT;
    }
    // Плату положили и не трогают: самое время убрать серые следы
    bool quiet = millis() - lastShowTime >= MOTION_QUIET_MS;
    bool longAgo = millis() - lastFullTime >= MOTION_FULL_MS;
    return (fastUpdates > 0 && quiet && longAgo) ? SCREEN_FULL : SCREEN_WAIT;
}

// ---------------------------------------------------------------------------
//  Готовые картинки
// ---------------------------------------------------------------------------

// Размеры надписи. У этих шрифтов координата Y - это низ букв, а не верх.
struct TextSize
{
    int left;   // отступ от курсора до первой закрашенной точки
    int width;  // ширина
    int height; // высота
};

// Измерить, сколько места займёт надпись
static TextSize measureText(const char *text, const GFXfont *font)
{
    int16_t x, y;
    uint16_t width, height;
    display.setFont(font);
    display.setTextSize(1);
    display.getTextBounds(text, 0, 0, &x, &y, &width, &height);
    return {x, width, height};
}

// Напечатать так, чтобы первая точка была ровно в x, а низ букв - в y
static void printAt(const char *text, const GFXfont *font, int x, int y)
{
    TextSize size = measureText(text, font);
    display.setCursor(x - size.left, y);
    display.print(text);
}

// Напечатать так, чтобы середина надписи была в точке (centerX, centerY)
static void printCentered(const char *text, const GFXfont *font, int centerX, int centerY)
{
    TextSize size = measureText(text, font);
    printAt(text, font, centerX - size.width / 2, centerY + size.height / 2);
}

void displayMessage(const char *big, const char *small)
{
    display.fillScreen(GxEPD_WHITE);
    printCentered(small, &FreeSansBold12pt7b, 100, 40);

    // Буквы вытягиваем вдвое по высоте: так слово видно издалека
    TextSize size = measureText(big, &FreeSansBold24pt7b);
    display.setTextSize(1, 2);
    display.setCursor(100 - size.width / 2 - size.left, 100 + size.height);
    display.print(big);
    display.setTextSize(1);
}

// Значок градуса: в шрифтах его нет. Две окружности дают толстую линию.
static void drawDegree(int x, int y)
{
    display.drawCircle(x, y, 4, GxEPD_BLACK);
    display.drawCircle(x, y, 3, GxEPD_BLACK);
}

void displayRow(int row, bool available, float value, int decimals, const char *unit)
{
    const int firstRowY = 42;   // низ цифр первой строки
    const int rowStep = 50;     // шаг строк: цифры 34 точки + зазор 16
    const int gap = 6;          // зазор между числом и единицей
    const int degreeWidth = 10; // место под значок градуса

    char number[16] = "--"; // показания нет - останется прочерк
    if (available)
    {
        snprintf(number, sizeof(number), "%.*f", decimals, value);
    }
    bool degree = (unit[0] == '*');
    if (degree)
    {
        unit++; // пропустить звёздочку
    }
    // Короткие единицы (C, %) печатаем крупнее, длинные (mmHg) - мельче
    const GFXfont *unitFont = strlen(unit) <= 2 ? &FreeSansBold12pt7b : &FreeSansBold9pt7b;

    int numberWidth = measureText(number, &FreeSansBold24pt7b).width;
    int unitWidth = measureText(unit, unitFont).width + (degree ? degreeWidth : 0);
    int x = (display.width() - numberWidth - gap - unitWidth) / 2; // ровно по центру
    int y = firstRowY + row * rowStep;

    printAt(number, &FreeSansBold24pt7b, x, y);
    x += numberWidth + gap;
    if (degree)
    {
        drawDegree(x + 4, y - 14);
        x += degreeWidth;
    }
    printAt(unit, unitFont, x, y);
}

void displayCompass(int centerX, int centerY, int radius, float heading)
{
    // Неподвижный треугольник сверху: "мы смотрим сюда"
    display.fillTriangle(centerX, centerY - radius - 3, centerX - 8, centerY - radius - 15,
                         centerX + 8, centerY - radius - 15, GxEPD_BLACK);
    display.drawCircle(centerX, centerY, radius, GxEPD_BLACK);
    display.drawCircle(centerX, centerY, radius - 1, GxEPD_BLACK);

    // Стороны света поворачиваются вместе с курсом, как у настоящего компаса
    const char *names[4] = {"N", "E", "S", "W"};
    for (int mark = 0; mark < 12; mark++) // 12 делений через 30 градусов
    {
        float angle = (mark * 30 - heading) * PI / 180.0f;
        float directionX = sinf(angle), directionY = -cosf(angle);
        if (mark % 3 == 0) // каждое третье деление - буква
        {
            printCentered(names[mark / 3], &FreeSansBold12pt7b,
                          centerX + lroundf(directionX * (radius - 14)),
                          centerY + lroundf(directionY * (radius - 14)));
        }
        else
        {
            display.drawLine(centerX + lroundf(directionX * (radius - 9)),
                             centerY + lroundf(directionY * (radius - 9)),
                             centerX + lroundf(directionX * radius),
                             centerY + lroundf(directionY * radius), GxEPD_BLACK);
        }
    }

    // Курс в середине. % 360: вместо 360 градусов пишем 0.
    char text[8];
    snprintf(text, sizeof(text), "%ld", lroundf(heading) % 360);
    printCentered(text, radius >= 75 ? &FreeSansBold24pt7b : &FreeSansBold18pt7b, centerX, centerY);
}

void displayAngle(int centerX, const char *label, float degrees)
{
    printCentered(label, &FreeSansBold9pt7b, centerX, 161);
    char text[8];
    snprintf(text, sizeof(text), "%ld", lroundf(degrees));
    int width = measureText(text, &FreeSansBold18pt7b).width;
    printAt(text, &FreeSansBold18pt7b, centerX - width / 2, 197);
    drawDegree(centerX + width / 2 + 7, 176);
}

void displayReturnError(const char *error)
{
    if (error == nullptr)
    {
        return;
    }
    Serial.printf("Can not return to menu: %s\n", error);
    displayTitle("Return to menu");
    display.setCursor(4, 60);
    display.print("ERROR:");
    display.setCursor(4, 96);
    display.print(error);
    displayShow(true);
    delay(3000);
}
