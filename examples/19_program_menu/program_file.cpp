#include "program_file.h"

const char *programFileCheck(File32 &file, ProgramFile &program)
{
    static uint8_t block[FILE_BLOCK_SIZE];

    uint32_t fileSize = file.fileSize();
    if (fileSize == 0 || fileSize % FILE_BLOCK_SIZE != 0)
    {
        return "Not a UF2 file";
    }
    program.blockCount = fileSize / FILE_BLOCK_SIZE;
    if (program.blockCount > PROGRAM_MAX_BLOCKS)
    {
        return "File is too big";
    }

    program.checksum = 0xFFFFFFFF;
    file.seekSet(0);
    for (uint32_t number = 0; number < program.blockCount; number++)
    {
        if (file.read(block, sizeof(block)) != (int)sizeof(block))
        {
            return "Read error";
        }
        const char *error = programCheckBlock(block, number, program.blockCount);
        if (error != nullptr)
        {
            return error;
        }

        // Место блока на диске: кластеры считаются с номера 2
        uint32_t cluster = file.curCluster();
        uint32_t clusterSectors = diskFiles.sectorsPerCluster();
        program.sectors[number] =
            diskFiles.dataStartSector() + (cluster - 2) * clusterSectors + number % clusterSectors;

        for (uint32_t shift = 0; shift < PROGRAM_PART_SIZE; shift++)
        {
            program.checksum = checksumAdd(program.checksum, block[PROGRAM_PART_SHIFT + shift]);
        }
    }
    return nullptr;
}
