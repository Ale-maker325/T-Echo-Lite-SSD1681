/*
 * Пример 02. Быстрое обновление экрана.
 *
 * ЧТО ДЕЛАЕТ: показывает секундомер. Цифры меняются без мигания всего экрана.
 *   Время от времени обновление полное: экран мигает и очищается от следов.
 * КАК ПРОВЕРИТЬ: цифры растут, в мониторе порта видно время обновления.
 *   Кнопка BOOT обнуляет секундомер.
 * ЧТО НУЖНО: только плата с экраном.
 */
#include <EchoBoard.h>
#include <EchoDisplay.h>

static uint32_t startedAt = 0;        // когда запустили секундомер
static uint32_t lastShown = UINT32_MAX; // какую секунду показали последней

void setup()
{
    boardBegin();
    displayBegin();
    startedAt = millis();
}

void loop()
{
    if (buttonRead() != BUTTON_NONE)
    {
        startedAt = millis();
        lastShown = UINT32_MAX; // заставить экран обновиться
    }

    // millis() - время работы платы в миллисекундах
    uint32_t seconds = (millis() - startedAt) / 1000;
    if (seconds == lastShown)
    {
        return; // секунда ещё не сменилась, обновлять нечего
    }
    lastShown = seconds;

    displayTitle("Fast refresh");
    display.setTextSize(5);
    display.setCursor(26, 80);
    // %02lu - число минимум из двух цифр, с нулём впереди: 05
    display.printf("%02lu:%02lu", (unsigned long)(seconds / 60), (unsigned long)(seconds % 60));
    display.setTextSize(1);
    display.setCursor(4, 186);
    display.print("BOOT: reset");

    uint32_t refreshStart = millis();
    displayShow();
    Serial.printf("[02] %lu s, refresh %lu ms\n", (unsigned long)seconds,
                  (unsigned long)(millis() - refreshStart));
}
