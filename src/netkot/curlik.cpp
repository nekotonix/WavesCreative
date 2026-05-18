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

    //MessageBoxA(NULL, url.c_str(),"ipaddr",MB_OK);
    while (attempts < max_attempts) {
        curl = curl_easy_init();
        if (!curl) {
            attempts++;
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }

        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);     // 5 ñåêóíä íà ïîäêëþ÷åíèå
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);           // 15 ñåêóíä íà âûïîëíåíèå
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
        //MessageBoxA(NULL, "mhatt", "error", MB_OK);
        exit(1);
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

        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);     // 5 секунд на подключение
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);           // 15 секунд на выполнение
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

        // Устанавливаем URL. Параметры (например, ?sessionId=xxx) уже должны быть частью строки url
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());

        // Явно указываем, что это GET-запрос (хотя для нового curl хэндла это дефолт)
        curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);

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

    // Если все попытки исчерпаны, возвращаем пустой JSON
    return "{}";
}


static size_t write_data(void* ptr, size_t size, size_t nmemb, void* stream) {
    size_t written = fwrite(ptr, size, nmemb, (FILE*)stream);
    return written;
}

std::string curlik::postJsonRequest(const std::string& url, const std::string& jsonData) {
    std::string response;
    CURL* curl = curl_easy_init();
    if (!curl) return "{}";

    struct curl_slist* headers = NULL;
    headers = curl_slist_append(headers, "Content-Type: application/json");

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, jsonData.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers); // Устанавливаем заголовки

    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curlik::WriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);

    CURLcode res = curl_easy_perform(curl);

    curl_slist_free_all(headers); // Очищаем список заголовков
    curl_easy_cleanup(curl);

    return (res == CURLE_OK) ? response : "{}";
}
