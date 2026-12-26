/*
 * Пример 06. Проверка всех свободных ножек на гребёнках.
 *
 * ЧТО ДЕЛАЕТ: показывает состояние 14 ножек: 1 (HIGH) или 0 (LOW).
 *   Все ножки работают только как входы с подтяжкой к 3.3 В, поэтому
 *   в покое везде 1. Плата ничего на них не выдаёт.
 * КАК ПРОВЕРИТЬ: соедините проводом нужную ножку с GND -
 *   рядом с её именем появится 0, а строка станет чёрной.
 * ОСТОРОЖНО: не замыкайте на GND контакты 3V3, VBAT и VDDH - это питание!
 *   Не подавайте на ножки больше 3.3 В.
 * ЧТО НУЖНО: плата с экраном и один провод. Расположение - docs/PINOUT.md.
 *
 * ВЕРНУТЬСЯ В МЕНЮ ПРОГРАММ (пример 19): нажмите RST, а когда загорится LED1,
 *   нажмите и держите BOOT 3 секунды. На диске ECHO-DISK должен лежать файл
 *   19_program_menu.uf2 из папки uf2/.
 */
#include <EchoBoard.h>
#include <EchoDisplay.h>
#include <EchoProgram.h>

// Описание одной ножки: номер для Arduino и имя для экрана
struct TestPin
{
    uint8_t pin;
    const char *name;
};

// Сам список ножек лежит в include/board_config.h
static const TestPin PINS[] = {HEADER_PIN_LIST};
static const int PIN_COUNT = sizeof(PINS) / sizeof(PINS[0]); // сколько их всего

// Состояние всех ножек в одном числе: бит номер i - это ножка PINS[i]
uint16_t readPins()
{
    uint16_t state = 0;
    for (int pinIndex = 0; pinIndex < PIN_COUNT; pinIndex++)
    {
        if (digitalRead(PINS[pinIndex].pin) == HIGH)
        {
            state |= (1 << pinIndex); // поставить бит номер i в единицу
        }
    }
    return state;
}

void drawPins(uint16_t state)
{
    displayTitle("GPIO monitor");

    for (int pinIndex = 0; pinIndex < PIN_COUNT; pinIndex++)
    {
        bool high = state & (1 << pinIndex);

        // Два столбца по 7 ножек
        int x = (pinIndex < 7) ? 0 : 100;
        int y = 30 + (pinIndex % 7) * 24;

        // Замкнутую на GND ножку выделяем белым текстом на чёрном
        if (!high)
        {
            display.fillRect(x, y, 98, 22, GxEPD_BLACK);
        }
        display.setTextColor(high ? GxEPD_BLACK : GxEPD_WHITE);
        display.setCursor(x + 4, y + 4);
        display.printf("%s %d", PINS[pinIndex].name, high ? 1 : 0);

        Serial.printf("%s=%d ", PINS[pinIndex].name, high ? 1 : 0);
    }
    Serial.println();
    display.setTextColor(GxEPD_BLACK);
    displayShow();
}

void setup()
{
    // Человек просит вернуться в меню программ? Тогда дальше программа не пойдёт
    const char *returnError = programReturnIfAsked();

    boardBegin();
    displayBegin();
    displayReturnError(returnError); // если не получилось - показать почему
    for (int pinIndex = 0; pinIndex < PIN_COUNT; pinIndex++)
    {
        pinMode(PINS[pinIndex].pin, INPUT_PULLUP);
    }
    delay(5); // дать подтяжкам поднять напряжение
    drawPins(readPins());
}

void loop()
{
    static uint16_t shown = readPins(); // что сейчас на экране

    uint16_t state = readPins();
    if (state != shown) // перерисовываем, только если что-то изменилось
    {
        shown = state;
        drawPins(state);
    }
    delay(20);
}
