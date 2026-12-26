/*
 * Пример 11. Датчик движения ICM20948: наклон и компас.
 *
 * ЧТО ДЕЛАЕТ: показывает курс (куда смотрит плата) и наклон Pitch и Roll.
 *   Внутри ICM20948 три датчика:
 *     акселерометр - ускорение и сила тяжести, g (в покое всего около 1 g);
 *     гироскоп     - скорость поворота, градусы в секунду (в покое около 0);
 *     магнитометр  - магнитное поле, мкТл (поле Земли примерно 25-65).
 * КНОПКА BOOT: нажать - компас или все 9 чисел; держать - калибровка компаса.
 * КАК ПРОВЕРИТЬ: положите плату ровно - Pitch и Roll около 0. Наклоните -
 *   числа изменятся. Если Roll около 180, датчик стоит вверх ногами:
 *   поставьте MOTION_UPSIDE_DOWN 1 в board_config.h.
 * КАЛИБРОВКА (без неё компас врёт): держите BOOT до надписи Calibration
 *   и 30 секунд крутите плату во все стороны, подальше от железа.
 *
 * ВЫВОДЫ МОДУЛЯ. Для работы нужны только первые четыре.
 *   Вывод | Куда подключить | Зачем нужен
 *   ------|-----------------|--------------------------------------------------
 *   VCC   | 3V3             | питание модуля
 *   GND   | GND             | общий провод (минус)
 *   SCLK  | P1.02 (SCL)     | такт: по нему датчик понимает, когда читать данные
 *   SDI   | P1.04 (SDA)     | данные. В режиме I2C идут в обе стороны
 *   NCS   | не подключать   | выбор режима: высокий уровень = I2C, низкий = SPI
 *   SDO   | не подключать   | в режиме I2C это AD0, младший бит адреса:
 *         |                 | GND = 0x68, высокий уровень = 0x69
 *   INT   | не подключать   | сигнал "есть новые данные" или "плату тронули".
 *         |                 | Может будить процессор; здесь не используется
 *   FSY   | не подключать   | FSYNC, вход синхронизации, например с камерой.
 *         |                 | Даташит советует соединить с GND, если не нужен
 *   ACL   | не подключать   | такт отдельной шины I2C, к которой ICM20948 может
 *         |                 | сам подключать другие датчики
 *   ADA   | не подключать   | данные этой же отдельной шины
 *
 * ВНИМАНИЕ! Сигналы самой микросхемы рассчитаны на 1.8 В. Модуль должен иметь
 *   стабилизатор и преобразователь уровней, иначе 3.3 В могут его повредить.
 *   Если сканер (пример 05) не видит датчик, возможно, на модуле нет
 *   подтяжек у NCS и SDO. Как их подключить, смотрите в описании модуля.
 *
 * ВЕРНУТЬСЯ В МЕНЮ ПРОГРАММ (пример 19): нажмите RST, а когда загорится LED1,
 *   нажмите и держите BOOT 3 секунды. На диске ECHO-DISK должен лежать файл
 *   19_program_menu.uf2 из папки uf2/.
 */
#include <EchoBoard.h>
#include <EchoCompass.h>
#include <EchoDisplay.h>
#include <EchoI2C.h>
#include <EchoProgram.h>

// Регистры ICM20948 (из даташита)
static const uint8_t REGISTER_WHO_AM_I = 0x00;  // "кто я": всегда 0xEA
static const uint8_t REGISTER_POWER = 0x06;     // питание и сброс
static const uint8_t REGISTER_INT_CONFIG = 0x0F; // среди прочего - доступ к магнитометру
static const uint8_t REGISTER_DATA = 0x2D;      // 12 байт: ускорение X Y Z, поворот X Y Z
static const uint8_t REGISTER_BANK = 0x7F;      // регистров много, они разбиты на 4 банка
static const uint8_t ICM20948_ID = 0xEA;

// Магнитометр AK09916 - отдельный чип внутри ICM20948, со своим адресом
static const uint8_t MAGNETOMETER_ADDRESS = 0x0C;
static const uint8_t MAGNETOMETER_REGISTER_ID = 0x01;     // всегда 0x09
static const uint8_t MAGNETOMETER_REGISTER_STATUS = 0x10; // бит 0 = 1, когда данные готовы
static const uint8_t MAGNETOMETER_REGISTER_MODE = 0x31;   // режим работы
static const uint8_t MAGNETOMETER_ID = 0x09;

