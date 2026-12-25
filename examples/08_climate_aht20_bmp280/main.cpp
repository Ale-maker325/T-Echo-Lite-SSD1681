/*
 * Пример 08. Температура, влажность и давление.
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
 */
#include <Adafruit_AHTX0.h>
#include <Adafruit_BMP280.h>
#include <EchoBoard.h>
#include <EchoDisplay.h>
#include <Fonts/FreeSansBold12pt7b.h> // шрифты из библиотеки Adafruit GFX:
#include <Fonts/FreeSansBold24pt7b.h> // чем больше число, тем крупнее буквы
#include <Fonts/FreeSansBold9pt7b.h>
#include <Wire.h>

static Adafruit_AHTX0 aht;
static Adafruit_BMP280 bmp;
static bool hasAht = false; // нашёлся ли AHT20
static bool hasBmp = false; // нашёлся ли BMP280

// Последние измерения
static float temperature = 0, humidity = 0, pressure = 0;
// Что сейчас нарисовано на экране
static float shownTemperature = 0, shownHumidity = 0, shownPressure = 0;
// Когда последний раз измеряли, меняли цифры и рисовали весь экран
// (миллисекунды от запуска платы)
static uint32_t lastMeasureTime = 0, lastShowTime = 0, lastFullTime = 0;
// Сколько быстрых обновлений было после последнего полного
static int fastUpdates = 0;

// Расположение строк. У этих шрифтов координата Y - это низ цифр, а не верх.
static const int FIRST_ROW_Y = 42; // низ цифр первой строки
static const int ROW_STEP = 50;    // шаг строк: цифры 34 точки + зазор 16
static const int UNIT_GAP = 6;     // зазор между числом и единицей измерения
static const int DEGREE_WIDTH = 10; // место под значок градуса

// Нарисовать строку "число + единица измерения" ровно по центру экрана.
//   row    - номер строки сверху: 0, 1, 2, 3
//   degree - нужен ли значок градуса (в шрифте его нет, рисуем кружком)
void drawRow(int row, bool available, float value, const char *unit, const GFXfont *unitFont,
             bool degree)
{
    char number[12] = "--"; // датчика нет - останется прочерк
    if (available)
    {
        snprintf(number, sizeof(number), "%.1f", value);
    }

    // getTextBounds() измеряет, сколько места займёт текст: ширину и высоту,
    // а также отступ от курсора до первой закрашенной точки (numberX, unitX).
    int16_t numberX, unitX, unusedY;
    uint16_t numberWidth, unitWidth, unusedHeight;
    display.setFont(&FreeSansBold24pt7b);
    display.getTextBounds(number, 0, 0, &numberX, &unusedY, &numberWidth, &unusedHeight);
    display.setFont(unitFont);
    display.getTextBounds(unit, 0, 0, &unitX, &unusedY, &unitWidth, &unusedHeight);

    int degreeWidth = degree ? DEGREE_WIDTH : 0; // если degree - 10, иначе 0
    int total = numberWidth + UNIT_GAP + degreeWidth + unitWidth;
    int left = (display.width() - total) / 2; // поровну пустого места слева и справа
    int y = FIRST_ROW_Y + row * ROW_STEP;

    // Крупное число
    display.setFont(&FreeSansBold24pt7b);
    display.setCursor(left - numberX, y);
    display.print(number);

    // Единица измерения помельче
    int unitLeft = left + numberWidth + UNIT_GAP;
    if (degree)
    {
        // Две окружности одна в другой дают толстую линию
        display.drawCircle(unitLeft + 4, y - 14, 4, GxEPD_BLACK);
        display.drawCircle(unitLeft + 4, y - 14, 3, GxEPD_BLACK);
    }
    display.setFont(unitFont);
    display.setCursor(unitLeft + degreeWidth - unitX, y);
    display.print(unit);
}

// Нарисовать все показания (пока только в память платы)
void drawValues()
{
    display.fillScreen(GxEPD_WHITE);
    drawRow(0, hasAht || hasBmp, temperature, "C", &FreeSansBold12pt7b, true);
    drawRow(1, hasAht, humidity, "%", &FreeSansBold12pt7b, false);
    drawRow(2, hasBmp, pressure, "hPa", &FreeSansBold9pt7b, false);
    // 1 гПа = 0.750062 мм ртутного столба
    drawRow(3, hasBmp, pressure * 0.750062f, "mmHg", &FreeSansBold9pt7b, false);
}

// Измерить всё, что умеют найденные датчики
void measure()
{
    lastMeasureTime = millis();
    if (hasBmp)
    {
        temperature = bmp.readTemperature();
        pressure = bmp.readPressure() / 100.0f; // паскали -> гектопаскали
    }
    if (hasAht)
    {
        // Температуру берём с AHT20, а с BMP280 - только если AHT20 нет
        sensors_event_t humidityEvent, temperatureEvent;
        aht.getEvent(&humidityEvent, &temperatureEvent);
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

// Запомнить, что и когда мы показали
void rememberShown()
{
    shownTemperature = temperature;
    shownHumidity = humidity;
    shownPressure = pressure;
    lastShowTime = lastMeasureTime; // отсчёт ведём от момента измерения
}

// Обновить экран полностью: медленно, с миганием, зато идеально чётко
void showFull()
{
    drawValues();
    displayShow(true); // true = полное обновление

    rememberShown();
    lastFullTime = lastMeasureTime;
    fastUpdates = 0;
    Serial.println("[08] full refresh");
}

// Обновить экран быстро: меняются только те точки, которые стали другими
void showFast(const char *reason)
{
    drawValues();
    displayShow(); // без true = быстрое обновление

    rememberShown();
    fastUpdates++;
    Serial.printf("[08] fast refresh: %s\n", reason);
}

void setup()
{
    boardBegin();
    displayBegin();

    Wire.setPins(PIN_I2C_SDA, PIN_I2C_SCL);
    Wire.begin();
    delay(100); // датчикам нужно время проснуться после включения питания

    hasAht = aht.begin(&Wire, 0, AHT20_ADDRESS);
    // || означает "или": второй адрес пробуем, только если первый не ответил
    hasBmp = bmp.begin(BMP280_ADDRESS_A) || bmp.begin(BMP280_ADDRESS_B);
    Serial.printf("[08] AHT20: %s, BMP280: %s\n", hasAht ? "ok" : "not found",
                  hasBmp ? "ok" : "not found");

    measure();
    showFull(); // первые показания выводим сразу
}

// Здесь нет delay(): с ним плата "спала" бы и не замечала нажатий кнопки.
// Вместо этого смотрим на часы millis() и проверяем, не пора ли что-то сделать.
void loop()
{
    // Кнопка BOOT: измерить и показать прямо сейчас
    if (buttonRead() != BUTTON_NONE)
    {
        measure();
        showFull();
    }

    if (millis() - lastMeasureTime < CLIMATE_MEASURE_MS)
    {
        return; // измерять ещё рано
    }
    measure();

    // Решаем, что делать с экраном. Проверяем по порядку, от важного к обычному.
    bool fullIsDue = millis() - lastFullTime >= CLIMATE_FULL_MS;
    bool minutePassed = millis() - lastShowTime >= CLIMATE_SHOW_MS;
    bool bigChange = changedBy(CLIMATE_BIG_CHANGE);

    if (fullIsDue)
    {
        showFull();
    }
    else if (bigChange || minutePassed)
    {
        if (fastUpdates >= CLIMATE_MAX_FAST_UPDATES)
        {
            showFull(); // быстрых было уже много, пора освежить экран
        }
        else
        {
            showFast(bigChange ? "big change" : "every minute");
        }
    }
}
