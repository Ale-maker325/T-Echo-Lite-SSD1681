/*
 * Пример 17. Проверка связи LoRa между двумя платами.
 *
 * ЧТО ДЕЛАЕТ: слушает эфир, показывает принятые сообщения и считает потерянные.
 *   По двойному нажатию отправляет 10 пакетов "Echo #1", "Echo #2"...
 *   и снова слушает. Сам по себе в эфир не выходит.
 *
 * КНОПКА BOOT:
 *   двойное нажатие - отправить 10 пакетов (во время передачи - прервать);
 *   удержание       - очистить счётчики и ленту.
 *
 * КАК ПРОВЕРИТЬ: на второй плате запустите этот же пример или прошивку
 *   платы DUAL LoRa. Дважды нажмите кнопку на одной плате - на другой должно
 *   стать "Got 10 Lost 0". Потом наоборот.
 *
 * ЧТО НУЖНО: две платы ОДНОГО ДИАПАЗОНА, У ОБЕИХ ПОДКЛЮЧЕНА АНТЕННА LoRa.
 *   Передача без антенны может повредить радиомодуль!
 *
 * ОСОБЕННОСТЬ ЧЕРНИЛЬНОГО ЭКРАНА: он обновляется 0.7 с, а полностью 2.3 с.
 *   Пакеты приходят каждые 0.8 с, поэтому рисовать каждый нельзя.
 *   Программа поступает так:
 *     - принимает пакеты даже во время обновления экрана (receiveMessages);
 *     - первый пакет показывает сразу, следующие - раз в несколько секунд;
 *     - когда пакеты закончились, показывает итог;
 *     - во время своей передачи экран не трогает.
 *   Все сообщения без задержки видны в мониторе порта.
 *
 * ВЕРНУТЬСЯ В МЕНЮ ПРОГРАММ (пример 19): нажмите RST, а когда загорится LED1,
 *   нажмите и держите BOOT 3 секунды. На диске ECHO-DISK должен лежать файл
 *   19_program_menu.uf2 из папки uf2/.
 */
#include <EchoBoard.h>
#include <EchoDisplay.h>
#include <EchoProgram.h>
#include <EchoRadio.h>

// --- Лента сообщений: ">" отправлено, "<" принято -----------------------------
static const int FEED_SIZE = 4; // сколько строк помещается на экран
static String feed[FEED_SIZE];  // последняя строка - самая новая

static int sentCount = 0;     // сколько отправили
static int receivedCount = 0; // сколько приняли
static int lostCount = 0;     // сколько пропустили, судя по номерам
static long lastNumber = 0;   // номер последнего принятого пакета, 0 - ещё не было
static float signalStrength = 0, signalToNoise = 0; // последнего пакета: дБм и дБ
static bool radioReady = false;

static bool screenOutdated = false;   // на экране старые данные
static uint32_t lastReceiveTime = 0;  // когда пришёл последний пакет
static uint32_t lastDrawTime = 0;     // когда обновляли экран
static int fastUpdateCount = 0;       // быстрых обновлений после полного

static void feedAdd(const String &line)
{
    for (int row = 1; row < FEED_SIZE; row++)
    {
        feed[row - 1] = feed[row]; // сдвинуть ленту вверх
    }
    feed[FEED_SIZE - 1] = line;
}

// Найти номер после знака #. "Dual #15" -> 15. Если номера нет, вернёт 0.
static long packetNumber(const String &text)
{
    int position = text.lastIndexOf('#');
    return position < 0 ? 0 : text.substring(position + 1).toInt();
}

// Забрать принятый пакет. Вызывается и из loop(), и во время обновления экрана.
static void receiveMessages()
{
    String text;
    if (!radioReady || !radioReceive(text, signalStrength, signalToNoise))
    {
        return;
    }
    receivedCount++;
    lastReceiveTime = millis();
    screenOutdated = true;

    // Номера идут подряд. Если после 5 пришёл 8, то 6 и 7 потеряны.
    // Если номер стал меньше, значит, вторую плату перезапустили.
    long number = packetNumber(text);
    if (number > 0)
    {
        if (lastNumber > 0 && number > lastNumber + 1)
        {
            lostCount += number - lastNumber - 1;
        }
        lastNumber = number;
    }

    // В строку помещается 16 символов: "<", до 10 символов текста и сила сигнала
    feedAdd(String("<") + text.substring(0, 10) + " " + String(signalStrength, 0));
    Serial.printf("[17] got \"%s\", RSSI %.0f dBm, SNR %.1f dB, total %d, lost %d\n", text.c_str(),
                  signalStrength, signalToNoise, receivedCount, lostCount);
}

