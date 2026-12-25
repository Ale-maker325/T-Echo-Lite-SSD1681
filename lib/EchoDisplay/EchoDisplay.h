/*
 * EchoDisplay - работа с экраном 1.54" 200x200 на контроллере SSD1681.
 *
 * КАК РАБОТАЕТ ВЫВОД НА ЭКРАН
 *   1. Рисуем командами display.print(), display.drawLine() и другими.
 *      Всё это попадает только в память платы, на экране пока ничего не меняется.
 *   2. Вызываем displayShow() - и готовая картинка появляется на экране.
 *
 * Координаты: (0, 0) - левый верхний угол, X растёт вправо, Y - вниз, до 199.
 * Цвета: GxEPD_BLACK (чёрный) и GxEPD_WHITE (белый).
 * Встроенный шрифт умеет только латиницу и цифры, русских букв в нём нет.
 */
#pragma once

#include "EchoPanel.h" // модель экрана и быстрое обновление

#include <GxEPD2_BW.h>
#include <board_config.h>

// Чёрно-белый экран. Модель DISPLAY_DRIVER выбирается в include/board_config.h.
typedef GxEPD2_BW<EchoPanel, DISPLAY_DRIVER::HEIGHT> EchoScreen;

// Проверка при сборке: размер в настройках обязан совпадать с моделью экрана
static_assert(DISPLAY_WIDTH == DISPLAY_DRIVER::WIDTH && DISPLAY_HEIGHT == DISPLAY_DRIVER::HEIGHT,
              "DISPLAY_WIDTH/HEIGHT do not match DISPLAY_DRIVER, see board_config.h");

// Сам экран. extern: объект создан в EchoDisplay.cpp, здесь только объявлен.
extern EchoScreen display;

// Запустить экран. Вызывайте в setup() после boardBegin().
void displayBegin();

// Стереть картинку в памяти и нарисовать чёрную полосу с заголовком.
// Помещается 16 латинских символов. Ниже заголовка свободно с Y = 30.
void displayTitle(const char *title);

// Показать нарисованное.
//   full = false: быстро и почти без мигания, но постепенно копятся серые следы
//   full = true:  экран мигает, зато картинка идеально чистая
// После DISPLAY_MAX_FAST_UPDATES быстрых обновлений делается полное: оно убирает следы.
void displayShow(bool full = false);
