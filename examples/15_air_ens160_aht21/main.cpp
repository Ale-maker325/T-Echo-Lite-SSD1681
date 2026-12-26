/*
 * Пример 15. Качество воздуха: модуль ENS160+AHT21.
 *
 * ЧТО ДЕЛАЕТ: показывает сверху вниз температуру, влажность, eCO2 и TVOC.
 *   eCO2 (ppm) - РАСЧЁТНЫЙ углекислый газ. Датчик измеряет не сам CO2, а
 *                летучие вещества, и по ним прикидывает CO2.
 *                Свежий воздух около 400, выше 1000 - пора проветрить.
 *   TVOC (ppb) - летучие вещества: спирт, краска, духи. Чем меньше, тем лучше.
 *   В монитор порта выводится ещё AQI: оценка от 1 (отлично) до 5 (плохо).
 * КАК ПРОВЕРИТЬ: поднесите ватку со спиртом - TVOC и eCO2 вырастут.
 *   Первые 3 минуты вместо них будет "--": датчик прогревается.
 *   Новый датчик в первый час работы может показывать неточно.
 * КНОПКА BOOT: измерить и обновить экран прямо сейчас.
 *
 * ВЫВОДЫ МОДУЛЯ. Нужны только первые четыре.
 *   VIN -> 3V3          питание (на некоторых модулях подписан VCC)
 *   GND -> GND          общий провод (минус)
 *   SCL -> P1.02        такт шины I2C
 *   SDA -> P1.04        данные шины I2C
 *   3V3                 выход стабилизатора модуля, не подключать
 *   ADD                 адрес: GND = 0x52, высокий уровень = 0x53
 *   CS                  выбор режима: высокий уровень = I2C. Не подключать
 *   INT                 сигнал "данные готовы", здесь не используется
 *
 * AHT21 имеет тот же адрес 0x38, что и AHT20: вместе их не подключайте.
 * ENS160 нагревается и греет соседний AHT21, поэтому температура бывает
 * завышена на несколько градусов.
 *
 * ВЕРНУТЬСЯ В МЕНЮ ПРОГРАММ (пример 19): нажмите RST, а когда загорится LED1,
 *   нажмите и держите BOOT 3 секунды. На диске ECHO-DISK должен лежать файл
 *   19_program_menu.uf2 из папки uf2/.
 */
#include <Adafruit_AHTX0.h>
#include <EchoBoard.h>
#include <EchoDisplay.h>
#include <EchoI2C.h>
#include <EchoProgram.h>
#include <Wire.h>

// Регистры ENS160 (из даташита). Числа из двух байтов: младший байт первым.
static const uint8_t REGISTER_PART_ID = 0x00;  // номер чипа: 0x0160
static const uint8_t REGISTER_MODE = 0x10;     // режим работы
static const uint8_t REGISTER_TEMPERATURE_INPUT = 0x13;  // сюда пишем температуру и влажность
static const uint8_t REGISTER_STATUS = 0x20;   // статус, затем AQI, TVOC и eCO2
static const uint8_t MODE_IDLE = 0x01;     // готов, но не измеряет
static const uint8_t MODE_STANDARD = 0x02; // обычные измерения

static Adafruit_AHTX0 ahtSensor;
static bool hasAht = false;     // нашёлся ли AHT21
static uint8_t airSensorAddress = 0;  // адрес ENS160, 0 - не найден
static bool airValid = false;   // можно ли верить eCO2 и TVOC

static float temperature = 0, humidity = 0, co2 = 0, tvoc = 0; // измерения
static float shownTemperature = 0, shownHumidity = 0, shownCo2 = 0, shownTvoc = 0; // на экране
static bool shownAirValid = false;
static uint32_t lastMeasureTime = 0;

// Найти ENS160 и включить измерения
void airSensorBegin()
{
    const uint8_t addresses[] = {ENS160_ADDRESS_A, ENS160_ADDRESS_B};
    for (uint8_t candidate : addresses) // по очереди пробуем каждый адрес
    {
        uint8_t chipId[2] = {0};
        if (i2cRead(candidate, REGISTER_PART_ID, chipId, 2) && chipId[0] == 0x60 &&
            chipId[1] == 0x01)
        {
            airSensorAddress = candidate;
            i2cWrite(candidate, REGISTER_MODE, MODE_IDLE);
            delay(20);
            i2cWrite(candidate, REGISTER_MODE, MODE_STANDARD);
            delay(50);
            return;
        }
    }
}

