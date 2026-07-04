#pragma once
#include <corecrt_wstdio.h>
#include <stdio.h>
#include <stdarg.h>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <mutex>

namespace logreader{
    using tLogPrint = __int64(
        __int64* loggerContext,    // a1: Контекст логгера (структура со списком обработчиков)
        __int64 channel,           // a2: Строка/указатель на имя канала (например, &String)
        unsigned int subLevel,     // a3: Дополнительный уровень/параметр (обычно 0)
        unsigned int options,      // a4: LogLevel / Флаги фильтрации лога (например, Info, Warning, Error)
        const char* format,        // a5: Строка форматирования
        va_list argList            // a6: Список аргументов (va_list)
    );
	inline tLogPrint* LogPrintOrig;
    __int64 CustomLogPrint(__int64* loggerContext,__int64 channel,unsigned int subLevel,unsigned int options,const char* format,va_list argList);

    // ===== Лог-мост боевого сервера =====
    // Боевой сервер — это отдельный игровой процесс с этой же dll. Он читает свои логи и,
    // увидев строку "[EXECUTE client N] cmd", резолвит N -> uid и шлёт кабине запрос на rcmd
    // подключённому клиенту с этим uid.
    //
    // N здесь — ИНДЕКС ИГРОКА из блока "Players Statuses" (0-based, хост = player 0),
    // именно этим числом lua-режим адресует игроков. НЕ сетевой clientNum из "Client N joined"
    // (у хоста его нет вовсе). Карта индекс->uid пересобирается на каждом дампе Players Statuses.
    //
    // Мост включается ТОЛЬКО если в окружении заданы WAVES_SERVER_UID и WAVES_SERVER_KEY.
    // На машинах обычных игроков этих переменных нет, поэтому раздаваемая dll там ничего не шлёт,
    // а секрет доверенного сервера не лежит в самом бинарнике.
    class LogBridge {
    public:
        // Читает конфиг из окружения. Возвращает true, если мост активен (сервер доверенный).
        static bool Init();
        static bool Enabled();

        // Скармливает одну уже отформатированную строку лога. Безопасно звать из хук-потока.
        static void ProcessLine(const char* text);

        // Диагностический лог в файл (в игре нет консоли). Путь пишется при старте в Init().
        // Файл: %TEMP%\waves_bridge.log. Безопасно звать откуда угодно.
        static void Log(const std::string& msg);
        static const std::string& LogPath();

    private:
        static inline bool enabled = false;
        static inline bool verbose = false;   // WAVES_BRIDGE_VERBOSE=1 — писать ВСЕ перехваченные строки
        static inline uint64_t serverUid = 0;
        static inline std::string serverKey;
        static inline std::string bridgeUrl; // напр. http://109.172.46.203:10017
        static inline std::string logPath;
        static inline std::mutex logMutex;

        // индекс игрока (из "Players Statuses") -> uid аккаунта в кабине
        static inline std::unordered_map<int, uint64_t> playerToUid;
        static inline std::mutex mapMutex;

        static void HandlePlayerStatus(const std::string& line); // "player N ... uid:X@circuit ..."
        static void HandleExecute(const std::string& line);      // "[EXECUTE client N] cmd" / "[EXECUTE uid U] cmd"

        // Отправляет rcmd на кабину в отдельном потоке (curl может блокироваться на ретраях).
        static void SendRcmd(uint64_t uid, const std::string& cmd);
    };
}
