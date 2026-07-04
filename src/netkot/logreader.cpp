#include "logreader.h"
#include "curlik.h"
#include "../../include/json.hpp"
#include <Windows.h>
#include <thread>
#include <cstdlib>
#include <cctype>
#include <fstream>
#include <ctime>

#define CHANNEL_GAME_SERVER 2

__int64 __fastcall logreader::CustomLogPrint(
    __int64* loggerContext,
    __int64 channel, //обычно 0
    unsigned int subLevel, //тип логов
    unsigned int options, //хз
    const char* format, //форматные строки поддерживаются
    va_list argList)
{
    if (format != 0x00 /* распаковываем если нам надо */)
    {
        va_list argsCopy;
        va_copy(argsCopy, argList);

        char interceptedText[2048];

        vsnprintf(interceptedText, sizeof(interceptedText), format, argsCopy);

        va_end(argsCopy);

        // Если процесс запущен как доверенный боевой сервер — парсим строку на события
        // входа игроков и команды [EXECUTE ...].
        if (logreader::LogBridge::Enabled())
            logreader::LogBridge::ProcessLine(interceptedText);
    }

    if (logreader::LogPrintOrig != nullptr)
    {
        __int64 ret = logreader::LogPrintOrig(loggerContext, channel, subLevel, options, format, argList);
        return ret;
    }

    return -1;
}


// ================= LogBridge =================
namespace {
    std::string GetEnv(const char* name) {
        char buf[1024];
        DWORD n = GetEnvironmentVariableA(name, buf, sizeof(buf));
        if (n == 0 || n >= sizeof(buf)) return "";
        return std::string(buf, n);
    }

    // Читает беззнаковое число, начиная с pos (пропуская ведущие пробелы). Возвращает false, если цифр нет.
    bool ParseUint(const std::string& s, size_t pos, uint64_t& out, size_t* endPos = nullptr) {
        while (pos < s.size() && std::isspace((unsigned char)s[pos])) ++pos;
        size_t start = pos;
        uint64_t v = 0;
        while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') {
            v = v * 10 + (uint64_t)(s[pos] - '0');
            ++pos;
        }
        if (pos == start) return false;
        out = v;
        if (endPos) *endPos = pos;
        return true;
    }
}

const std::string& logreader::LogBridge::LogPath() {
    return logPath;
}

void logreader::LogBridge::Log(const std::string& msg) {
    if (logPath.empty()) return;
    std::lock_guard<std::mutex> lock(logMutex);
    std::ofstream f(logPath, std::ios::app);
    if (!f.is_open()) return;

    char ts[32];
    std::time_t t = std::time(nullptr);
    std::tm tmv{};
    localtime_s(&tmv, &t);
    std::strftime(ts, sizeof(ts), "%H:%M:%S", &tmv);
    f << ts << " | " << msg << "\n";
}

bool logreader::LogBridge::Init() {
    // Путь к логу считаем всегда — даже если мост окажется выключен, полезно увидеть почему.
    char tempPath[MAX_PATH];
    DWORD n = GetTempPathA(MAX_PATH, tempPath);
    logPath = (n > 0 ? std::string(tempPath, n) : std::string()) + "waves_bridge.log";

    std::string uidStr = GetEnv("WAVES_SERVER_UID");
    serverKey = GetEnv("WAVES_SERVER_KEY");
    bridgeUrl = GetEnv("WAVES_BRIDGE_URL");
    verbose = (GetEnv("WAVES_BRIDGE_VERBOSE") == "1");
    if (bridgeUrl.empty())
        bridgeUrl = "http://109.172.46.203:10017"; // порт моста кабины (см. docker-compose)

    // убираем возможный завершающий '/'
    while (!bridgeUrl.empty() && bridgeUrl.back() == '/')
        bridgeUrl.pop_back();

    uint64_t uid = 0;
    if (uidStr.empty() || serverKey.empty() || !ParseUint(uidStr, 0, uid) || uid == 0) {
        enabled = false;
        Log("=== LogBridge INIT ===");
        Log("DISABLED: need env WAVES_SERVER_UID and WAVES_SERVER_KEY. "
            "WAVES_SERVER_UID='" + uidStr + "' keyLen=" + std::to_string(serverKey.size()));
        return false;
    }

    serverUid = uid;
    enabled = true;
    Log("=== LogBridge INIT ===");
    Log("ENABLED serverUid=" + std::to_string(serverUid) +
        " keyLen=" + std::to_string(serverKey.size()) +
        " url=" + bridgeUrl + "/rcmd verbose=" + (verbose ? "1" : "0"));
    return true;
}

bool logreader::LogBridge::Enabled() {
    return enabled;
}

void logreader::LogBridge::ProcessLine(const char* text) {
    if (text == nullptr) return;
    std::string line(text);

    // Диагностика: по WAVES_BRIDGE_VERBOSE=1 пишем в лог вообще все перехваченные строки,
    // чтобы убедиться, что хук видит строки [EXECUTE ...] и Players Statuses.
    if (verbose)
        Log("RAW: " + line);

    // Порядок проверок от самого специфичного к общему.
    if (line.find("[EXECUTE ") != std::string::npos) {
        HandleExecute(line);
        return;
    }
    // Новый дамп ростера — карту пересобираем с нуля, чтобы не тащить ушедших игроков.
    if (line.find("Players Statuses") != std::string::npos) {
        std::lock_guard<std::mutex> lock(mapMutex);
        playerToUid.clear();
        Log("roster: cleared (Players Statuses dump)");
        return;
    }
    // Строка статуса игрока: "player  0    ник, status Active, uid:18@live, ..."
    if (line.find("uid:") != std::string::npos && line.find("player") != std::string::npos) {
        HandlePlayerStatus(line);
        return;
    }
}

