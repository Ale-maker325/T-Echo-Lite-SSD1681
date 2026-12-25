#include "EchoDisplay.h"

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
    display.setTextSize(2); // размер 2: символ занимает 12x16 пикселей
    display.setTextColor(GxEPD_WHITE);
    display.setCursor(4, 5);
    display.print(title);
    display.setTextColor(GxEPD_BLACK); // дальше снова пишем чёрным
}

// Сколько быстрых обновлений прошло после последнего полного
static uint8_t fastUpdates = 0;

void displayShow(bool full)
{

    if (full || fastUpdates >= DISPLAY_MAX_FAST_UPDATES)
    {
        display.display(false); // полное обновление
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
