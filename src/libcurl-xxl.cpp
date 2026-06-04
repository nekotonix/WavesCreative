#include "libcurl-xxl.h"
// Типы данных (на основе IDA лога)
typedef __int64(__fastcall* t_curl_multi_setopt)(void*, int, void*);
typedef __int64(__fastcall* t_curl_global_init_mem)(long, void*, void*, void*, void*, void*);
typedef const char* (__fastcall* t_curl_easy_strerror)(int);
typedef void* (__fastcall* t_curl_multi_init)(void);
typedef __int64(__fastcall* t_curl_multi_perform)(void*, int*);
typedef void* (__fastcall* t_curl_multi_info_read)(void*, int*);
typedef void(__fastcall* t_curl_easy_cleanup)(void*);
typedef __int64(__fastcall* t_curl_easy_perform)(void*);
typedef __int64(__fastcall* t_curl_multi_add_handle)(void*, void*);
typedef void* (__fastcall* t_curl_slist_append)(void*, const char*);
typedef __int64(__fastcall* t_curl_easy_setopt)(void*, int, void*);
typedef void* (__fastcall* t_curl_easy_init)(void);
typedef __int64(__fastcall* t_curl_multi_remove_handle)(void*, void*);
typedef void(__fastcall* t_curl_slist_free_all)(void*);
typedef __int64(__fastcall* t_curl_easy_getinfo)(void*, int, void*);
typedef void(__fastcall* t_curl_global_cleanup)(void);
typedef void(__fastcall* t_curl_formfree)(void*);
typedef __int64(__fastcall* t_curl_multi_cleanup)(void*);

// Глобальные переменные для адресов
HMODULE hCurlDll = nullptr;

t_curl_multi_setopt          p_curl_multi_setopt = nullptr;
t_curl_global_init_mem       p_curl_global_init_mem = nullptr;
t_curl_easy_strerror         p_curl_easy_strerror = nullptr;
t_curl_multi_init            p_curl_multi_init = nullptr;
t_curl_multi_perform         p_curl_multi_perform = nullptr;
t_curl_multi_info_read       p_curl_multi_info_read = nullptr;
t_curl_easy_cleanup          p_curl_easy_cleanup = nullptr;
t_curl_easy_perform          p_curl_easy_perform = nullptr;
t_curl_multi_add_handle      p_curl_multi_add_handle = nullptr;
t_curl_slist_append          p_curl_slist_append = nullptr;
t_curl_easy_setopt           p_curl_easy_setopt = nullptr;
t_curl_easy_init             p_curl_easy_init = nullptr;
t_curl_multi_remove_handle   p_curl_multi_remove_handle = nullptr;
t_curl_slist_free_all        p_curl_slist_free_all = nullptr;
t_curl_easy_getinfo          p_curl_easy_getinfo = nullptr;
t_curl_global_cleanup        p_curl_global_cleanup = nullptr;
t_curl_formfree              p_curl_formfree = nullptr;
t_curl_multi_cleanup         p_curl_multi_cleanup = nullptr;

void InitProxy() {
    if (hCurlDll) return;

    hCurlDll = LoadLibraryA("libcurl_x64.dll"); // Переименуй оригинал в это имя
    if (!hCurlDll) {
        MessageBoxA(NULL, "Could not load libcurl!", "Error", MB_ICONERROR);
        return;
    }

    p_curl_multi_setopt = (t_curl_multi_setopt)GetProcAddress(hCurlDll, "curl_multi_setopt");
    p_curl_global_init_mem = (t_curl_global_init_mem)GetProcAddress(hCurlDll, "curl_global_init_mem");
    p_curl_easy_strerror = (t_curl_easy_strerror)GetProcAddress(hCurlDll, "curl_easy_strerror");
    p_curl_multi_init = (t_curl_multi_init)GetProcAddress(hCurlDll, "curl_multi_init");
    p_curl_multi_perform = (t_curl_multi_perform)GetProcAddress(hCurlDll, "curl_multi_perform");
    p_curl_multi_info_read = (t_curl_multi_info_read)GetProcAddress(hCurlDll, "curl_multi_info_read");
    p_curl_easy_cleanup = (t_curl_easy_cleanup)GetProcAddress(hCurlDll, "curl_easy_cleanup");
    p_curl_easy_perform = (t_curl_easy_perform)GetProcAddress(hCurlDll, "curl_easy_perform");
    p_curl_multi_add_handle = (t_curl_multi_add_handle)GetProcAddress(hCurlDll, "curl_multi_add_handle");
    p_curl_slist_append = (t_curl_slist_append)GetProcAddress(hCurlDll, "curl_slist_append");
    p_curl_easy_setopt = (t_curl_easy_setopt)GetProcAddress(hCurlDll, "curl_easy_setopt");
    p_curl_easy_init = (t_curl_easy_init)GetProcAddress(hCurlDll, "curl_easy_init");
    p_curl_multi_remove_handle = (t_curl_multi_remove_handle)GetProcAddress(hCurlDll, "curl_multi_remove_handle");
    p_curl_slist_free_all = (t_curl_slist_free_all)GetProcAddress(hCurlDll, "curl_slist_free_all");
    p_curl_easy_getinfo = (t_curl_easy_getinfo)GetProcAddress(hCurlDll, "curl_easy_getinfo");
    p_curl_global_cleanup = (t_curl_global_cleanup)GetProcAddress(hCurlDll, "curl_global_cleanup");
    p_curl_formfree = (t_curl_formfree)GetProcAddress(hCurlDll, "curl_formfree");
    p_curl_multi_cleanup = (t_curl_multi_cleanup)GetProcAddress(hCurlDll, "curl_multi_cleanup");
}

