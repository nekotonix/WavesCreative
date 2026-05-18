#include "curlik.h"
#include <thread>


static size_t curlik::WriteCallback(void* contents, size_t size, size_t nmemb, std::string* data) {
    size_t total_size = size * nmemb;
    data->append((char*)contents, total_size);
    return total_size;
}
std::string curlik::postRequest(const std::string& url, const std::string& postData) {
    std::string response;
    CURL* curl = nullptr;
    CURLcode res = CURLE_OK;
    int attempts = 0;
    const int max_attempts = 16;
    //MessageBoxA(NULL,reqAdd.c_str(),"ipaddr",MB_OK);
    while (attempts < max_attempts) {
        curl = curl_easy_init();
        if (!curl) {
            attempts++;
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);     // 5 секунд на подключение
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);           // 15 секунд на выполнение
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, postData.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, postData.size());
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curlik::WriteCallback);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);

        res = curl_easy_perform(curl);
        curl_easy_cleanup(curl);

        if (res == CURLE_OK) {
            return response;
        }

        attempts++;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    if (attempts < max_attempts)
    {
        MessageBoxA(NULL, "Waves cant do api call. Some features may not work", "Waves::ERROR", MB_OK);
    }
    return "{}";
}

std::string curlik::getRequest(const std::string& url) {
    std::string response;
    CURL* curl = nullptr;
    CURLcode res = CURLE_OK;
    int attempts = 0;
    const int max_attempts = 16;

    while (attempts < max_attempts) {
        curl = curl_easy_init();
        if (!curl) {
            attempts++;
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);

        // === НАСТРОЙКИ ДЛЯ ПОЧИНКИ HTTPS И GIT ===

        // 1. Отключаем проверку SSL (если у libcurl нет встроенной базы сертификатов)
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);

        // 2. Разрешаем libcurl переходить по редиректам (Git часто перенаправляет Raw-ссылки)
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);

        // 3. Добавляем User-Agent (некоторые сервера и Cloudflare банят пустые запросы от libcurl)
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "Mozilla/5.0 (Windows NT 10.0; Win64; x64) Waves/1.0");

        // =========================================

        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curlik::WriteCallback);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);

        res = curl_easy_perform(curl);
        curl_easy_cleanup(curl);

        if (res == CURLE_OK) {
            return response;
        }

        attempts++;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    MessageBoxA(NULL, "Waves cant do api call (GET). Some features may not work", "Waves::ERROR", MB_OK);
    return "";
}

static size_t write_data(void* ptr, size_t size, size_t nmemb, void* stream) {
    size_t written = fwrite(ptr, size, nmemb, (FILE*)stream);
    return written;
}

bool curlik::download_file(const std::string& url, const std::string& output_path) {
    // Извлекаем базовый URL без параметров
    std::string base_url = url;
    std::string url_params;

    size_t question_pos = url.find('?');
    if (question_pos != std::string::npos) {
        base_url = url.substr(0, question_pos);
        url_params = url.substr(question_pos + 1);
    }

    // Объединяем параметры из URL с POST-данными
    std::string full_post_data;
    if (!url_params.empty()) {
        full_post_data = url_params;
    }
    else {
        full_post_data = "";
    }

    // Остальной код аналогичен варианту 1, но используем base_url и full_post_data
    std::filesystem::path path(output_path);
    std::filesystem::path dir = path.parent_path();

    if (!dir.empty()) {
        try {
            std::filesystem::create_directories(dir);
        }
        catch (...) {
            return false;
        }
    }

    if (!dir.empty() && !std::filesystem::exists(dir)) {
        return false;
    }

    FILE* fp = fopen(output_path.c_str(), "wb");
    if (!fp) {
        return false;
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        fclose(fp);
        return false;
    }

    // Используем базовый URL без параметров
    curl_easy_setopt(curl, CURLOPT_URL, base_url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_data);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, fp);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "libcurl-agent/1.0");

    // Всегда используем POST, если есть данные
    if (!full_post_data.empty()) {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, full_post_data.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, full_post_data.length());

        struct curl_slist* headers = nullptr;
        headers = curl_slist_append(headers, "Content-Type: application/x-www-form-urlencoded");
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    }

    // ... остальной код без изменений
    CURLcode res = curl_easy_perform(curl);
    fclose(fp);

    if (!full_post_data.empty()) {
        struct curl_slist* headers = nullptr;
        if (headers) {
            curl_slist_free_all(headers);
        }
    }

    long response_code = 0;
    if (res == CURLE_OK) {
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response_code);
    }

    curl_easy_cleanup(curl);

    if (res != CURLE_OK || response_code != 200) {
        remove(output_path.c_str());
        return false;
    }

    return true;
}