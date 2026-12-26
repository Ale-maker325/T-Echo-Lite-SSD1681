/*
 * Пример 08. Температура, влажность и давление (AHT20 и BMP280).
 *
 * ЧТО ДЕЛАЕТ: показывает данные датчиков AHT20 и BMP280.
 *   Подходит и двойной модуль AHT20+BMP280, и отдельный BMP280:
 *   чего нет, то на экране обозначено прочерком.
 *   На экране сверху вниз: температура, влажность и давление
 *   в гектопаскалях и в миллиметрах ртутного столба.
 * КОГДА ОБНОВЛЯЕТСЯ ЭКРАН (все паузы - в board_config.h):
 *   - измерение каждые 10 секунд, результат виден в мониторе порта;
 *   - показания изменились резко - цифры на экране меняются сразу;
 *   - изменились слегка - цифры меняются раз в минуту;
 *   - раз в 5 минут или после 5 быстрых обновлений весь экран рисуется
 *     заново: он мигает 2-3 секунды и снова становится чётким.
 * КАК ПРОВЕРИТЬ: подышите на датчик и подождите 10-20 секунд.
 *   Кнопка BOOT - измерить и обновить весь экран прямо сейчас.
 * ЧТО НУЖНО: модуль НА 3.3 В (см. docs/PINOUT.md):
 *   VCC -> 3V3, GND -> GND, SDA -> P1.04, SCL -> P1.02
 *   Если датчик не найден, запустите пример 05: он покажет адреса на шине.
 *
 * ВЕРНУТЬСЯ В МЕНЮ ПРОГРАММ (пример 19): нажмите RST, а когда загорится LED1,
 *   нажмите и держите BOOT 3 секунды. На диске ECHO-DISK должен лежать файл
 *   19_program_menu.uf2 из папки uf2/.
 */
#include <Adafruit_AHTX0.h>
#include <Adafruit_BMP280.h>
#include <EchoBoard.h>
#include <EchoDisplay.h>
#include <EchoI2C.h>
#include <EchoProgram.h>
#include <Wire.h>

static Adafruit_AHTX0 ahtSensor;
static Adafruit_BMP280 bmpSensor;
static bool hasAht = false; // нашёлся ли AHT20
static bool hasBmp = false; // нашёлся ли BMP280

// Последние измерения
static float temperature = 0, humidity = 0, pressure = 0;
// Что сейчас нарисовано на экране
static float shownTemperature = 0, shownHumidity = 0, shownPressure = 0;
static uint32_t lastMeasureTime = 0; // когда измеряли (мс от запуска платы)

// Нарисовать все показания (пока только в память платы)
void drawValues()
{
    display.fillScreen(GxEPD_WHITE);
    displayRow(0, hasAht || hasBmp, temperature, 1, "*C"); // звёздочка = значок градуса
    displayRow(1, hasAht, humidity, 1, "%");
    displayRow(2, hasBmp, pressure, 1, "hPa");
    displayRow(3, hasBmp, pressure * 0.750062f, 1, "mmHg"); // 1 гПа = 0.750062 мм рт. ст.
}

// Измерить всё, что умеют найденные датчики
void measure()
{
    lastMeasureTime = millis();
    if (hasBmp)
    {
        temperature = bmpSensor.readTemperature();
        pressure = bmpSensor.readPressure() / 100.0f; // паскали -> гектопаскали
    }
    if (hasAht)
    {
        // Температуру берём с AHT20, а с BMP280 - только если AHT20 нет
        sensors_event_t humidityEvent, temperatureEvent;
        ahtSensor.getEvent(&humidityEvent, &temperatureEvent);
        temperature = temperatureEvent.temperature;
        humidity = humidityEvent.relative_humidity;
    }
    Serial.printf("[08] T=%.1f C, H=%.1f %%, P=%.1f hPa\n", temperature, humidity, pressure);
}

// Изменились ли показания хотя бы на 'times' погрешностей датчика
// по сравнению с тем, что сейчас на экране?
// fabsf() убирает минус: важна величина изменения, а не направление.
bool changedBy(float times)
{
    return fabsf(temperature - shownTemperature) >= times * CLIMATE_ERROR_TEMPERATURE ||
           fabsf(humidity - shownHumidity) >= times * CLIMATE_ERROR_HUMIDITY ||
           fabsf(pressure - shownPressure) >= times * CLIMATE_ERROR_PRESSURE;
}

// Показать показания на экране.
//   full = true: медленно, с миганием, зато идеально чётко
void showValues(bool full)
{
    drawValues();
    displayShow(full);
    shownTemperature = temperature; // запомнить, что сейчас на экране
    shownHumidity = humidity;
    shownPressure = pressure;
    Serial.println(full ? "[08] full refresh" : "[08] fast refresh");
}

void setup()
{
    // Человек просит вернуться в меню программ? Тогда дальше программа не пойдёт
    const char *returnError = programReturnIfAsked();

    boardBegin();
    displayBegin();
    displayReturnError(returnError); // если не получилось - показать почему

    i2cBegin();

    hasAht = ahtSensor.begin(&Wire, 0, AHT20_ADDRESS);
    // || означает "или": второй адрес пробуем, только если первый не ответил
    hasBmp = bmpSensor.begin(BMP280_ADDRESS_A) || bmpSensor.begin(BMP280_ADDRESS_B);
    Serial.printf("[08] AHT20: %s, BMP280: %s\n", hasAht ? "ok" : "not found",
                  hasBmp ? "ok" : "not found");

    measure();
    showValues(true); // первые показания выводим сразу
}

// Здесь нет delay(): с ним плата "спала" бы и не замечала нажатий кнопки.
// Вместо этого смотрим на часы millis() и проверяем, не пора ли что-то сделать.
void loop()
{
    // Кнопка BOOT: измерить и показать прямо сейчас
    if (buttonRead() != BUTTON_NONE)
    {
        measure();
        showValues(true);
    }

    if (millis() - lastMeasureTime < SLOW_MEASURE_MS)
    {
        return; // измерять ещё рано
    }
    measure();

    // displayPlanSlow() следит за временем и решает, пора ли обновлять экран
    ScreenPlan plan = displayPlanSlow(changedBy(CLIMATE_BIG_CHANGE));
    if (plan != SCREEN_WAIT)
    {
        showValues(plan == SCREEN_FULL);
    }
}