extern "C" {
    __declspec(dllexport) __int64 curl_multi_setopt(void* multi_handle, int option, void* parameter) {
        ENSURE_INIT();
        return p_curl_multi_setopt(multi_handle, option, parameter);
    }

    __declspec(dllexport) __int64 curl_global_init_mem(long flags, void* m, void* f, void* r, void* c, void* a) {
        ENSURE_INIT();
        return p_curl_global_init_mem(flags, m, f, r, c, a);
    }

    __declspec(dllexport) const char* curl_easy_strerror(int code) {
        ENSURE_INIT();
        return p_curl_easy_strerror(code);
    }

    __declspec(dllexport) void* curl_multi_init() {
        ENSURE_INIT();
        return p_curl_multi_init();
    }

    __declspec(dllexport) __int64 curl_multi_perform(void* multi_handle, int* running_handles) {
        ENSURE_INIT();
        return p_curl_multi_perform(multi_handle, running_handles);
    }

    __declspec(dllexport) void* curl_multi_info_read(void* multi_handle, int* msgs_in_queue) {
        ENSURE_INIT();
        return p_curl_multi_info_read(multi_handle, msgs_in_queue);
    }

    __declspec(dllexport) void curl_easy_cleanup(void* handle) {
        ENSURE_INIT();
        p_curl_easy_cleanup(handle);
    }

    __declspec(dllexport) __int64 curl_easy_perform(void* handle) {
        ENSURE_INIT();
        return p_curl_easy_perform(handle);
    }

    __declspec(dllexport) __int64 curl_multi_add_handle(void* multi_handle, void* curl_handle) {
        ENSURE_INIT();
        return p_curl_multi_add_handle(multi_handle, curl_handle);
    }

    __declspec(dllexport) void* curl_slist_append(void* list, const char* data) {
        ENSURE_INIT();
        return p_curl_slist_append(list, data);
    }
    
    __declspec(dllexport) __int64 curl_easy_setopt(void* handle, int option, void* parameter) {
        ENSURE_INIT();
        std::unordered_map<std::string, std::string> UrlRedirects = {
            {"auth.gaijinent.com/login.php", CustomAuthUrl},
            {"serverlist", CustomServerListUrl},
            {"login-window", CustomNewsUrl},
            {"gaijinent", ""},
            {"gaijin.net", ""},
        };
        if (option == 10002 && parameter != nullptr) {
            const char* url = (const char*)parameter;
            for (const auto& [pattern, replacement] : UrlRedirects) {
                if (strstr(url, pattern.c_str())) {
                    parameter = (void*)replacement.c_str();
                    break; // Нашли первое совпадение — подменили и выходим из цикла
                }
            }
#ifdef wincmd
            // Теперь это безопасно, так как мы точно внутри блока CURLOPT_URL
            std::cout << "[Waves::Curl::Hook] Call: " << (const char*)parameter << std::endl;
#endif
        }

        return p_curl_easy_setopt(handle, option, parameter);
    }

    __declspec(dllexport) void* curl_easy_init() {
        ENSURE_INIT();
        return p_curl_easy_init();
    }

    __declspec(dllexport) __int64 curl_multi_remove_handle(void* multi_handle, void* curl_handle) {
        ENSURE_INIT();
        return p_curl_multi_remove_handle(multi_handle, curl_handle);
    }

    __declspec(dllexport) void curl_slist_free_all(void* list) {
        ENSURE_INIT();
        p_curl_slist_free_all(list);
    }

    __declspec(dllexport) __int64 curl_easy_getinfo(void* handle, int info, void* parameter) {
        ENSURE_INIT();
        return p_curl_easy_getinfo(handle, info, parameter);
    }

    __declspec(dllexport) void curl_global_cleanup() {
        ENSURE_INIT();
        p_curl_global_cleanup();
    }

    __declspec(dllexport) void curl_formfree(void* form) {
        ENSURE_INIT();
        p_curl_formfree(form);
    }

    __declspec(dllexport) __int64 curl_multi_cleanup(void* multi_handle) {
        ENSURE_INIT();
        return p_curl_multi_cleanup(multi_handle);
    }
}