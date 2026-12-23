/*
 * Пример 08. Температура, влажность и давление.
 *
 * ЧТО ДЕЛАЕТ: показывает данные датчиков AHT20 и BMP280.
 *   Подходит и двойной модуль AHT20+BMP280, и отдельный BMP280:
 *   чего нет, то на экране обозначено прочерком.
 * КАК ПРОВЕРИТЬ: подышите на датчик - влажность и температура вырастут.
 * ЧТО НУЖНО: модуль НА 3.3 В (см. docs/PINOUT.md):
 *   VCC -> 3V3, GND -> GND, SDA -> P1.04, SCL -> P1.02
 *   Если датчик не найден, запустите пример 05: он покажет адреса на шине.
 */
#include <Adafruit_AHTX0.h>
#include <Adafruit_BMP280.h>
#include <EchoBoard.h>
#include <EchoDisplay.h>
#include <Wire.h>

static Adafruit_AHTX0 aht;
static Adafruit_BMP280 bmp;
static bool hasAht = false; // нашёлся ли AHT20
static bool hasBmp = false; // нашёлся ли BMP280

// Напечатать строку "Имя  значение". Если датчика нет, вместо числа - прочерк.
void drawValue(int y, const char *name, bool available, float value, const char *unit)
{
    display.setCursor(4, y);
    display.print(name);
    display.setCursor(64, y);
    if (available)
    {
        display.printf("%.1f %s", value, unit);
    }
    else
    {
        display.print("--");
    }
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
}

void loop()
{
    float temperature = 0, humidity = 0, pressure = 0, bmpTemperature = 0;

    if (hasAht)
    {
        sensors_event_t humidityEvent, temperatureEvent;
        aht.getEvent(&humidityEvent, &temperatureEvent);
        temperature = temperatureEvent.temperature;
        humidity = humidityEvent.relative_humidity;
    }
    if (hasBmp)
    {
        bmpTemperature = bmp.readTemperature();
        pressure = bmp.readPressure() / 100.0f; // паскали -> гектопаскали
        if (!hasAht)
        {
            temperature = bmpTemperature; // AHT20 нет - берём температуру отсюда
        }
    }

    displayTitle("Climate");
    drawValue(40, "Temp", hasAht || hasBmp, temperature, "C");
    drawValue(75, "Hum", hasAht, humidity, "%");
    drawValue(110, "Pres", hasBmp, pressure, "hPa");
    // 1 гПа = 0.750062 мм ртутного столба
    drawValue(145, "", hasBmp, pressure * 0.750062f, "mmHg");
    displayShow();

    Serial.printf("[08] T=%.1f C, H=%.1f %%, P=%.1f hPa, T(BMP280)=%.1f C\n", temperature,
                  humidity, pressure, bmpTemperature);
    delay(SENSOR_PERIOD_MS);
}
