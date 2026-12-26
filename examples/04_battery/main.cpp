/*
 * Пример 04. Напряжение аккумулятора.
 *
 * ЧТО ДЕЛАЕТ: регулярно измеряет напряжение и показывает заряд.
 * КАК ПРОВЕРИТЬ: сравните число на экране с показаниями мультиметра.
 *   При подключённом USB показано напряжение зарядки, а без аккумулятора
 *   значение вообще ничего не означает.
 * ЧТО НУЖНО: плата с экраном и Li-ion аккумулятор на 3.7 В.
 *   ПРОВЕРЬТЕ ПОЛЯРНОСТЬ разъёма: у аккумуляторов она бывает разной!
 *
 * ВЕРНУТЬСЯ В МЕНЮ ПРОГРАММ (пример 19): нажмите RST, а когда загорится LED1,
 *   нажмите и держите BOOT 3 секунды. На диске ECHO-DISK должен лежать файл
 *   19_program_menu.uf2 из папки uf2/.
 */
#include <EchoBoard.h>
#include <EchoDisplay.h>
#include <EchoProgram.h>

void setup()
{
    // Человек просит вернуться в меню программ? Тогда дальше программа не пойдёт
    const char *returnError = programReturnIfAsked();

    boardBegin();
    displayBegin();
    displayReturnError(returnError); // если не получилось - показать почему
}

void loop()
{
    float volts = batteryVoltage();
    int percent = batteryPercent(volts);
    Serial.printf("[04] battery %.2f V, about %d %%\n", volts, percent);

    displayTitle("Battery");
    display.setTextSize(4);
    display.setCursor(28, 50);
    display.printf("%.2f V", volts); // %.2f - два знака после точки

    // Значок батарейки: контур, "носик" справа и закрашенная часть
    display.drawRect(20, 110, 150, 50, GxEPD_BLACK);
    display.fillRect(170, 124, 8, 22, GxEPD_BLACK);
    display.fillRect(24, 114, 142 * percent / 100, 42, GxEPD_BLACK);

    display.setTextSize(2);
    display.setCursor(70, 172);
    display.printf("~%d%%", percent); // %% выводит сам знак процента
    displayShow();

    delay(BATTERY_PERIOD_MS);
}