// Библиотека экрана вызывает эту функцию много раз, пока ждёт экран
static void whileDisplayIsBusy(const void *)
{
    receiveMessages();
    delay(1); // дать поработать остальным задачам, например USB
}

static void drawScreen(const char *status, bool full = false)
{
    // Сбрасываем до рисования: пакет, пришедший во время обновления,
    // снова поднимет этот флажок и попадёт в следующий кадр
    screenOutdated = false;

    displayTitle(LORA_BAND == 433 ? "LoRa link 433" : "LoRa link 868");
    display.setCursor(4, 30);
    display.print(status);
    display.setCursor(4, 52);
    display.printf("Sent %d", sentCount);
    display.setCursor(4, 74);
    display.printf("Got %d Lost %d", receivedCount, lostCount);
    if (receivedCount > 0)
    {
        display.setCursor(4, 96);
        display.printf("%.0fdBm SNR %.0f", signalStrength, signalToNoise);
    }

    display.drawFastHLine(0, 118, 200, GxEPD_BLACK);
    for (int row = 0; row < FEED_SIZE; row++)
    {
        display.setCursor(4, 124 + row * 19);
        display.print(feed[row]);
    }

    // После нескольких быстрых обновлений экран бледнеет, нужно полное
    full = full || fastUpdateCount >= SLOW_MAX_FAST_UPDATES;
    displayShow(full);
    fastUpdateCount = full ? 0 : fastUpdateCount + 1;
    lastDrawTime = millis();
}

// Отправить серию пакетов. Между ними следим за кнопкой: её можно прервать.
static void sendBurst()
{
    drawScreen("SENDING...");
    Serial.printf("[17] sending %d packets, one every %d ms\n", LORA_BURST_COUNT, LORA_BURST_INTERVAL_MS);

    for (int packet = 0; packet < LORA_BURST_COUNT; packet++)
    {
        uint32_t startedAt = millis();
        String text = String("Echo #") + (sentCount + 1);

        ledSet(PIN_LED_A, true); // светодиод горит, пока идёт передача
        int error = radioSend(text);
        ledSet(PIN_LED_A, false);
        if (error != 0)
        {
            Serial.printf("[17] send error %d\n", error);
            drawScreen("SEND ERROR");
            return;
        }
        sentCount++;
        feedAdd(String(">") + text);
        Serial.printf("[17] sent \"%s\", %lu ms\n", text.c_str(), (unsigned long)(millis() - startedAt));

        // Пауза до следующего пакета. После последнего она не нужна.
        while (packet < LORA_BURST_COUNT - 1 && millis() - startedAt < LORA_BURST_INTERVAL_MS)
        {
            receiveMessages(); // в паузах радио слушает
            if (buttonRead() == BUTTON_DOUBLE)
            {
                Serial.println("[17] stopped by button");
                drawScreen("LISTEN 2clk=TX");
                return;
            }
            delay(1);
        }
    }
    drawScreen("LISTEN 2clk=TX");
}

static void clearAll()
{
    sentCount = receivedCount = lostCount = 0;
    lastNumber = 0;
    for (String &line : feed)
    {
        line = "";
    }
    Serial.println("[17] cleared");
    drawScreen("LISTEN 2clk=TX", true);
}

void setup()
{
    // Человек просит вернуться в меню программ? Тогда дальше программа не пойдёт
    const char *returnError = programReturnIfAsked();

    boardBegin();
    displayBegin();
    displayReturnError(returnError); // если не получилось - показать почему

    int error = radioBegin();
    radioReady = (error == 0);
    Serial.printf("[17] radio %.3f MHz, %d dBm: %s, code %d\n", (double)LORA_FREQUENCY_MHZ,
                  LORA_POWER_DBM, radioReady ? "listening" : "ERROR", error);

    // Принимать пакеты и во время обновления экрана. Это возможно, потому что
    // экран и радио сидят на разных шинах SPI.
    display.epd2.setBusyCallback(whileDisplayIsBusy);
    drawScreen(radioReady ? "LISTEN 2clk=TX" : "RADIO ERROR", true);
}

void loop()
{
    if (!radioReady)
    {
        return; // радио не запустилось, делать нечего
    }

    receiveMessages();

    switch (buttonRead())
    {
    case BUTTON_DOUBLE:
        sendBurst();
        break;
    case BUTTON_LONG:
        clearAll();
        break;
    default:
        break;
    }

    // Пришло что-то новое. Рисуем, если пакеты закончились
    // или если экран давно не обновлялся.
    bool packetsEnded = millis() - lastReceiveTime >= LINK_SCREEN_QUIET_MS;
    bool longAgo = millis() - lastDrawTime >= LINK_SCREEN_UPDATE_MS;
    if (screenOutdated && (packetsEnded || longAgo))
    {
        drawScreen("LISTEN 2clk=TX");
    }
}