// Сколько единиц датчика приходится на 1 g и на 1 градус в секунду
static const float ACCELERATION_SCALE = 16384.0f; // диапазон +-2 g
static const float ROTATION_SCALE = 131.0f;  // диапазон +-250 градусов в секунду
static const float FIELD_SCALE = 0.15f;    // мкТл в одной единице

static uint8_t address = 0;     // адрес датчика, 0 - не найден
static bool hasMagnetometer = false;     // отвечает ли магнитометр
static Vector3 acceleration, rotation, field;  // последние показания
static Vector3 offset = ICM20948_OFFSET; // лишнее поле, найденное калибровкой
static bool details = false;    // false - компас, true - все числа
static float shownPitch = 0, shownRoll = 0, shownHeading = 0; // что на экране
static uint32_t lastMeasureTime = 0;

// Найти датчик и включить его
bool sensorBegin()
{
    const uint8_t addresses[] = {MOTION_ADDRESS_A, MOTION_ADDRESS_B};
    for (uint8_t candidate : addresses) // по очереди пробуем каждый адрес
    {
        i2cWrite(candidate, REGISTER_BANK, 0x00); // регистр "кто я" лежит в банке 0
        if (i2cReadByte(candidate, REGISTER_WHO_AM_I) == ICM20948_ID)
        {
            address = candidate;
        }
    }
    if (address == 0)
    {
        return false;
    }

    i2cWrite(address, REGISTER_POWER, 0x80); // сброс: все настройки - заводские
    delay(100);
    i2cWrite(address, REGISTER_POWER, 0x01); // после сброса датчик спит - будим
    delay(50);

    // Открыть прямой доступ к магнитометру: он появится на шине I2C
    i2cWrite(address, REGISTER_INT_CONFIG, 0x02);
    delay(10);
    hasMagnetometer =
        (i2cReadByte(MAGNETOMETER_ADDRESS, MAGNETOMETER_REGISTER_ID) == MAGNETOMETER_ID);
    if (hasMagnetometer)
    {
        i2cWrite(MAGNETOMETER_ADDRESS, MAGNETOMETER_REGISTER_MODE,
                 0x08); // измерять 100 раз в секунду
        delay(20);
    }
    return true;
}

// Прочитать магнитометр в raw (без поправки калибровки)
bool readMagnetometer(Vector3 &raw)
{
    // 9 байт подряд: статус, X, Y, Z (младший байт первым), запасной, статус 2.
    // Последний байт читать обязательно: так чип узнаёт, что мы закончили.
    uint8_t bytes[9];
    if (!hasMagnetometer ||
        !i2cRead(MAGNETOMETER_ADDRESS, MAGNETOMETER_REGISTER_STATUS, bytes, sizeof(bytes)))
    {
        return false;
    }
    bool ready = bytes[0] & 0x01;
    bool overflow = bytes[8] & 0x08; // рядом слишком сильный магнит
    if (!ready || overflow)
    {
        return false;
    }
    // Оси Y и Z магнитометра смотрят в обратную сторону - меняем знак,
    // чтобы у всех трёх датчиков оси совпадали
    raw.x = toSigned16(bytes[2], bytes[1]) * FIELD_SCALE;
    raw.y = -toSigned16(bytes[4], bytes[3]) * FIELD_SCALE;
    raw.z = -toSigned16(bytes[6], bytes[5]) * FIELD_SCALE;
    if (MOTION_UPSIDE_DOWN)
    {
        raw.y = -raw.y;
        raw.z = -raw.z;
    }
    return true;
}

// Прочитать все датчики
bool measure()
{
    uint8_t bytes[12];
    if (!i2cRead(address, REGISTER_DATA, bytes, sizeof(bytes)))
    {
        return false;
    }
    acceleration = {toSigned16(bytes[0], bytes[1]) / ACCELERATION_SCALE,
                    toSigned16(bytes[2], bytes[3]) / ACCELERATION_SCALE,
                    toSigned16(bytes[4], bytes[5]) / ACCELERATION_SCALE};
    rotation = {toSigned16(bytes[6], bytes[7]) / ROTATION_SCALE,
                toSigned16(bytes[8], bytes[9]) / ROTATION_SCALE,
                toSigned16(bytes[10], bytes[11]) / ROTATION_SCALE};
    if (MOTION_UPSIDE_DOWN) // модуль перевёрнут: оси Y и Z смотрят наоборот
    {
        acceleration = {acceleration.x, -acceleration.y, -acceleration.z};
        rotation = {rotation.x, -rotation.y, -rotation.z};
    }

    Vector3 raw;
    if (readMagnetometer(raw)) // если новых данных нет, останутся прежние
    {
        field = {raw.x - offset.x, raw.y - offset.y, raw.z - offset.z};
    }
    return true;
}

