#pragma once
#include <cstdint>
#include <functional>
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <vector>

namespace memory
{
	// call virtual function @ given index
	template <typename Return, typename ... Arguments>
	
	constexpr Return Call(void* vmt, const std::uint32_t index, Arguments ... args) noexcept
	{
		using Function = Return(__thiscall*)(void*, decltype(args)...);
		return (*static_cast<Function**>(vmt))[index](vmt, args...);
	}

	// get void pointer to virtual function @ given index
	constexpr void* Get(void* vmt, const std::uint32_t index) noexcept
	{
		return (*static_cast<void***>(vmt))[index];
	}

	inline std::uintptr_t RelativeToAbsolute(std::uintptr_t relAddr) noexcept {
		return static_cast<std::uintptr_t>(relAddr + 4 + *reinterpret_cast<std::int32_t*>(relAddr));
	}

	// simple Pattern/AOB/Signature scanner.
	// sigName - человекочитаемое имя сигнатуры (для лога битых сигнатур). Если
	// паттерн не найден - имя+паттерн записываются в wdiag::RecordScanFailure
	// (а не показывается MessageBox на каждую отдельно).
	std::uint8_t* PatternScan(const char* pattern, LPCWSTR moduleName = nullptr, const char* sigName = nullptr) noexcept;

	// Тихий вариант: только ищет, ничего не логирует и не показывает. Для
	// self-test проверки сигнатур (xocore::RunSignatureDiagnostics).
	std::uint8_t* PatternScanQuiet(const char* pattern, LPCWSTR moduleName = nullptr) noexcept;


	//std::uint8_t* OpToAddr(std::uint8_t* pointer, int opLoc, int opLen, const char* moduleName = nullptr) noexcept;
	std::uint8_t* OpToAddr(std::uint8_t* instructionPtr, int offsetLocation, int instructionLength) noexcept;
}