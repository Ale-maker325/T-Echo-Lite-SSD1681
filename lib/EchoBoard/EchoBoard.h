/*
 * EchoBoard - простые функции для самой платы:
 * питание, светодиоды, кнопка BOOT и аккумулятор.
 */
#pragma once

#include <Arduino.h>
#include <Adafruit_TinyUSB.h> // нужна, чтобы Serial работал через USB
#include <board_config.h> // все настройки и выводы платы

// Что пользователь сделал с кнопкой
enum ButtonEvent
{
    BUTTON_NONE,   // ничего нового
    BUTTON_CLICK,  // одно короткое нажатие
    BUTTON_DOUBLE, // два коротких нажатия подряд
    BUTTON_LONG    // долгое удержание
};

// Подготовить плату. Вызывайте первой строкой в setup() каждой программы.
void boardBegin();

// Включить (true) или выключить (false) светодиод, например ledSet(PIN_LED_A, true)
void ledSet(uint8_t ledPin, bool on);

// Узнать, что произошло с кнопкой. Вызывайте часто, на каждом проходе loop().
ButtonEvent buttonRead();

// Напряжение аккумулятора в вольтах
float batteryVoltage();

// Примерный заряд в процентах (0..100), рассчитанный по напряжению
int batteryPercent(float volts);
