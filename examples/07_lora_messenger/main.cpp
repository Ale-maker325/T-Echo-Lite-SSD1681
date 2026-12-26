/*
 * Пример 07. Сообщения по LoRa.
 *
 * ЧТО ДЕЛАЕТ: постоянно слушает эфир и показывает принятые сообщения.
 *   Передаёт только по вашей команде, сам по себе в эфир не выходит:
 *     - нажатие BOOT отправляет "Hello #1", "Hello #2" и так далее;
 *     - строка, набранная в мониторе порта, отправляется после Enter.
 * КАК ПРОВЕРИТЬ: прошейте этим примером две платы ОДНОГО ДИАПАЗОНА и нажмите
 *   BOOT на одной. На второй появится текст, сила сигнала (RSSI) и запас
 *   над шумом (SNR). Платы на 433 и 868 МГц друг друга не услышат.
 * ЧТО НУЖНО: две платы, У ОБЕИХ ПОДКЛЮЧЕНА АНТЕННА LoRa.
 *   Передача без антенны может повредить радиомодуль!
 * НАСТРОЙКА: до прошивки выберите LORA_BAND (433 или 868)
 *   в файле include/board_config.h, раздел 1.
 *
 * ВЕРНУТЬСЯ В МЕНЮ ПРОГРАММ (пример 19): нажмите RST, а когда загорится LED1,
 *   нажмите и держите BOOT 3 секунды. На диске ECHO-DISK должен лежать файл
 *   19_program_menu.uf2 из папки uf2/.
 */
#include <EchoBoard.h>
#include <EchoDisplay.h>
#include <EchoProgram.h>
#include <EchoRadio.h>

static int sentCount = 0;           // сколько отправили
static int receivedCount = 0;       // сколько приняли
static String status = "Starting";  // что происходит сейчас
static String lastText = "-";       // последнее принятое сообщение
static float lastSignalStrength = 0, lastSignalToNoise = 0;
static bool radioReady = false;

void drawScreen()
{
    displayTitle("LoRa");
    display.setCursor(4, 32);
    display.printf("%.3f MHz", (double)LORA_FREQUENCY_MHZ);
    display.setCursor(4, 54);
    display.print(status);
    display.setCursor(4, 82);
    display.printf("TX:%d RX:%d", sentCount, receivedCount);

    display.drawFastHLine(0, 104, 200, GxEPD_BLACK);
    display.setCursor(4, 112);
    display.print(lastText);
    if (receivedCount > 0)
    {
        display.setCursor(4, 138);
        display.printf("RSSI %.0f dBm", lastSignalStrength);
        display.setCursor(4, 160);
        display.printf("SNR  %.1f dB", lastSignalToNoise);
    }

    display.setTextSize(1);
    display.setCursor(4, 186);
    display.print("BOOT: send (antenna!)");
    displayShow();
}

void sendText(const String &text)
{
    ledSet(PIN_LED_A, true); // светодиод горит, пока идёт передача
    uint32_t start = millis();
    int error = radioSend(text);
    uint32_t duration = millis() - start;
    ledSet(PIN_LED_A, false);

    if (error == 0)
    {
        sentCount++;
        status = "Sent";
    }
    else
    {
        status = String("TX error ") + error;
    }
    Serial.printf("[07] send \"%s\": %s, %lu ms\n", text.c_str(), status.c_str(),
                  (unsigned long)duration);
    drawScreen();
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
    status = radioReady ? String("Listening...") : String("Error ") + error;
    Serial.printf("[07] radio %.3f MHz, %d dBm: %s\n", (double)LORA_FREQUENCY_MHZ, LORA_POWER_DBM,
                  status.c_str());
    drawScreen();
}

void loop()
{
    if (!radioReady)
    {
        return; // радио не запустилось, делать нечего
    }

    // 1. Нажали кнопку - отправляем короткое приветствие с номером
    if (buttonRead() == BUTTON_CLICK)
    {
        sendText(String("Hello #") + (sentCount + 1));
    }

    // 2. В мониторе порта набрали строку - отправляем её
    if (Serial.available())
    {
        String line = Serial.readStringUntil('\n');
        line.trim(); // убрать пробелы и символы конца строки по краям
        if (line.length() > LORA_MAX_TEXT_LENGTH)
        {
            line.remove(LORA_MAX_TEXT_LENGTH); // лишнее отрезать
        }
        if (line.length() > 0)
        {
            sendText(line);
        }
    }

    // 3. Проверяем, не пришло ли что-нибудь
    if (radioReceive(lastText, lastSignalStrength, lastSignalToNoise))
    {
        receivedCount++;
        status = "Received";
        Serial.printf("[07] got \"%s\", RSSI %.0f dBm, SNR %.1f dB\n",
                      lastText.c_str(), lastSignalStrength, lastSignalToNoise);
        drawScreen();
    }
}