void showMessage(const char *line1, const char *line2 = "")
{
    displayTitle("ICM20948");
    display.setCursor(4, 80);
    display.print(line1);
    display.setCursor(4, 110);
    display.print(line2);
    displayShow();
    Serial.printf("[11] %s %s\n", line1, line2);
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
        if (readMagnetometer(raw))
        {
            calibration.add(raw);
        }
        delay(20);
    }
    if (calibration.finish(offset))
    {
        // Эту строку можно скопировать в include/board_config.h
        Serial.printf("[11] #define ICM20948_OFFSET {%.1f, %.1f, %.1f}\n", offset.x, offset.y,
                      offset.z);
        showMessage("Done!");
    }
    else
    {
        showMessage("Rotate more", "Try again");
    }
}

// Одна строка таблицы: имя оси и три числа
void drawNumbers(int y, const char *name, const Vector3 &vector, int decimals)
{
    display.setCursor(4, y);
    display.print(name);
    display.setCursor(4, y + 20);
    display.printf("%5.*f%5.*f%5.*f", decimals, vector.x, decimals, vector.y, decimals, vector.z);
}

void draw(float pitch, float roll, float heading)
{
    if (details)
    {
        displayTitle("ICM20948  X Y Z");
        drawNumbers(36, "Accel, g", acceleration, 1);
        drawNumbers(92, "Gyro, deg/s", rotation, 0);
        drawNumbers(148, "Mag, uT", field, 0);
        return;
    }
    display.fillScreen(GxEPD_WHITE);
    if (hasMagnetometer)
    {
        displayCompass(100, 82, 64, heading);
    }
    displayAngle(50, "Pitch", pitch);
    displayAngle(150, "Roll", roll);
}

void setup()
{
    // Человек просит вернуться в меню программ? Тогда дальше программа не пойдёт
    const char *returnError = programReturnIfAsked();

    boardBegin();
    displayBegin();
    displayReturnError(returnError); // если не получилось - показать почему
    i2cBegin();
    if (!sensorBegin())
    {
        showMessage("Not found");
        return;
    }
    Serial.printf("[11] ICM20948 at 0x%02X, magnetometer: %s\n", address,
                  hasMagnetometer ? "ok" : "not found");
}

void loop()
{
    static bool redraw = true; // true - перерисовать, не дожидаясь движения
    if (address == 0)
    {
        return; // датчика нет
    }

    ButtonEvent event = buttonRead();
    if (event == BUTTON_LONG && hasMagnetometer)
    {
        calibrate();
        redraw = true;
    }
    else if (event == BUTTON_CLICK)
    {
        details = !details; // ! означает "наоборот": компас <-> числа
        redraw = true;
    }

    if (millis() - lastMeasureTime < MOTION_MEASURE_MS)
    {
        return; // измерять ещё рано
    }
    lastMeasureTime = millis();
    if (!measure())
    {
        Serial.println("[11] read error");
        return;
    }

    float pitch = pitchDegrees(acceleration);
    float roll = rollDegrees(acceleration);
    // Акселерометр знает, где верх, поэтому компас работает и при наклоне
    float heading = hasMagnetometer ? headingDegrees(field, acceleration) : 0;
    Serial.printf("[11] acc %.2f %.2f %.2f g | gyro %.1f %.1f %.1f dps | mag %.1f %.1f %.1f uT"
                  " | pitch %.0f roll %.0f heading %.0f\n",
                  acceleration.x, acceleration.y, acceleration.z, rotation.x, rotation.y,
                  rotation.z, field.x, field.y, field.z, pitch, roll, heading);

    bool moved = angleDifference(pitch, shownPitch) >= MOTION_STEP_DEG ||
                 angleDifference(roll, shownRoll) >= MOTION_STEP_DEG ||
                 angleDifference(heading, shownHeading) >= MOTION_STEP_DEG;
    ScreenPlan plan = displayPlanMotion(redraw || moved);
    if (plan != SCREEN_WAIT)
    {
        draw(pitch, roll, heading);
        displayShow(plan == SCREEN_FULL);
        shownPitch = pitch;
        shownRoll = roll;
        shownHeading = heading;
        redraw = false;
    }
}
