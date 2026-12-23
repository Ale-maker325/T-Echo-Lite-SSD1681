/*
 * Пример 10. Магнитометр RM3100.
 *
 * ЧТО ДЕЛАЕТ: измеряет магнитное поле по трём осям и рисует стрелку компаса.
 *   Общение с датчиком написано вручную, без библиотеки: на этом примере
 *   удобно понять, как вообще устроена работа с датчиком I2C.
 * КАК ПРОВЕРИТЬ: поле Земли даёт Total примерно 25-65 мкТл.
 *   Поднесите магнит или железо - числа резко изменятся.
 *   Стрелка приблизительная: датчик должен лежать ровно, калибровки нет.
 * ЧТО НУЖНО: модуль RM3100 В РЕЖИМЕ I2C (вывод I2CEN соединён с 3V3):
 *   VCC -> 3V3, GND -> GND, SDA -> P1.04, SCL -> P1.02
 *   Держите датчик подальше от динамиков, магнитов и проводов питания.
 */
#include <EchoBoard.h>
#include <EchoDisplay.h>
#include <Wire.h>

// Регистры - это пронумерованные ячейки внутри датчика.
// В одни мы пишем команды, из других читаем результат.
static const uint8_t REG_POLL = 0x00;     // запустить одно измерение
static const uint8_t REG_CYCLES = 0x04;   // точность по осям X, Y, Z (6 байт)
static const uint8_t REG_RESULT = 0x24;   // результат: 3 оси по 3 байта
static const uint8_t REG_STATUS = 0x34;   // старший бит = 1, когда данные готовы
static const uint8_t REG_REVISION = 0x36; // номер версии чипа
static const uint8_t RM3100_REVISION = 0x22; // у RM3100 он всегда такой

static uint8_t address = 0; // адрес найденного датчика, 0 - не найден

// Записать несколько байтов, начиная с регистра reg
bool writeRegisters(uint8_t reg, const uint8_t *data, uint8_t length)
{
    Wire.beginTransmission(address);
    Wire.write(reg);
    Wire.write(data, length);
    return Wire.endTransmission() == 0; // 0 - датчик подтвердил приём
}

// Прочитать несколько байтов, начиная с регистра reg
bool readRegisters(uint8_t reg, uint8_t *data, uint8_t length)
{
    Wire.beginTransmission(address);
    Wire.write(reg); // сначала говорим, откуда читать
    if (Wire.endTransmission() != 0)
    {
        return false;
    }
    if (Wire.requestFrom(address, length) != length)
    {
        return false;
    }
    for (uint8_t i = 0; i < length; i++)
    {
        data[i] = Wire.read();
    }
    return true;
}

// Найти датчик: перебрать возможные адреса и проверить номер версии чипа.
// Номер важен: на тех же адресах бывают и совсем другие устройства.
bool findSensor()
{
    for (uint8_t a = RM3100_ADDRESS_FIRST; a <= RM3100_ADDRESS_LAST; a++)
    {
        address = a;
        uint8_t revision = 0;
        if (readRegisters(REG_REVISION, &revision, 1) && revision == RM3100_REVISION)
        {
            return true;
        }
    }
    address = 0;
    return false;
}

// Собрать число со знаком из трёх байтов
int32_t toSigned24(const uint8_t *b)
{
    int32_t value = ((int32_t)b[0] << 16) | ((int32_t)b[1] << 8) | b[2];
    if (value & 0x800000) // старший бит = 1: число отрицательное
    {
        value -= 0x1000000;
    }
    return value;
}

// Измерить поле по трём осям в микротеслах (мкТл)
bool measure(float &x, float &y, float &z)
{
    const uint8_t allAxes = 0x70; // биты 4, 5, 6 - измерить X, Y и Z
    if (!writeRegisters(REG_POLL, &allAxes, 1))
    {
        return false;
    }

    // Ждём готовности, но не дольше 100 мс, чтобы не зависнуть навсегда
    uint8_t status = 0;
    uint32_t start = millis();
    while (!(status & 0x80))
    {
        if (millis() - start > 100 || !readRegisters(REG_STATUS, &status, 1))
        {
            return false;
        }
    }

    uint8_t raw[9];
    if (!readRegisters(REG_RESULT, raw, sizeof(raw)))
    {
        return false;
    }

    // Сколько единиц датчика приходится на 1 мкТл. Зависит от выбранной
    // точности; для 200 циклов по документации получается около 75.
    const float gain = 0.3671f * RM3100_CYCLE_COUNT + 1.5f;
    x = toSigned24(&raw[0]) / gain;
    y = toSigned24(&raw[3]) / gain;
    z = toSigned24(&raw[6]) / gain;
    return true;
}

void showMessage(const char *text)
{
    displayTitle("RM3100");
    display.setCursor(4, 90);
    display.print(text);
    displayShow();
    Serial.printf("[10] %s\n", text);
}

void setup()
{
    boardBegin();
    displayBegin();
    Wire.setPins(PIN_I2C_SDA, PIN_I2C_SCL);
    Wire.begin();
    delay(100);

    if (!findSensor())
    {
        showMessage("Not found");
        return;
    }
    Serial.printf("[10] RM3100 at 0x%02X\n", address);

    // Точность одинаковая для трёх осей. Каждое число занимает два байта.
    const uint8_t high = RM3100_CYCLE_COUNT >> 8, low = RM3100_CYCLE_COUNT & 0xFF;
    const uint8_t cycles[6] = {high, low, high, low, high, low};
    writeRegisters(REG_CYCLES, cycles, sizeof(cycles));
}

void loop()
{
    if (address == 0)
    {
        return; // датчика нет
    }

    float x, y, z;
    if (!measure(x, y, z))
    {
        showMessage("Read error");
        delay(SENSOR_PERIOD_MS);
        return;
    }

    // Полная сила поля: теорема Пифагора для трёх осей
    float total = sqrtf(x * x + y * y + z * z);
    // Направление в градусах 0..360 от оси X датчика
    float heading = atan2f(y, x) * 180.0f / PI;
    if (heading < 0)
    {
        heading += 360.0f;
    }

    displayTitle("RM3100, uT");
    display.setCursor(4, 34);
    display.printf("X%7.1f", x);
    display.setCursor(4, 58);
    display.printf("Y%7.1f", y);
    display.setCursor(4, 82);
    display.printf("Z%7.1f", z);
    display.setCursor(4, 120);
    display.printf("Total");
    display.setCursor(4, 142);
    display.printf("%.1f", total);

    // Компас: круг и линия от центра в сторону направления
    const int cx = 145, cy = 135, radius = 48;
    display.drawCircle(cx, cy, radius, GxEPD_BLACK);
    display.fillCircle(cx, cy, 4, GxEPD_BLACK);
    float angle = heading * PI / 180.0f;
    display.drawLine(cx, cy, cx + (int)(radius * sinf(angle)), cy - (int)(radius * cosf(angle)),
                     GxEPD_BLACK);
    display.setCursor(4, 176);
    display.printf("%.0f deg", heading);
    displayShow();

    Serial.printf("[10] X=%.2f Y=%.2f Z=%.2f total=%.2f uT, heading=%.0f\n", x, y, z, total,
                  heading);
    delay(SENSOR_PERIOD_MS);
}
