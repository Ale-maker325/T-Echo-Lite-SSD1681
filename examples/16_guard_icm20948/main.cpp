/*
 * Пример 16. Охрана вещей: датчик ICM20948 замечает, что коробку трогают.
 *
 * ЧТО ДЕЛАЕТ: запоминает своё положение и магнитное поле вокруг,
 *   а потом сторожит. Если что-то изменилось, пишет на экране MOVE.
 * КАК ПОЛЬЗОВАТЬСЯ:
 *   1. Положите плату в коробку, поставьте коробку на место, включите плату.
 *   2. Отойдите. Калибровка идёт 1 минуту, на экране видно, сколько осталось.
 *      Первые 15 секунд не учитываются: это время, чтобы отойти.
 *      Время калибровки меняется ниже: CALIBRATION_SECONDS.
 *      Если потом коробку сдвинут, калибровка начнётся сначала.
 *   3. Появилось ARMED - охрана включена. С этой секунды программа
 *      больше НЕ подстраивается: сравнивает только с тем, что запомнила.
 *   4. Появилось MOVE - была тревога. Надпись остаётся, даже если всё стихло.
 * КНОПКА BOOT, когда на экране MOVE:
 *   нажать - снова охранять, база прежняя (коробку нельзя было переставлять);
 *   держать - новая калибровка.
 *
 * ЧТО ЗАМЕТИТ ДАТЧИК
 *   подъём          - акселерометр чувствует движение дольше полсекунды;
 *   поворот         - гироскоп чувствует вращение;
 *   наклон          - коробка целую секунду стоит не так, как стояла;
 *   железо и магнит - магнитометр видит, что поле вокруг изменилось.
 * НА ЧТО НЕ РЕАГИРУЕТ СПЕЦИАЛЬНО: удары и вибрация. Их даёт работающий рядом
 *   двигатель, шаги или стук по столу. Поэтому очень плавно сдвинутую вбок
 *   коробку датчик может и не заметить: наклона нет, а рывок слишком слабый.
 * ЧЕГО НЕ ЗАМЕТИТ: руку и просто подошедшего человека. Тело почти не меняет
 *   магнитное поле. Алюминий, медь и многие нержавеющие стали тоже: проверьте
 *   предмет магнитом - если не липнет, датчик его почти не увидит.
 *   Поле предмета слабеет очень быстро: вдвое дальше - примерно в 8 раз слабее.
 * ЛОЖНЫЕ ТРЕВОГИ бывают от машины вплотную (в ней много железа) и от сильной качки.
 *   Чувствительность настраивается в board_config.h, строки GUARD_...
 *   USB-кабель тоже меняет поле. Отключили его - сделайте калибровку заново.
 *
 * ПОДКЛЮЧЕНИЕ как в примере 11: VCC -> 3V3, GND -> GND, SCLK -> P1.02,
 *   SDI -> P1.04. Там же описаны все выводы модуля.
 *   Калибровка компаса из примера 11 здесь не нужна, положение датчика любое.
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

// СКОЛЬКО ДЛИТСЯ КАЛИБРОВКА, секунд. Минуты достаточно. Больше ставьте там, где
// поле неспокойно: программа лучше узнает, какие колебания здесь обычны.
#define CALIBRATION_SECONDS 60

static const uint32_t CALIBRATION_MS = CALIBRATION_SECONDS * 1000UL;
static_assert(CALIBRATION_MS >= GUARD_LEAVE_MS + 20000,
              "CALIBRATION_SECONDS is too short, see GUARD_LEAVE_MS in board_config.h");

// Регистры ICM20948 и магнитометра внутри него (подробнее - в примере 11)
static const uint8_t REGISTER_WHO_AM_I = 0x00;   // "кто я": всегда 0xEA
static const uint8_t REGISTER_POWER = 0x06;      // питание и сброс
static const uint8_t REGISTER_INT_CONFIG = 0x0F; // среди прочего - доступ к магнитометру
static const uint8_t REGISTER_DATA = 0x2D;       // 12 байт: ускорение X Y Z, поворот X Y Z
static const uint8_t REGISTER_BANK = 0x7F;       // выбор банка регистров
static const uint8_t ICM20948_ID = 0xEA;
// Эти два регистра лежат в банке 2
static const uint8_t REGISTER_ROTATION_CONFIG = 0x01;     // настройка гироскопа
static const uint8_t REGISTER_ACCELERATION_CONFIG = 0x14; // настройка акселерометра
// Включить встроенный фильтр: он пропускает медленные движения (до 6 колебаний
// в секунду) и гасит быструю дрожь. Двигатель дрожит чаще, 20-30 раз в секунду.
static const uint8_t VIBRATION_FILTER = 0x31;
static const uint8_t MAGNETOMETER_ADDRESS = 0x0C;    // магнитометр - отдельный чип
static const uint8_t MAGNETOMETER_REGISTER_ID = 0x01;     // всегда 0x09
static const uint8_t MAGNETOMETER_REGISTER_STATUS = 0x10; // бит 0 = 1, когда данные готовы
static const uint8_t MAGNETOMETER_REGISTER_MODE = 0x31;   // режим работы
static const uint8_t MAGNETOMETER_ID = 0x09;

// Сколько единиц датчика приходится на 1 g и на 1 градус в секунду
static const float ACCELERATION_SCALE = 16384.0f;
static const float ROTATION_SCALE = 131.0f;
static const float FIELD_SCALE = 0.15f; // мкТл в одной единице

// Чем программа занята сейчас
enum GuardState
{
    STATE_NO_SENSOR,   // датчик не найден
    STATE_CALIBRATION, // запоминаем, что вокруг
    STATE_ARMED,       // охраняем
    STATE_ALARM        // была тревога
};
static GuardState state = STATE_NO_SENSOR;
static uint32_t stateTime = 0; // когда началось это состояние (мс от запуска)

static uint8_t address = 0; // адрес датчика
static bool hasMagnetometer = false; // отвечает ли магнитометр

// Показания всех трёх датчиков: ускорение, скорость поворота, магнитное поле
struct Reading
{
    Vector3 acceleration, rotation, field;
};
static Reading base; // БАЗА: то, что запомнили. С ней сравниваем всё остальное.

// ---------------------------------------------------------------------------
//  Маленькие помощники для троек чисел X, Y, Z
// ---------------------------------------------------------------------------

// Прибавить v к сумме sum
void addTo(Vector3 &sum, const Vector3 &vector)
{
    sum = {sum.x + vector.x, sum.y + vector.y, sum.z + vector.z};
}

// Поделить сумму на количество - получится среднее
Vector3 divide(const Vector3 &sum, uint32_t count)
{
    return {sum.x / count, sum.y / count, sum.z / count};
}

// Насколько a отличается от b, в любую сторону
float distance(const Vector3 &first, const Vector3 &second)
{
    return vectorLength({first.x - second.x, first.y - second.y, first.z - second.z});
}

// Угол между двумя направлениями в градусах
float angleBetween(const Vector3 &first, const Vector3 &second)
{
    float lengths = vectorLength(first) * vectorLength(second);
    if (lengths == 0)
    {
        return 180; // таких показаний у исправного датчика не бывает
    }
    float cosine = (first.x * second.x + first.y * second.y + first.z * second.z) / lengths;
    return acosf(constrain(cosine, -1.0f, 1.0f)) * 180.0f / PI;
}

// ---------------------------------------------------------------------------
//  Среднее из многих показаний
// ---------------------------------------------------------------------------
// Одно показание "дрожит", даже когда датчик лежит неподвижно: магнитное поле
// прыгает примерно на 1-2 мкТл. Если усреднить много показаний, дрожание почти
// пропадает и становятся видны очень слабые изменения.
class Average
{
public:
    void clear() { *this = Average(); }

    void add(const Reading &reading, bool fieldReady)
    {
        addTo(_sum.acceleration, reading.acceleration);
        addTo(_sum.rotation, reading.rotation);
        count++;
        if (fieldReady)
        {
            addTo(_sum.field, reading.field);
            fieldCount++;
        }
    }

    // Вызывать, только если count больше нуля
    Reading result() const
    {
        Reading reading = {
            divide(_sum.acceleration, count), divide(_sum.rotation, count), {0, 0, 0}};
        if (fieldCount > 0)
        {
            reading.field = divide(_sum.field, fieldCount);
        }
        return reading;
    }

    uint32_t count = 0;    // сколько показаний сложили
    uint32_t fieldCount = 0; // сколько из них с магнитным полем

private:
    Reading _sum = {};
};

static Average block;       // копит показания за GUARD_BLOCK_MS (четверть секунды)
static Average calibration; // копит показания за всю калибровку
static uint32_t blockTime = 0;   // когда началась текущая четверть секунды
static uint8_t tiltCount = 0;    // сколько четвертей секунды подряд есть наклон
static Reading previous;         // среднее за прошлую четверть секунды
static bool hasPrevious = false; // есть ли оно уже
static float strongestLift = 0;  // самый сильный рывок с прошлой записи в монитор, g
static float strongestTurn = 0;  // самый быстрый поворот с прошлой записи, градусов/с
static uint8_t errorCount = 0;   // сколько раз подряд датчик не ответил
static int shownLeft = 0;        // сколько секунд осталось, по надписи на экране

// Магнитное поле сравниваем с базой сразу в нескольких "окнах":
//   короткое окно - дрожание большое, порог высокий, зато ловит быстрое движение;
//   длинное окно  - дрожания почти нет, порог низкий: ловит слабое железо,
//                   которое остаётся рядом несколько секунд.
struct FieldWindow
{
    int blocks;    // длина окна: сколько четвертей секунды усреднять
    float minimum; // порог чувствительности, мкТл
    float limit;   // порог после калибровки: может быть больше, чем minimum
};
static FieldWindow windows[] = {
    {1, GUARD_FIELD_250MS_UT, 0},
    {2, GUARD_FIELD_500MS_UT, 0},
    {4, GUARD_FIELD_1S_UT, 0},
    {8, GUARD_FIELD_2S_UT, 0},
    {16, GUARD_FIELD_4S_UT, 0},
};

// Поле за каждую четверть секунды, по порядку. При охране храним только
// последние 16, а при калибровке - все, чтобы в конце посчитать пороги.
static const int HISTORY_SIZE = CALIBRATION_MS / GUARD_BLOCK_MS + 1;
static Vector3 history[HISTORY_SIZE];
static int historyCount = 0;

// Среднее поле за blocks четвертей секунды. end - номер, на котором окно кончается.
Vector3 averageField(int end, int blocks)
{
    Vector3 sum = {0, 0, 0};
    for (int i = end - blocks; i < end; i++)
    {
        addTo(sum, history[i]);
    }
    return divide(sum, blocks);
}

// Дописать поле в историю. Если места нет, самое старое выбрасываем.
void addHistory(const Vector3 &field)
{
    if (historyCount == HISTORY_SIZE)
    {
        memmove(&history[0], &history[1], sizeof(Vector3) * (HISTORY_SIZE - 1));
        historyCount--;
    }
    history[historyCount++] = field;
}

// Начать новую четверть секунды: недокопленные показания забыть
void startBlock()
{
    block.clear();
    blockTime = millis();
    tiltCount = 0;
    hasPrevious = false;
    strongestLift = 0;
    strongestTurn = 0;
    errorCount = 0;
}

// ---------------------------------------------------------------------------
//  Датчик
// ---------------------------------------------------------------------------

// Найти датчик и включить его
bool sensorBegin()
{
    const uint8_t addresses[] = {MOTION_ADDRESS_A, MOTION_ADDRESS_B};
    for (uint8_t candidate : addresses)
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
    i2cWrite(address, REGISTER_BANK, 0x20); // перейти в банк 2
    i2cWrite(address, REGISTER_ROTATION_CONFIG, VIBRATION_FILTER);
    i2cWrite(address, REGISTER_ACCELERATION_CONFIG, VIBRATION_FILTER);
    i2cWrite(address, REGISTER_BANK, 0x00); // вернуться в банк 0
    i2cWrite(address, REGISTER_INT_CONFIG, 0x02); // открыть доступ к магнитометру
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

// Прочитать всё. Вернёт false, если датчик не ответил.
//   fieldReady станет true, если есть и свежее магнитное поле.
bool sensorRead(Reading &reading, bool &fieldReady)
{
    uint8_t bytes[12];
    fieldReady = false;
    if (!i2cRead(address, REGISTER_DATA, bytes, sizeof(bytes)))
    {
        return false;
    }
    reading.acceleration = {toSigned16(bytes[0], bytes[1]) / ACCELERATION_SCALE,
                            toSigned16(bytes[2], bytes[3]) / ACCELERATION_SCALE,
                            toSigned16(bytes[4], bytes[5]) / ACCELERATION_SCALE};
    reading.rotation = {toSigned16(bytes[6], bytes[7]) / ROTATION_SCALE,
                        toSigned16(bytes[8], bytes[9]) / ROTATION_SCALE,
                        toSigned16(bytes[10], bytes[11]) / ROTATION_SCALE};

    // 9 байт: статус, X, Y, Z (младший байт первым), запасной, статус 2.
    // Направление осей здесь не важно: ищем только изменение поля.
    uint8_t fieldBytes[9];
    if (hasMagnetometer &&
        i2cRead(MAGNETOMETER_ADDRESS, MAGNETOMETER_REGISTER_STATUS, fieldBytes, sizeof(fieldBytes)))
    {
        bool ready = fieldBytes[0] & 0x01;
        bool overflow = fieldBytes[8] & 0x08; // рядом слишком сильный магнит
        fieldReady = ready && !overflow;
        reading.field = {toSigned16(fieldBytes[2], fieldBytes[1]) * FIELD_SCALE,
                         toSigned16(fieldBytes[4], fieldBytes[3]) * FIELD_SCALE,
                         toSigned16(fieldBytes[6], fieldBytes[5]) * FIELD_SCALE};
    }
    return true;
}

// ---------------------------------------------------------------------------
//  Переходы между состояниями
// ---------------------------------------------------------------------------

void setState(GuardState newState)
{
    state = newState;
    stateTime = millis();
}

void startCalibration()
{
    Serial.println("[16] calibration: leave the box alone");
    setState(STATE_CALIBRATION);
    calibration.clear();
    historyCount = 0;
    shownLeft = 0; // время на экране нарисует loop()
    startBlock();
}

void startGuard()
{
    displayMessage("ARMED");
    displayShow(true); // полное обновление, 2-3 секунды
    setState(STATE_ARMED);
    startBlock();     // пока экран обновлялся, показания пропускали:
    historyCount = 0; // начинаем заново
    Serial.println("[16] ARMED");
}

// Тревога! Сюда потом можно добавить пищалку или сообщение по LoRa.
//   reason - что именно заметили, видно в мониторе порта
void startAlarm(const char *reason)
{
    Serial.printf("[16] MOVE! reason: %s\n", reason);
    setState(STATE_ALARM);
    displayMessage("MOVE");
    displayShow();     // сначала быстро, меньше секунды...
    Serial.printf("[16] on screen in %lu ms\n", (unsigned long)(millis() - stateTime));
    displayShow(true); // ...а потом начисто
}

// Калибровка закончилась: посчитать базу и включить охрану
void finishCalibration()
{
    base = calibration.result();
    Serial.printf("[16] base: acc %.3f %.3f %.3f g | mag %.2f %.2f %.2f uT\n", base.acceleration.x,
                  base.acceleration.y, base.acceleration.z, base.field.x, base.field.y,
                  base.field.z);

    // Для каждого окна ищем, как сильно поле отклонялось само по себе.
    // Если сильно, порог поднимаем, чтобы не было ложных тревог.
    for (FieldWindow &window : windows)
    {
        float peak = 0;
        for (int end = window.blocks; end <= historyCount; end++)
        {
            peak = max(peak, distance(averageField(end, window.blocks), base.field));
        }
        window.limit = max(window.minimum, peak * GUARD_FIELD_RESERVE);
        Serial.printf("[16] window %2d: noise %.2f, limit %.2f uT\n", window.blocks, peak,
                      window.limit);
        if (window.limit > window.minimum * GUARD_FIELD_MAX_TIMES)
        {
            // Рядом ходили с железом или ездили машины: такая база не годится
            Serial.println("[16] field is not stable, again");
            startCalibration();
            return;
        }
    }
    startGuard();
}

// ---------------------------------------------------------------------------
//  Поиск изменений. Обе функции вернут nullptr, если всё спокойно,
//  а иначе - название причины.
// ---------------------------------------------------------------------------

// Коробку несут, поворачивают или она осталась наклонённой?
// Вибрация качает датчик туда и обратно, поэтому в среднем за полсекунды она
// почти исчезает. А при настоящем движении среднее заметно меняется.
const char *checkMotion(const Reading &reading)
{
    const char *reason = nullptr;
    if (hasPrevious)
    {
        // Среднее за полсекунды: эта четверть секунды и прошлая
        Vector3 acceleration = reading.acceleration, rotation = reading.rotation;
        addTo(acceleration, previous.acceleration);
        addTo(rotation, previous.rotation);
        float lift = distance(divide(acceleration, 2), base.acceleration);
        float turn = distance(divide(rotation, 2), base.rotation);
        strongestLift = max(strongestLift, lift);
        strongestTurn = max(strongestTurn, turn);
        if (lift > GUARD_LIFT_G)
        {
            reason = "lift";
        }
        else if (turn > GUARD_TURN_DPS)
        {
            reason = "turn";
        }
    }
    previous = reading;
    hasPrevious = true;

    tiltCount =
        angleBetween(reading.acceleration, base.acceleration) > GUARD_TILT_DEG ? tiltCount + 1 : 0;
    if (reason == nullptr && tiltCount >= GUARD_TILT_COUNT)
    {
        reason = "tilt";
    }
    return reason;
}

// Точная проверка каждую четверть секунды: ловит слабый наклон и железо
const char *checkBlock(const Average &average)
{
    Reading reading = average.result();
    const char *reason = checkMotion(reading);
    if (reason != nullptr && state == STATE_ARMED)
    {
        Serial.printf("[16] lift %.3f g | turn %.1f deg/s\n", strongestLift, strongestTurn);
    }
    if (reason != nullptr || !hasMagnetometer)
    {
        return reason; // нет магнитометра - охраняем только по движению
    }
    if (average.fieldCount == 0)
    {
        // Магнитометр молчит: сломался или рядом очень сильный магнит
        return "magnetometer lost or strong magnet";
    }
    addHistory(reading.field);
    if (state == STATE_CALIBRATION)
    {
        return nullptr; // базы и порогов ещё нет, только запоминаем
    }

    // В монитор порта пишем раз в секунду, а при тревоге - сразу
    static uint8_t blocksSincePrint = 0;
    bool print = ++blocksSincePrint >= 4;
    char text[80] = ""; // изменение поля в каждом окне, мкТл
    int length = 0;
    for (const FieldWindow &window : windows)
    {
        if (historyCount < window.blocks)
        {
            break; // охрана только началась, показаний для окна ещё мало
        }
        float change = distance(averageField(historyCount, window.blocks), base.field);
        length += snprintf(text + length, sizeof(text) - length, " %.2f", change);
        if (change > window.limit)
        {
            reason = "magnetic field";
        }
    }
    if (print || reason != nullptr)
    {
        blocksSincePrint = 0;
        Serial.printf("[16] lift %.3f g | turn %.1f deg/s | tilt %.2f deg | field%s uT\n",
                      strongestLift, strongestTurn,
                      angleBetween(reading.acceleration, base.acceleration), text);
        strongestLift = 0;
        strongestTurn = 0;
    }
    return reason;
}

// Прочитать датчик и проверить, всё ли спокойно
const char *watch()
{
    Reading reading;
    bool fieldReady;
    if (!sensorRead(reading, fieldReady))
    {
        // Датчик не отвечает. Если это надолго - возможно, оторвали провод.
        errorCount++;
        return errorCount >= GUARD_ERROR_COUNT ? "sensor lost" : nullptr;
    }
    errorCount = 0;
    block.add(reading, fieldReady);

    if (state == STATE_CALIBRATION)
    {
        if (calibration.count == 0 && millis() - blockTime < GUARD_BLOCK_MS)
        {
            return nullptr; // самое начало: сравнивать ещё не с чем
        }
        if (calibration.count == 0)
        {
            base = block.result(); // временная база, в конце её заменит точная
        }
        calibration.add(reading, fieldReady);
    }

    if (millis() - blockTime < GUARD_BLOCK_MS)
    {
        return nullptr; // четверть секунды ещё не прошла
    }
    const char *reason = checkBlock(block);
    block.clear();
    blockTime = millis();
    return reason;
}

// ---------------------------------------------------------------------------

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
        Serial.println("[16] ICM20948 not found");
        displayMessage("ERROR", "No ICM20948");
        displayShow();
        return; // состояние останется STATE_NO_SENSOR
    }
    Serial.printf("[16] ICM20948 at 0x%02X, magnetometer: %s\n", address,
                  hasMagnetometer ? "ok" : "not found");
    startCalibration();
}

void loopCalibration()
{
    uint32_t passed = millis() - stateTime; // сколько уже калибруемся
    if (passed >= CALIBRATION_MS)
    {
        finishCalibration();
        return;
    }

    // Сколько секунд осталось. На экране меняем редко: раз в минуту,
    // а в последнюю минуту - раз в 15 секунд. Округляем вверх: 50 -> 60.
    int left = (CALIBRATION_MS - passed + 999) / 1000;
    int step = left > 60 ? 60 : 15;
    left = (left + step - 1) / step * step;
    if (left != shownLeft)
    {
        char text[12];
        if (left > 60)
        {
            snprintf(text, sizeof(text), "%d min", left / 60);
        }
        else
        {
            snprintf(text, sizeof(text), "%d s", left);
        }
        displayMessage(text, "Calibration");
        displayShow(shownLeft == 0); // первый раз - начисто
        shownLeft = left;
        startBlock();
    }

    if (passed < GUARD_LEAVE_MS)
    {
        startBlock(); // хозяин ещё отходит: показания не нужны
        return;
    }
    const char *reason = watch();
    if (reason != nullptr)
    {
        Serial.printf("[16] moved during calibration (%s), again\n", reason);
        startCalibration();
    }
}

void loopArmed()
{
    if (millis() - stateTime < GUARD_REARM_MS)
    {
        startBlock(); // дать коробке успокоиться после нажатия кнопки
        return;
    }
    const char *reason = watch();
    if (reason != nullptr)
    {
        startAlarm(reason);
    }
}

void loop()
{
    ButtonEvent event = buttonRead();

    if (state == STATE_CALIBRATION)
    {
        loopCalibration();
    }
    else if (state == STATE_ARMED)
    {
        loopArmed();
    }
    else if (state == STATE_ALARM && event == BUTTON_LONG)
    {
        startCalibration();
    }
    else if (state == STATE_ALARM && event != BUTTON_NONE)
    {
        startGuard(); // база прежняя
    }
    delay(GUARD_READ_MS);
}