// "player  0    юрий, n3k, status Active, uid:18@live, party:0, ..."
// Индекс игрока — число сразу после слова "player"; uid — число после "uid:".
void logreader::LogBridge::HandlePlayerStatus(const std::string& line) {
    // индекс игрока: слово "player", за которым (через пробелы) идёт цифра.
    // Это отсекает "joined the game as player.", "spawn player in team", "player_leave_battle".
    size_t ppos = line.find("player");
    if (ppos == std::string::npos) return;
    size_t after = ppos + 6; // strlen("player")
    // сразу после "player" должен быть пробел (не '_' и не '.')
    if (after >= line.size() || !std::isspace((unsigned char)line[after])) return;

    uint64_t playerIdx = 0;
    if (!ParseUint(line, after, playerIdx)) return;

    size_t upos = line.find("uid:");
    if (upos == std::string::npos) return;
    uint64_t uid = 0;
    if (!ParseUint(line, upos + 4 /*strlen("uid:")*/, uid) || uid == 0) return;

    {
        std::lock_guard<std::mutex> lock(mapMutex);
        playerToUid[(int)playerIdx] = uid;
    }
    Log("roster: player[" + std::to_string(playerIdx) + "] -> uid " + std::to_string(uid));
}

// "[EXECUTE client 0] somecommand" — по индексу игрока (Players Statuses)
// "[EXECUTE uid 18] somecommand"    — напрямую по uid
void logreader::LogBridge::HandleExecute(const std::string& line) {
    size_t p = line.find("[EXECUTE ");
    if (p == std::string::npos) return;
    p += 9; // strlen("[EXECUTE ")

    bool byClient;
    if (line.compare(p, 7, "client ") == 0) { byClient = true;  p += 7; }
    else if (line.compare(p, 4, "uid ") == 0) { byClient = false; p += 4; }
    else { Log("EXECUTE: bad target keyword (need 'client N' or 'uid N'): " + line); return; }

    uint64_t num = 0;
    size_t afterNum = 0;
    if (!ParseUint(line, p, num, &afterNum)) { Log("EXECUTE: no number after target: " + line); return; }

    // ожидаем ']' после числа, затем сама команда
    size_t rb = line.find(']', afterNum);
    if (rb == std::string::npos) { Log("EXECUTE: missing ']': " + line); return; }

    std::string cmd = line.substr(rb + 1);
    // тримим пробелы по краям
    size_t s = cmd.find_first_not_of(" \t\r\n");
    size_t e = cmd.find_last_not_of(" \t\r\n");
    if (s == std::string::npos) { Log("EXECUTE: empty command: " + line); return; }
    cmd = cmd.substr(s, e - s + 1);
    if (cmd.empty()) { Log("EXECUTE: empty command: " + line); return; }

    uint64_t uid = 0;
    if (byClient) {
        std::string known;
        std::lock_guard<std::mutex> lock(mapMutex);
        auto it = playerToUid.find((int)num);
        if (it == playerToUid.end()) {
            for (auto& kv : playerToUid)
                known += std::to_string(kv.first) + "->" + std::to_string(kv.second) + " ";
            Log("EXECUTE: client " + std::to_string(num) + " NOT in roster. known: [" + known + "] cmd='" + cmd + "'");
            return; // нет игрока с таким индексом в текущем ростере
        }
        uid = it->second;
    } else {
        uid = num;
    }
    if (uid == 0) return;

    Log("EXECUTE: " + std::string(byClient ? "client " : "uid ") + std::to_string(num) +
        " -> uid " + std::to_string(uid) + " cmd='" + cmd + "' => sending");
    SendRcmd(uid, cmd);
}

void logreader::LogBridge::SendRcmd(uint64_t uid, const std::string& cmd) {
    // Копируем нужные значения, чтобы поток жил независимо от статиков.
    uint64_t sUid = serverUid;
    std::string key = serverKey;
    std::string url = bridgeUrl + "/rcmd";

    std::thread([sUid, key, url, uid, cmd]() {
        try {
            nlohmann::json body;
            body["serverUid"] = sUid;
            body["key"] = key;
            body["cmd"] = cmd;
            body["uids"] = nlohmann::json::array({ uid });

            Log("HTTP POST " + url + " (serverUid=" + std::to_string(sUid) +
                " uid=" + std::to_string(uid) + " cmd='" + cmd + "')");
            std::string resp = curlik::postJsonRequest(url, body.dump());
            // curlik возвращает "{}" при сетевой ошибке — по ответу видно всё:
            // {"ok":true,...} успех, {"err":"unauthorized"} не тот ключ/не доверенный,
            // "{}" мост недоступен/не ответил.
            Log("HTTP resp <= " + resp);
        }
        catch (const std::exception& ex) {
            Log(std::string("HTTP exception: ") + ex.what());
        }
        catch (...) {
            Log("HTTP exception: unknown");
        }
    }).detach();
}
