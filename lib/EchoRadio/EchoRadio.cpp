#include "EchoRadio.h"

#include <RadioLib.h>
#include <SPI.h>
#include <board_config.h>

static SPIClass radioSpi(NRF_SPIM3, PIN_LORA_MISO, PIN_LORA_SCLK, PIN_LORA_MOSI);
static SX1262 radio = new Module(PIN_LORA_CS, PIN_LORA_DIO1, PIN_LORA_RST,
                                 PIN_LORA_BUSY, radioSpi);

// volatile: переменную меняет прерывание, процессор обязан перечитывать её
static volatile bool packetReady = false;

// Прерывание: радио вызывает эту функцию само, когда пакет принят.
// Внутри прерывания можно делать только самое простое - поднять флажок.
static void onPacket()
{
    packetReady = true;
}

int radioBegin()
{
    radioSpi.begin();

    // RadioLib сама переключает антенну между приёмом и передачей.
    // Порядок: сначала ножка приёма (VC2), затем ножка передачи (VC1).
    radio.setRfSwitchPins(PIN_LORA_RF_VC2, PIN_LORA_RF_VC1);

    int state = radio.begin(LORA_FREQUENCY_MHZ, LORA_BANDWIDTH_KHZ, LORA_SPREADING_FACTOR,
                            LORA_CODING_RATE, LORA_SYNC_WORD, LORA_POWER_DBM,
                            LORA_PREAMBLE_LENGTH, LORA_TCXO_VOLTAGE, LORA_USE_LDO);
    if (state != RADIOLIB_ERR_NONE)
    {
        return state;
    }

    radio.setPacketReceivedAction(onPacket);
    return radio.startReceive();
}

int radioSend(const String &text)
{
    // transmit() требует изменяемую строку, поэтому делаем копию
    String copy = text;
    int state = radio.transmit(copy);

    // Окончание передачи тоже поднимает флажок. Опускаем его, иначе
    // примем собственную отправку за входящее сообщение.
    packetReady = false;

    int listenState = radio.startReceive();
    return state != RADIOLIB_ERR_NONE ? state : listenState;
}

bool radioReceive(String &text, float &signalStrength, float &signalToNoise)
{
    if (!packetReady)
    {
        return false;
    }
    packetReady = false;

    int state = radio.readData(text);
    signalStrength = radio.getRSSI();
    signalToNoise = radio.getSNR();

    radio.startReceive(); // слушать дальше

    // Повреждённый пакет не проходит проверку CRC - такой отбрасываем
    return state == RADIOLIB_ERR_NONE;
}
