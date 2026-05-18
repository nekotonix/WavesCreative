#pragma once
#include "console.h"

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


void IUCon::Setup() noexcept {
    AllocConsole();
    //setlocale(LC_ALL, "rus");
    freopen_s(&fpconOut, "CONOUT$", "w", stdout);
    SafePrintf("[IntUti] Закрытие консоли закроет кросс!\n");
    freopen_s(&fpconIn, "CONIN$", "r", stdin);
    SetConsoleOutputCP(CP_UTF8);  // Output: UTF-8
    SetConsoleCP(CP_UTF8);        // Input: UTF-8
    consoleRunning = true;

    // Start input thread
    inputThread = std::thread([] {
        char buffer[256];
        while (consoleRunning) {
            // Read input
            if (fgets(buffer, sizeof(buffer), fpconIn)) {
                std::string cmd(buffer);
                cmd.erase(cmd.find_last_not_of("\r\n") + 1); // Trim newline

                // Queue command
                if (!cmd.empty()) {
                    std::lock_guard lock(commandMutex);
                    commandQueue.push(std::move(cmd));
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        });
}

void IUCon::Remove() noexcept {
    consoleRunning = false;

    // Join input thread
    if (inputThread.joinable()) {
        inputThread.join();
    }

    // Cleanup console
    if (fpconOut) fclose(fpconOut);
    if (fpconIn) fclose(fpconIn);
    FreeConsole();
}

// Process pending commands (call from main thread)
void IUCon::ProcessCommands() {
    std::lock_guard lock(commandMutex);
    while (!commandQueue.empty()) {
        if (commandHandler) {
            commandHandler(commandQueue.front());
        }
        commandQueue.pop();
    }
}

// Register command handler
void IUCon::SetCommandHandler(CommandHandler handler) {
    commandHandler = std::move(handler);
}

void IUCon::SafePrintf(std::string format, ...) {
    std::lock_guard lock(printMutex);
    va_list args;
    va_start(args, format);
    //fpconOut << std::vformat(format, args);
    vfprintf_s(fpconOut, format.c_str(), args);
    va_end(args);
    fflush(fpconOut);
}

void IUCon::SafePrint(std::string str) {
    std::lock_guard lock(printMutex);
    //fpconOut << std::vformat(format, args);
    fprintf_s(fpconOut, "%s", str.c_str());
    fflush(fpconOut);
}