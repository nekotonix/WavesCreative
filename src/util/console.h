#pragma once
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <cstdio>
#include <atomic>
#include <thread>
#include <mutex>
#include <queue>
#include <functional>
#include <format>
#include <string>

namespace IUCon
{
	/*inline FILE* fpconOut = nullptr;

	inline void Setup() noexcept {
		AllocConsole();
		freopen_s(&fpconOut, "CONOUT$", "w", stdout);
		fprintf(fpconOut, "[IntUti] ПРЕДУПРЕЖДЕНИЕ: Закрытие консоли приведёт к закрытию кросса!\n");
	};

	inline void Remove() noexcept {
		if (fpconOut) fclose(fpconOut);
		FreeConsole();
	}*/


    inline std::mutex printMutex;

    inline FILE* fpconOut = nullptr;
    inline FILE* fpconIn = nullptr;
    inline std::atomic<bool> consoleRunning{ false };
    inline std::thread inputThread;

    // Command processing
    inline std::mutex commandMutex;
    inline std::queue<std::string> commandQueue;
    using CommandHandler = std::function<void(const std::string&)>;
    inline CommandHandler commandHandler = nullptr;

    void Setup() noexcept;

    void Remove() noexcept;

    // Register command handler
    void SetCommandHandler(CommandHandler handler);

    void ProcessCommands();

    void SafePrintf(std::string format, ...);
    void SafePrint(std::string str);
}