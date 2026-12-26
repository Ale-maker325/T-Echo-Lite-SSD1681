/*
 * Пример 10. Компас на магнитометре RM3100.
 *
 * ЧТО ДЕЛАЕТ: показывает компас, а по нажатию BOOT - поле по трём осям.
 *   Общение с датчиком написано вручную, без библиотеки: на этом примере
 *   удобно понять, как вообще устроена работа с датчиком I2C.
 * КАК ПРОВЕРИТЬ: медленно поворачивайте плату, держа датчик ровно.
 *   Поле Земли даёт Total примерно 25-65 мкТл.
 * КАЛИБРОВКА (без неё компас врёт): держите BOOT, пока не появится надпись
 *   Calibration, и 30 секунд крутите плату во все стороны.
 * ЧТО НУЖНО: модуль RM3100 В РЕЖИМЕ I2C (вывод I2CEN соединён с 3V3):
 *   VCC -> 3V3, GND -> GND, SDA -> P1.04, SCL -> P1.02
 *   Держите датчик подальше от динамиков, магнитов и проводов питания.
 *
 * ВЕРНУТЬСЯ В МЕНЮ ПРОГРАММ (пример 19): нажмите RST, а когда загорится LED1,
 *   нажмите и держите BOOT 3 секунды. На диске ECHO-DISK должен лежать файл
 *   19_program_menu.uf2 из папки uf2/.
 */
#include <EchoBoard.h>
#include <EchoCompass.h>
#include <EchoDisplay.h>
#include <EchoProgram.h>
#include <Wire.h>

// Регистры - это пронумерованные ячейки внутри датчика.
// В одни мы пишем команды, из других читаем результат.
static const uint8_t REGISTER_POLL = 0x00;     // запустить одно измерение
static const uint8_t REGISTER_CYCLES = 0x04;   // точность по осям X, Y, Z (6 байт)
static const uint8_t REGISTER_RESULT = 0x24;   // результат: 3 оси по 3 байта
static const uint8_t REGISTER_STATUS = 0x34;   // старший бит = 1, когда данные готовы
static const uint8_t REGISTER_REVISION = 0x36; // номер версии чипа
static const uint8_t RM3100_REVISION = 0x22; // у RM3100 он всегда такой

static uint8_t address = 0; // адрес найденного датчика, 0 - не найден

// Записать несколько байтов, начиная с регистра registerAddress
bool writeRegisters(uint8_t registerAddress, const uint8_t *data, uint8_t length)
{
    Wire.beginTransmission(address);
    Wire.write(registerAddress);
    Wire.write(data, length);
    return Wire.endTransmission() == 0; // 0 - датчик подтвердил приём
}

// Прочитать несколько байтов, начиная с регистра registerAddress
bool readRegisters(uint8_t registerAddress, uint8_t *data, uint8_t length)
{
    Wire.beginTransmission(address);
    Wire.write(registerAddress); // сначала говорим, откуда читать
    if (Wire.endTransmission() != 0)
    {
        return false;
    }
    if (Wire.requestFrom(address, length) != length)
    {
        return false;
    }
    for (uint8_t index = 0; index < length; index++)
    {
        data[index] = Wire.read();
    }
    return true;
}

// Найти датчик: перебрать возможные адреса и проверить номер версии чипа.
// Номер важен: на тех же адресах бывают и совсем другие устройства.
bool findSensor()
{
    for (uint8_t candidate = RM3100_ADDRESS_FIRST; candidate <= RM3100_ADDRESS_LAST; candidate++)
    {
        address = candidate;
        uint8_t revision = 0;
        if (readRegisters(REGISTER_REVISION, &revision, 1) && revision == RM3100_REVISION)
        {
            return true;
        }
    }
    address = 0;
    return false;
}

