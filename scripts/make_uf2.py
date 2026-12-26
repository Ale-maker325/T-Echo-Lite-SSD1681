"""
После каждой сборки делает файл .uf2 и кладёт его в папку uf2/.

Файл .uf2 прошивают без VS Code: откройте диск загрузчика NRF52BOOT
(нажмите RST, подождите чуть больше полсекунды и нажмите RST ещё раз)
и скопируйте файл на него. Плата запишет программу и перезапустится.

Устройство файла: он состоит из блоков по 512 байт. В каждом лежат 256 байт
программы и адрес, по которому их записать.
"""
import os
import struct

Import("env")

# Адреса взяты из исходников загрузчика LILYGO 0.9.2. Ниже программы лежит
# библиотека Bluetooth, выше - настройки программ и сам загрузчик.
PROGRAM_START = 0x26000
PROGRAM_END = 0xEA000

CHIP_FAMILY = 0xADA52840  # "это программа для nRF52840"
FLAG_FAMILY = 0x2000      # в блоке указан вид контроллера
PART_SIZE = 256


def read_hex(path):
    """Прочитать файл .hex. Возвращает словарь: адрес - байт."""
    memory = {}
    high_address = 0
    with open(path) as file:
        for line in file:
            record = bytes.fromhex(line.strip()[1:])
            if sum(record) % 256 != 0:
                raise ValueError("wrong checksum in " + path)
            size, address, kind = record[0], record[1] * 256 + record[2], record[3]
            data = record[4:4 + size]
            if kind == 0:  # данные
                for number, value in enumerate(data):
                    memory[high_address + address + number] = value
            elif kind == 2:  # старшая часть адреса, старый способ записи
                high_address = int.from_bytes(data, "big") * 16
            elif kind == 4:  # старшая часть адреса
                high_address = int.from_bytes(data, "big") * 65536
    return memory


def make_uf2(memory):
    first, last = min(memory), max(memory)
    if first != PROGRAM_START or last >= PROGRAM_END:
        raise ValueError("program is outside of its area: 0x%X-0x%X" % (first, last))

    block_count = (last - first) // PART_SIZE + 1
    blocks = []
    for number in range(block_count):
        address = first + number * PART_SIZE
        # 0xFF - так выглядит чистая память
        part = bytes(memory.get(address + shift, 0xFF) for shift in range(PART_SIZE))
        header = struct.pack("<8I", 0x0A324655, 0x9E5D5157, FLAG_FAMILY, address,
                             PART_SIZE, number, block_count, CHIP_FAMILY)
        blocks.append(header + part.ljust(476, b"\0") + struct.pack("<I", 0x0AB16F30))
    return b"".join(blocks)


def after_build(source, target, env):
    memory = read_hex(env.subst("$BUILD_DIR/firmware.hex"))
    folder = env.subst("$PROJECT_DIR/uf2")
    os.makedirs(folder, exist_ok=True)
    path = os.path.join(folder, env["PIOENV"] + ".uf2")
    try:
        content = make_uf2(memory)
    except ValueError as error:
        print("UF2 file is not created: %s" % error)
        return
    with open(path, "wb") as file:
        file.write(content)
    print("UF2 file: %s, program %d KB" % (path, len(content) // 2 // 1024))


env.AddPostAction("buildprog", after_build)

# Файл .uf2 удалили, а программа не изменилась: сборка его не создаст, поэтому
# делаем его сразу из прошлой сборки
if (not os.path.exists(env.subst("$PROJECT_DIR/uf2/") + env["PIOENV"] + ".uf2")
        and os.path.exists(env.subst("$BUILD_DIR/firmware.hex"))):
    after_build(None, None, env)
