/*
 * Пример 13. Климат и воздух: датчик BME680.
 *
 * ЧТО ДЕЛАЕТ: показывает сверху вниз температуру, влажность, давление
 *   и сопротивление датчика газа в килоомах (kOhm).
 * КАК ПОНИМАТЬ kOhm: это не проценты загрязнения. Внутри маленькая нагретая
 *   пластинка. Чем больше в воздухе паров (спирт, краска, еда), тем её
 *   сопротивление НИЖЕ. Важно не само число, а как оно меняется.
 *   Готовый индекс качества воздуха считает закрытая библиотека Bosch BSEC,
 *   в этом примере её нет.
 * КАК ПРОВЕРИТЬ: поднесите ватку со спиртом - kOhm резко упадёт.
 *   Первые минуты датчик прогревается, а новому нужно несколько часов.
 * КНОПКА BOOT: измерить и обновить экран прямо сейчас.
 *
 * ВЫВОДЫ МОДУЛЯ. Нужны только первые четыре.
 *   VCC -> 3V3          питание
 *   GND -> GND          общий провод (минус)
 *   SCL -> P1.02        такт шины I2C
 *   SDA -> P1.04        данные шины I2C
 *   SDO                 адрес: GND = 0x76, 3V3 = 0x77. Пример пробует оба
 *   CS                  выбор режима: высокий уровень = I2C. Не подключать
 *
 * У BMP280 такие же адреса. Если он тоже подключён, адреса должны отличаться.
 *
 * ВЕРНУТЬСЯ В МЕНЮ ПРОГРАММ (пример 19): нажмите RST, а когда загорится LED1,
 *   нажмите и держите BOOT 3 секунды. На диске ECHO-DISK должен лежать файл
 *   19_program_menu.uf2 из папки uf2/.
 */
#include <Adafruit_BME680.h>
#include <EchoBoard.h>
#include <EchoDisplay.h>
#include <EchoI2C.h>
#include <EchoProgram.h>
#include <Wire.h>

static Adafruit_BME680 bmeSensor(&Wire);
static bool found = false; // нашёлся ли датчик
static bool valid = false; // удалось ли последнее измерение
static float temperature = 0, humidity = 0, pressure = 0, gas = 0; // измерения
static float shownTemperature = 0, shownHumidity = 0, shownPressure = 0,
             shownGas = 0; // что сейчас на экране
static uint32_t lastMeasureTime = 0;

void measure()
{
    lastMeasureTime = millis();
    valid = found && bmeSensor.performReading(); // измерение занимает около 0.2 секунды
    if (!valid)
    {
        Serial.println("[13] no data");
        return;
    }
    temperature = bmeSensor.temperature;
    humidity = bmeSensor.humidity;
    pressure = bmeSensor.pressure / 100.0f;  // паскали -> гектопаскали
    gas = bmeSensor.gas_resistance / 1000.0f; // омы -> килоомы
    Serial.printf("[13] T=%.1f C, H=%.1f %%, P=%.1f hPa, gas=%.1f kOhm\n", temperature, humidity,
                  pressure, gas);
}

// Показания резко изменились по сравнению с экраном?
bool bigChange()
{
    return fabsf(temperature - shownTemperature) >=
               CLIMATE_BIG_CHANGE * CLIMATE_ERROR_TEMPERATURE ||
           fabsf(humidity - shownHumidity) >= CLIMATE_BIG_CHANGE * CLIMATE_ERROR_HUMIDITY ||
           fabsf(pressure - shownPressure) >= CLIMATE_BIG_CHANGE * CLIMATE_ERROR_PRESSURE ||
           fabsf(gas - shownGas) >= shownGas * AIR_BIG_CHANGE_PERCENT / 100.0f;
}

void showValues(bool full)
{
    display.fillScreen(GxEPD_WHITE);
    displayRow(0, valid, temperature, 1, "*C"); // звёздочка = значок градуса
    displayRow(1, valid, humidity, 1, "%");
    displayRow(2, valid, pressure, 1, "hPa");
    displayRow(3, valid, gas, 0, "kOhm");
    displayShow(full);
    shownTemperature = temperature;
    shownHumidity = humidity;
    shownPressure = pressure;
    shownGas = gas;
}

void setup()
{
    // Человек просит вернуться в меню программ? Тогда дальше программа не пойдёт
    const char *returnError = programReturnIfAsked();

    boardBegin();
    displayBegin();
    displayReturnError(returnError); // если не получилось - показать почему
    i2cBegin();

    // || означает "или": второй адрес пробуем, только если первый не ответил
    found = bmeSensor.begin(BME680_ADDRESS_A) || bmeSensor.begin(BME680_ADDRESS_B);
    Serial.printf("[13] BME680: %s\n", found ? "ok" : "not found");
    if (found)
    {
        // Чем больше повторов (OS = oversampling), тем точнее и медленнее
        bmeSensor.setTemperatureOversampling(BME680_OS_8X);
        bmeSensor.setHumidityOversampling(BME680_OS_2X);
        bmeSensor.setPressureOversampling(BME680_OS_4X);
        bmeSensor.setIIRFilterSize(BME680_FILTER_SIZE_3); // сгладить скачки давления
        bmeSensor.setGasHeater(320, 150); // греть пластинку до 320 градусов 150 мс
    }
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
    if (!found || millis() - lastMeasureTime < SLOW_MEASURE_MS)
    {
        return; // датчика нет или измерять ещё рано
    }
    measure();
    ScreenPlan plan = displayPlanSlow(bigChange());
    if (plan != SCREEN_WAIT)
    {
        showValues(plan == SCREEN_FULL);
    }
}
