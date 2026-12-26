/*
 * Пример 03. Светодиоды и кнопка BOOT.
 *
 * ЧТО ДЕЛАЕТ: различает три вида нажатий и считает их на экране:
 *   короткое - переключает светодиод A, двойное - B, удержание - C.
 * КАК ПРОВЕРИТЬ: нажимайте BOOT и следите за светодиодами и экраном.
 *   На некоторых платах часть светодиодов не установлена.
 *   Пока экран обновляется (около секунды), нажатия не замечаются.
 * ЧТО НУЖНО: только плата с экраном.
 *
 * ВЕРНУТЬСЯ В МЕНЮ ПРОГРАММ (пример 19): нажмите RST, а когда загорится LED1,
 *   нажмите и держите BOOT 3 секунды. На диске ECHO-DISK должен лежать файл
 *   19_program_menu.uf2 из папки uf2/.
 */
#include <EchoBoard.h>
#include <EchoDisplay.h>
#include <EchoProgram.h>

// Состояние светодиодов и счётчики нажатий
static bool ledA = false, ledB = false, ledC = false;
static int clicks = 0, doubles = 0, longs = 0;

void drawScreen()
{
    displayTitle("LED + button");
    display.setCursor(4, 44);
    display.printf("Click:  %d", clicks);
    display.setCursor(4, 74);
    display.printf("Double: %d", doubles);
    display.setCursor(4, 104);
    display.printf("Long:   %d", longs);
    display.setCursor(4, 150);
    // Запись "условие ? да : нет" выбирает одно из двух значений
    display.printf("A:%s B:%s C:%s", ledA ? "1" : "0", ledB ? "1" : "0", ledC ? "1" : "0");
    displayShow();
}

void setup()
{
    // Человек просит вернуться в меню программ? Тогда дальше программа не пойдёт
    const char *returnError = programReturnIfAsked();

    boardBegin();
    displayBegin();
    displayReturnError(returnError); // если не получилось - показать почему
    drawScreen();
    Serial.println("[03] ready, press BOOT");
}

void loop()
{
    switch (buttonRead())
    {
    case BUTTON_CLICK:
        clicks++;
        ledA = !ledA; // было включено - выключить, и наоборот
        ledSet(PIN_LED_A, ledA);
        Serial.println("[03] click");
        break;
    case BUTTON_DOUBLE:
        doubles++;
        ledB = !ledB;
        ledSet(PIN_LED_B, ledB);
        Serial.println("[03] double click");
        break;
    case BUTTON_LONG:
        longs++;
        ledC = !ledC;
        ledSet(PIN_LED_C, ledC);
        Serial.println("[03] long press");
        break;
    default:
        return; // ничего не нажато - экран не трогаем
    }
    drawScreen();
}
