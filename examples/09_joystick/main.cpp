/*
 * Пример 09. Пятипозиционный джойстик.
 *
 * ЧТО ДЕЛАЕТ: двигает квадрат по экрану. Нажатие в центр закрашивает его
 *   или делает пустым. Такое управление пригодится для меню.
 * КАК ПРОВЕРИТЬ: наклоняйте джойстик - квадрат сдвигается на одну клетку.
 *   Пока экран обновляется (около секунды), новые нажатия не замечаются.
 * ЧТО НУЖНО: модуль джойстика, это пять обычных кнопок. Подключение к H3:
 *   COM -> GND (контакт 2)      UP -> P1.13 (3)     DOWN   -> P1.15 (4)
 *   LEFT -> P0.29 (5)           RIGHT -> P1.10 (6)  CENTER -> P1.11 (7)
 *   Контакт 1 гребёнки H3 - питание VDDH, его не подключайте!
 *   Если направления перепутаны, поменяйте JOYSTICK_PIN_... в board_config.h.
 *
 * ВЕРНУТЬСЯ В МЕНЮ ПРОГРАММ (пример 19): нажмите RST, а когда загорится LED1,
 *   нажмите и держите BOOT 3 секунды. На диске ECHO-DISK должен лежать файл
 *   19_program_menu.uf2 из папки uf2/.
 */
#include <EchoBoard.h>
#include <EchoDisplay.h>
#include <EchoProgram.h>

// Одна кнопка джойстика: ножка, имя и куда она сдвигает квадрат
struct Direction
{
    uint8_t pin;
    const char *name;
    int stepX;
    int stepY;
};

static const Direction DIRECTIONS[] = {
    {JOYSTICK_PIN_UP, "UP", 0, -1},       {JOYSTICK_PIN_DOWN, "DOWN", 0, 1},
    {JOYSTICK_PIN_LEFT, "LEFT", -1, 0},   {JOYSTICK_PIN_RIGHT, "RIGHT", 1, 0},
    {JOYSTICK_PIN_CENTER, "CENTER", 0, 0},
};

// Поле 8x6 клеток по 24 пикселя, начинается под заголовком
static const int CELL = 24, COLUMNS = 8, ROWS = 6, LEFT_EDGE = 4, TOP_EDGE = 30;

static int column = 3, row = 2;  // в какой клетке квадрат
static bool filled = true;       // закрашен или пустой
static const char *lastName = "-";

void drawField()
{
    displayTitle("Joystick");
    display.drawRect(LEFT_EDGE, TOP_EDGE, COLUMNS * CELL, ROWS * CELL, GxEPD_BLACK);

    int x = LEFT_EDGE + column * CELL + 3;
    int y = TOP_EDGE + row * CELL + 3;
    if (filled)
    {
        display.fillRect(x, y, CELL - 6, CELL - 6, GxEPD_BLACK);
    }
    else
    {
        display.drawRect(x, y, CELL - 6, CELL - 6, GxEPD_BLACK);
    }

    display.setCursor(4, 180);
    display.print(lastName);
    displayShow();
}

void setup()
{
    // Человек просит вернуться в меню программ? Тогда дальше программа не пойдёт
    const char *returnError = programReturnIfAsked();

    boardBegin();
    displayBegin();
    displayReturnError(returnError); // если не получилось - показать почему
    for (const Direction &direction : DIRECTIONS)
    {
        pinMode(direction.pin, INPUT_PULLUP); // не нажато - HIGH, нажато - LOW
    }
    drawField();
    Serial.println("[09] ready");
}

void loop()
{
    for (const Direction &direction : DIRECTIONS)
    {
        if (digitalRead(direction.pin) == HIGH)
        {
            continue; // эта кнопка не нажата
        }
        delay(BUTTON_DEBOUNCE_MS); // переждать дребезг и проверить ещё раз
        if (digitalRead(direction.pin) == HIGH)
        {
            continue;
        }

        // constrain не даёт квадрату выйти за границы поля
        column = constrain(column + direction.stepX, 0, COLUMNS - 1);
        row = constrain(row + direction.stepY, 0, ROWS - 1);
        if (direction.pin == JOYSTICK_PIN_CENTER)
        {
            filled = !filled;
        }
        lastName = direction.name;
        Serial.printf("[09] %s, column %d, row %d\n", direction.name, column, row);
        drawField();

        // Ждём, пока кнопку отпустят: одно нажатие - один шаг
        while (digitalRead(direction.pin) == LOW)
        {
            delay(5);
        }
    }
}
