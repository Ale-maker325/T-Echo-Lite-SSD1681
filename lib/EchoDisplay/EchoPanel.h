/*
 * EchoPanel - улучшенное быстрое обновление экрана на SSD1681.
 *
 * ЗАЧЕМ ЭТО НУЖНО
 *   Чёрные и белые частицы внутри экрана двигают короткие импульсы напряжения.
 *   Какие именно импульсы подавать, записано в таблице (по-английски LUT).
 *   Библиотека GxEPD2 при быстром обновлении берёт таблицу, зашитую в сам экран.
 *   На нашем экране с ней бледнела вся картинка. Поэтому здесь используется
 *   таблица компании Waveshare для таких же экранов 200x200 на SSD1681:
 *   она слегка "подкрашивает" и те точки, которые не менялись.
 *
 * Новичку менять этот файл не нужно. Вернуть старый режим можно
 * параметром DISPLAY_OWN_FAST_TABLE в include/board_config.h.
 *
 * Таблица взята из файла EPD_1in54_V2.c (Waveshare team, лицензия MIT):
 * https://github.com/waveshareteam/e-Paper
 */
#pragma once

#include <GxEPD2_BW.h>
#include <board_config.h>

// ": public DISPLAY_DRIVER" означает: берём готовый класс экрана из GxEPD2
// и заменяем в нём только одну функцию - быстрое обновление.
class EchoPanel : public DISPLAY_DRIVER
{
public:
    using DISPLAY_DRIVER::DISPLAY_DRIVER; // создаётся так же, как исходный класс
    using DISPLAY_DRIVER::refresh;        // полное обновление остаётся прежним

    // Быстрое обновление. Библиотека вызывает эту функцию сама.
    void refresh(int16_t x, int16_t y, int16_t width, int16_t height) override;
};
