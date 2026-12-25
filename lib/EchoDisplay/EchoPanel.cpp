#include "EchoPanel.h"

#if DISPLAY_OWN_FAST_TABLE
// Таблица импульсов. Первые 5 строк - что делать с точкой, следующие
// 12 строк - сколько времени, последняя - частота кадров.
static const uint8_t FAST_TABLE[153] = {
    0x00, 0x40, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // чёрная осталась чёрной: чуть подкрасить
    0x80, 0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // меняется на белую
    0x40, 0x40, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // меняется на чёрную
    0x00, 0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // белая осталась белой: чуть отбелить
    0x00, 0x00, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // общий электрод
    0x0F, 0, 0, 0, 0, 0, 0,                   // основной импульс: 15 кадров
    0x01, 0x01, 0, 0, 0, 0, 0,                // подкрашивание: 1 + 1 кадр
    0, 0, 0, 0, 0, 0, 0,                      // остальные шаги не используются
    0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0,
    0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0, 0, 0,
};
#endif

void EchoPanel::refresh(int16_t x, int16_t y, int16_t width, int16_t height)
{
#if DISPLAY_OWN_FAST_TABLE
    if (_initial_refresh) // самое первое обновление всегда должно быть полным
    {
        DISPLAY_DRIVER::refresh(false);
        return;
    }

    _writeCommand(0x32); // загрузить таблицу импульсов
    for (uint8_t value : FAST_TABLE)
    {
        _writeData(value);
    }
    _writeCommand(0x3F); // как закончить импульсы
    _writeData(0x02);
    _writeCommand(0x03); // напряжение строк
    _writeData(0x17);
    _writeCommand(0x04); // напряжения столбцов
    _writeData(0x41);
    _writeData(0xB0);
    _writeData(0x32);
    _writeCommand(0x2C); // напряжение общего электрода (VCOM)
    _writeData(0x28);
    _writeCommand(0x3C); // тонкую рамку вокруг картинки не трогать
    _writeData(0x80);

    _writeCommand(0x22); // включить питание экрана, обновить, выключить питание
    _writeData(0xCF);
    _writeCommand(0x20); // начали!
    _waitWhileBusy("fast refresh", partial_refresh_time);
    _power_is_on = false; // питание экрана уже выключено командой 0xCF

    // Наша таблица не должна достаться полному обновлению. Этот флаг просит
    // библиотеку заново настроить экран перед следующей записью картинки.
    _init_display_done = false;
#else
    DISPLAY_DRIVER::refresh(x, y, width, height);
#endif
}
