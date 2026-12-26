# Проверка перед прошивкой: подключена ли плата T-Echo-Lite.
#
# Без неё PlatformIO, не найдя плату, берёт любой другой порт, например
# Bluetooth, или показывает непонятную ошибку "Missing target configuration".
# Запускается сама, настраивать ничего не нужно.
Import("env")

from platformio.public import list_serial_ports


def check_board_connected(source, target, env):
    if env.subst("$UPLOAD_PORT"):
        return  # порт указан вручную, проверять нечего

    # Номера USB, под которыми видна плата, записаны в boards/*.json
    board_usb_ids = [
        "%s:%s" % (vendor.replace("0x", ""), product.replace("0x", ""))
        for vendor, product in env.BoardConfig().get("build.hwids")
    ]
    for port in list_serial_ports():
        if any(usb_id.upper() in port["hwid"].upper() for usb_id in board_usb_ids):
            return

    print("")
    print("*** T-Echo-Lite NOT FOUND ON USB. Nothing was uploaded.")
    print("    1. Check the USB cable: it must be a data cable.")
    print("    2. Start the bootloader: press RST, wait for LED1, press RST again.")
    print("    3. Upload again.")
    env.Exit(1)


env.AddPreAction("upload", check_board_connected)
