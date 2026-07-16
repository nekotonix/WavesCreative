#pragma once
#include "memory.h"
#include "wavesdiag.h"
#include <cstring>   // std::strlen (MSVC pulled this in transitively)

// Ядро сканера: только ищет паттерн, без побочных эффектов (лог/MessageBox).
static std::uint8_t* ScanCore(const char* pattern, LPCWSTR moduleName) noexcept
{
    static auto patternToByte = [](const char* pattern) noexcept -> const std::vector<std::int32_t>
        {
            std::vector<std::int32_t> bytes = std::vector<std::int32_t>{ };
            char* start = const_cast<char*>(pattern);
            const char* end = const_cast<char*>(pattern) + std::strlen(pattern);

            for (auto current = start; current < end; ++current)
            {
                if (*current == '?')
                {
                    ++current;

                    if (*current == '?')
                        ++current;

                    bytes.push_back(-1);
                }
                else
                    bytes.push_back(std::strtoul(current, &current, 16));
            }

            return bytes;
        };

    const HINSTANCE handle = GetModuleHandle(moduleName);
    
    if (!handle)
        return nullptr;
    
    const PIMAGE_DOS_HEADER dosHeader = reinterpret_cast<PIMAGE_DOS_HEADER>(handle);
    const PIMAGE_NT_HEADERS ntHeaders =
        reinterpret_cast<PIMAGE_NT_HEADERS>(reinterpret_cast<std::uint8_t*>(handle) + dosHeader->e_lfanew);
    
    const std::uintptr_t size = ntHeaders->OptionalHeader.SizeOfImage;
    const std::vector<std::int32_t> bytes = patternToByte(pattern);
    std::uint8_t* scanBytes = reinterpret_cast<std::uint8_t*>(handle);

    const std::size_t s = bytes.size();
    const std::int32_t* d = bytes.data();

    for (std::size_t i = 0ul; i < size - s; ++i)
    {
        bool found = true;

        for (std::size_t j = 0ul; j < s; ++j)
        {
            if (scanBytes[i + j] != d[j] && d[j] != -1)
            {
                found = false;
                break;
            }
        }

        if (found)
            return &scanBytes[i];
    }
    return nullptr;
}

std::uint8_t* memory::PatternScan(const char* pattern, LPCWSTR moduleName, const char* sigName) noexcept
{
    std::uint8_t* result = ScanCore(pattern, moduleName);
    if (result == nullptr)
    {
        // Раньше здесь был MessageBox на КАЖДУЮ битую сигнатуру. Теперь все
        // провалы копятся в один файл (wdiag::FlushScanFailures их выгрузит).
        wdiag::RecordScanFailure(sigName, pattern);
    }
    return result;
}

std::uint8_t* memory::PatternScanQuiet(const char* pattern, LPCWSTR moduleName) noexcept
{
    return ScanCore(pattern, moduleName);
}

std::uint8_t* memory::OpToAddr(std::uint8_t* instructionPtr, int offsetLocation, int instructionLength) noexcept
{
    if (instructionPtr == nullptr)
        return nullptr;

    //FILE* fpp = (console::fpcon) ? console::fpcon : stdout;
    // Debug verification - essential for troubleshooting
    const uintptr_t base = reinterpret_cast<uintptr_t>(instructionPtr);
    //fprintf(fpp, "[OpToAddr] Instruction @ 0x%p\n", instructionPtr);
    //fprintf(fpp, "[OpToAddr] Bytes: ");
    //for (int i = 0; i < instructionLength; ++i) {
    //    printf("%02X ", instructionPtr[i]);
    //}
    //fprintf(fpp, "\n");

    // Calculate displacement location
    uintptr_t offsetAddr = base + offsetLocation;
    int32_t relativeOffset = *reinterpret_cast<int32_t*>(offsetAddr);
    //fprintf(fpp, "[OpToAddr] Relative offset: 0x%08X\n", relativeOffset);

    // Calculate next instruction address
    uintptr_t nextInstruction = base + instructionLength;
    uintptr_t target = nextInstruction + relativeOffset;

    //fprintf(fpp, "[OpToAddr] Next instruction: 0x%p\n", reinterpret_cast<void*>(nextInstruction));
    //fprintf(fpp, "[OpToAddr] Calculated target: 0x%p\n", reinterpret_cast<void*>(target));

    return reinterpret_cast<std::uint8_t*>(target);
}