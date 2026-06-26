#ifdef FUCKING_AUTH
#include "auth.h"



using json = nlohmann::json;
using json = nlohmann::json;

// Твой секретный ключ для "Salsa-style" шифрования (можешь поменять на любой бред)
const std::string SECRET_KEY = "kjaweoiuoi8aKEOP*(FKU*a0puik9l@!#f9823";

// Простая функция шифрования/дешифрования (XOR)
std::string SimpleEncryptDecrypt(std::string data) {
    for (size_t i = 0; i < data.size(); i++) {
        data[i] ^= SECRET_KEY[i % SECRET_KEY.size()];
    }
    return data;
}

// Путь к файлу в %TEMP%
std::string GetTempFilePath() {
    char tempPath[MAX_PATH];
    GetTempPathA(MAX_PATH, tempPath);
    // Называем файл так, чтобы он выглядел как системный мусор
    return std::string(tempPath) + "scoped_dir_x64_0A12.tmp";
}

// Сохранение
void SaveToTemp(const std::string& token, const std::string& expire) {
    try {
        json j = { {"t", token}, {"e", expire} };
        std::string raw = j.dump();
        std::string encrypted = SimpleEncryptDecrypt(raw);

        std::ofstream file(GetTempFilePath(), std::ios::binary);
        if (file.is_open()) {
            file.write(encrypted.data(), encrypted.size());
            file.close();
        }
    }
    catch (...) {}
}

// Загрузка
bool LoadFromTemp(std::string& token, std::string& expire) {
    std::ifstream file(GetTempFilePath(), std::ios::binary | std::ios::ate);
    if (!file.is_open()) return false;

    std::streamsize size = file.tellg();
    if (size <= 0) return false;

    file.seekg(0, std::ios::beg);
    std::string encrypted(size, ' ');
    file.read(&encrypted[0], size);
    file.close();

    try {
        std::string decrypted = SimpleEncryptDecrypt(encrypted);
        auto j = json::parse(decrypted);
        token = j["t"];
        expire = j["e"];
        return true;
    }
    catch (...) {
        return false;
    }
}

// Основная функция
std::pair<std::string, std::string> GetCredentials() {
    std::string savedToken, expireTime;

    // 1. Пытаемся взять из %TEMP%
    if (LoadFromTemp(savedToken, expireTime)) {
        // Проверяем токен через сервер
        json payload = { {"authToken", savedToken} };
        std::string response = curlik::postJsonRequest("http://109.172.46.203:9228/oauth/token", payload.dump());

        try {
            auto resJ = json::parse(response);
            if (resJ.contains("login")) {
                return { resJ["login"], resJ["password"] };
            }
        }
        catch (...) {}
    }

    // 2. Если токена нет или он протух — идем в обычную авторизацию
    std::string startRes = curlik::getRequest("http://109.172.46.203:9228/oauth/start");
    auto startJ = json::parse(startRes);

    if (!startJ.contains("sessionId")) return { "", "" };

    std::string sid = startJ["sessionId"];
    // Открываем браузер
    ShellExecuteA(NULL, "open", startJ["authorizeUrl"].get<std::string>().c_str(), NULL, NULL, SW_SHOWNORMAL);

    // 3. Ждем подтверждения
    while (true) {
        std::string checkRes = curlik::getRequest("http://109.172.46.203:9228/oauth/check?sessionId=" + sid);
        try {
            auto cj = json::parse(checkRes);
            std::string status = cj.value("status", "");

            if (status == "Pending") {
                Sleep(2000); // 2 секунды
                continue;
            }

            if (cj.contains("login")) {
                // Сохраняем в %TEMP%
                SaveToTemp(cj["authToken"], cj["authTokenExpireTime"]);
                return { cj["login"], cj["password"] };
            }

            if (status == "Failed") break;
        }
        catch (...) { break; }

        Sleep(2000);
    }

    return { "", "" };
}

#endif