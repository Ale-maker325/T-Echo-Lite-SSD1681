#include "EchoBoard.h"

// Все числа, написанные БОЛЬШИМИ_БУКВАМИ, заданы в include/board_config.h

void boardBegin()
{
    // Сначала питание: без него не работают ни экран, ни радио, ни датчики
    pinMode(PIN_POWER_3V3, OUTPUT);
    digitalWrite(PIN_POWER_3V3, HIGH);

    // Светодиоды горят при LOW, поэтому сразу ставим HIGH - погасить
    const uint8_t leds[] = {PIN_LED_A, PIN_LED_B, PIN_LED_C};
    for (uint8_t led : leds)
    {
        pinMode(led, OUTPUT);
        digitalWrite(led, HIGH);
    }

    // INPUT_PULLUP: пока кнопка не нажата, на ножке HIGH, нажата - LOW
    pinMode(PIN_BUTTON, INPUT_PULLUP);

    // Делитель аккумулятора включаем только на время измерения: он тратит заряд
    pinMode(PIN_BATTERY_ENABLE, OUTPUT);
    digitalWrite(PIN_BATTERY_ENABLE, LOW);

    Serial.begin(SERIAL_BAUD);

    // Ждём, пока на компьютере откроют монитор порта, но не дольше SERIAL_WAIT_MS:
    // от аккумулятора плата должна запускаться и без компьютера
    uint32_t start = millis();
    while (!Serial && millis() - start < SERIAL_WAIT_MS)
    {
        delay(10);
    }
}

void ledSet(uint8_t ledPin, bool on)
{
    digitalWrite(ledPin, on ? LOW : HIGH);
}

ButtonEvent buttonRead()
{
    // static: переменные сохраняют значения между вызовами функции
    static bool lastRaw = false;      // что было на ножке в прошлый раз
    static bool pressed = false;      // состояние кнопки после защиты от дребезга
    static bool longReported = false; // об удержании уже сообщили
    static uint8_t clicks = 0;        // сколько коротких нажатий накопилось
    static uint32_t changedAt = 0;    // когда ножка последний раз изменилась
    static uint32_t pressedAt = 0;    // когда кнопку нажали
    static uint32_t releasedAt = 0;   // когда кнопку отпустили

    uint32_t now = millis();
    bool raw = (digitalRead(PIN_BUTTON) == LOW);

    // Сигнал изменился - начинаем отсчёт заново: возможно, это дребезг
    if (raw != lastRaw)
    {
        lastRaw = raw;
        changedAt = now;
    }

    // Сигнал не меняется достаточно долго - значит, это настоящее нажатие
    if (raw != pressed && now - changedAt >= BUTTON_DEBOUNCE_MS)
    {
        pressed = raw;
        if (pressed)
        {
            pressedAt = now;
            longReported = false;
        }
        else
        {
            releasedAt = now;
            if (!longReported)
            {
                clicks++;
            }
        }
    }

    // Удержание: сообщаем сразу, не дожидаясь отпускания, и только один раз
    if (pressed && !longReported && now - pressedAt >= BUTTON_LONG_PRESS_MS)
    {
        longReported = true;
        clicks = 0;
        return BUTTON_LONG;
    }

    if (clicks >= 2)
    {
        clicks = 0;
        return BUTTON_DOUBLE;
    }

    // Второго нажатия не дождались - значит, оно было одиночным
    if (clicks == 1 && !pressed && now - releasedAt >= BUTTON_DOUBLE_GAP_MS)
    {
        clicks = 0;
        return BUTTON_CLICK;
    }

    return BUTTON_NONE;
}

float batteryVoltage()
{
    // АЦП превращает напряжение 0..3.0 В в число 0..4095 (12 бит)
    analogReference(AR_INTERNAL_3_0);
    analogReadResolution(12);

    digitalWrite(PIN_BATTERY_ENABLE, HIGH); // подключить делитель
    delay(10);                              // дать напряжению установиться

    // Одно измерение шумит, поэтому берём среднее из нескольких
    uint32_t sum = 0;
    for (int sample = 0; sample < BATTERY_SAMPLES; sample++)
    {
        sum += analogRead(PIN_BATTERY_ADC);
    }
    digitalWrite(PIN_BATTERY_ENABLE, LOW); // отключить делитель

    float pinVolts = ((float)sum / BATTERY_SAMPLES) * 3.0f / 4096.0f;

    // Делитель на плате уменьшил напряжение - умножаем обратно
    return pinVolts * BATTERY_DIVIDER;
}

int batteryPercent(float volts)
{
    // Грубая оценка по прямой между "пусто" и "полный".
    // Настоящий Li-ion разряжается не по прямой, так что это лишь ориентир.
    int percent = (int)((volts - BATTERY_EMPTY_V) / (BATTERY_FULL_V - BATTERY_EMPTY_V) * 100.0f);
    return constrain(percent, 0, 100);
}