// Сообщить ENS160 температуру и влажность: с ними он считает точнее
void airSensorCompensate()
{
    uint16_t temperatureCode = (temperature + 273.15f) * 64.0f; // такой формат требует даташит
    uint16_t humidityCode = humidity * 512.0f;
    // & 0xFF - младший байт числа, >> 8 - старший
    i2cWrite(airSensorAddress, REGISTER_TEMPERATURE_INPUT, temperatureCode & 0xFF);
    i2cWrite(airSensorAddress, REGISTER_TEMPERATURE_INPUT + 1, temperatureCode >> 8);
    i2cWrite(airSensorAddress, REGISTER_TEMPERATURE_INPUT + 2, humidityCode & 0xFF);
    i2cWrite(airSensorAddress, REGISTER_TEMPERATURE_INPUT + 3, humidityCode >> 8);
}

void measure()
{
    lastMeasureTime = millis();
    if (hasAht)
    {
        sensors_event_t humidityEvent, temperatureEvent;
        ahtSensor.getEvent(&humidityEvent, &temperatureEvent);
        temperature = temperatureEvent.temperature;
        humidity = humidityEvent.relative_humidity;
    }

    airValid = false;
    int airQualityIndex = 0, state = -1;
    uint8_t bytes[6]; // статус, AQI, TVOC (2 байта), eCO2 (2 байта)
    if (airSensorAddress != 0)
    {
        if (hasAht)
        {
            airSensorCompensate();
        }
        if (i2cRead(airSensorAddress, REGISTER_STATUS, bytes, sizeof(bytes)))
        {
            // Биты 2 и 3 статуса: 0 - всё хорошо, 1 - прогрев (3 минуты),
            // 2 - первый час работы нового датчика, 3 - данные неверны
            state = (bytes[0] >> 2) & 0x03;
            airValid = (state == 0 || state == 2);
            airQualityIndex = bytes[1] & 0x07;
            tvoc = bytes[2] | (bytes[3] << 8);
            co2 = bytes[4] | (bytes[5] << 8);
        }
    }
    Serial.printf("[15] T=%.1f C, H=%.1f %%, eCO2=%.0f ppm, TVOC=%.0f ppb, AQI=%d, state=%d\n",
                  temperature, humidity, co2, tvoc, airQualityIndex, state);
}

// Изменилось ли число больше чем на AIR_BIG_CHANGE_PERCENT процентов?
// least - самое маленькое важное изменение: скачок с 2 до 5 ppb неинтересен.
bool changedMuch(float now, float shown, float least)
{
    return fabsf(now - shown) >= max(least, shown * AIR_BIG_CHANGE_PERCENT / 100.0f);
}

bool bigChange()
{
    return airValid != shownAirValid || // датчик прогрелся
           fabsf(temperature - shownTemperature) >=
               CLIMATE_BIG_CHANGE * CLIMATE_ERROR_TEMPERATURE ||
           fabsf(humidity - shownHumidity) >= CLIMATE_BIG_CHANGE * CLIMATE_ERROR_HUMIDITY ||
           (airValid && (changedMuch(co2, shownCo2, 100) || changedMuch(tvoc, shownTvoc, 100)));
}

void showValues(bool full)
{
    display.fillScreen(GxEPD_WHITE);
    displayRow(0, hasAht, temperature, 1, "*C"); // звёздочка = значок градуса
    displayRow(1, hasAht, humidity, 1, "%");
    displayRow(2, airValid, co2, 0, "ppm");  // eCO2
    displayRow(3, airValid, tvoc, 0, "ppb"); // TVOC
    displayShow(full);
    shownTemperature = temperature;
    shownHumidity = humidity;
    shownCo2 = co2;
    shownTvoc = tvoc;
    shownAirValid = airValid;
}

void setup()
{
    // Человек просит вернуться в меню программ? Тогда дальше программа не пойдёт
    const char *returnError = programReturnIfAsked();

    boardBegin();
    displayBegin();
    displayReturnError(returnError); // если не получилось - показать почему
    i2cBegin();
    hasAht = ahtSensor.begin(&Wire, 0, AHT20_ADDRESS); // адрес у AHT20 и AHT21 одинаковый
    airSensorBegin();
    Serial.printf("[15] AHT21: %s, ENS160: %s\n", hasAht ? "ok" : "not found",
                  airSensorAddress ? "ok" : "not found");
    measure();
    showValues(true);
}

void loop()
{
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
    ScreenPlan plan = displayPlanSlow(bigChange());
    if (plan != SCREEN_WAIT)
    {
        showValues(plan == SCREEN_FULL);
    }
}