// Собрать число со знаком из трёх байтов
int32_t toSigned24(const uint8_t *bytes)
{
    int32_t value = ((int32_t)bytes[0] << 16) | ((int32_t)bytes[1] << 8) | bytes[2];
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
    if (!writeRegisters(REGISTER_POLL, &allAxes, 1))
    {
        return false;
    }

    // Ждём готовности, но не дольше 100 мс, чтобы не зависнуть навсегда
    uint8_t status = 0;
    uint32_t start = millis();
    while (!(status & 0x80))
    {
        if (millis() - start > 100 || !readRegisters(REGISTER_STATUS, &status, 1))
        {
            return false;
        }
    }

    uint8_t raw[9];
    if (!readRegisters(REGISTER_RESULT, raw, sizeof(raw)))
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

static Vector3 offset = RM3100_OFFSET; // лишнее поле, найденное калибровкой
static bool details = false;           // false - компас, true - числа по осям
static float shownHeading = 0;         // курс, который сейчас на экране
static uint32_t lastMeasureTime = 0;

void showMessage(const char *line1, const char *line2 = "")
{
    displayTitle("RM3100");
    display.setCursor(4, 80);
    display.print(line1);
    display.setCursor(4, 110);
    display.print(line2);
    displayShow();
    Serial.printf("[10] %s %s\n", line1, line2);
}

// Калибровка: 30 секунд собираем показания, пока плату крутят во все стороны
void calibrate()
{
    showMessage("Calibration", "Rotate 30 s");
    CompassCalibration calibration;
    calibration.start();
    uint32_t start = millis();
    while (millis() - start < COMPASS_CALIBRATION_MS)
    {
        Vector3 raw;
        if (measure(raw.x, raw.y, raw.z))
        {
            calibration.add(raw);
        }
        delay(20);
    }
    if (calibration.finish(offset))
    {
        // Эту строку можно скопировать в include/board_config.h
        Serial.printf("[10] #define RM3100_OFFSET {%.1f, %.1f, %.1f}\n", offset.x, offset.y,
                      offset.z);
        showMessage("Done!");
    }
    else
    {
        showMessage("Rotate more", "Try again");
    }
}

// Нарисовать компас или таблицу чисел
void draw(const Vector3 &field, float heading)
{
    if (!details)
    {
        display.fillScreen(GxEPD_WHITE);
        displayCompass(100, 108, 88, heading);
        return;
    }
    displayTitle("RM3100, uT");
    display.setCursor(4, 40);
    display.printf("X     %8.1f", field.x);
    display.setCursor(4, 70);
    display.printf("Y     %8.1f", field.y);
    display.setCursor(4, 100);
    display.printf("Z     %8.1f", field.z);
    display.setCursor(4, 140);
    display.printf("Total %8.1f", vectorLength(field));
}

void setup()
{
    // Человек просит вернуться в меню программ? Тогда дальше программа не пойдёт
    const char *returnError = programReturnIfAsked();

    boardBegin();
    displayBegin();
    displayReturnError(returnError); // если не получилось - показать почему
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
    writeRegisters(REGISTER_CYCLES, cycles, sizeof(cycles));
}

void loop()
{
    static bool redraw = true; // true - перерисовать, не дожидаясь поворота
    if (address == 0)
    {
        return; // датчика нет
    }

    ButtonEvent event = buttonRead();
    if (event == BUTTON_LONG)
    {
        calibrate();
        redraw = true;
    }
    else if (event != BUTTON_NONE)
    {
        details = !details; // ! означает "наоборот": компас <-> числа
        redraw = true;
    }

    if (millis() - lastMeasureTime < MOTION_MEASURE_MS)
    {
        return; // измерять ещё рано
    }
    lastMeasureTime = millis();

    Vector3 field;
    if (!measure(field.x, field.y, field.z))
    {
        Serial.println("[10] read error");
        return;
    }
    field = {field.x - offset.x, field.y - offset.y, field.z - offset.z};
    // Акселерометра у RM3100 нет, поэтому считаем, что датчик лежит ровно
    float heading = headingDegrees(field, {0, 0, 1});
    Serial.printf("[10] X=%.1f Y=%.1f Z=%.1f total=%.1f uT, heading=%.0f\n", field.x, field.y,
                  field.z, vectorLength(field), heading);

    ScreenPlan plan =
        displayPlanMotion(redraw || angleDifference(heading, shownHeading) >= MOTION_STEP_DEG);
    if (plan != SCREEN_WAIT)
    {
        draw(field, heading);
        displayShow(plan == SCREEN_FULL);
        shownHeading = heading;
        redraw = false;
    }
}
