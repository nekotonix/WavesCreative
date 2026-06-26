#include "micro.h"
#include <filesystem>

#include "base64.h"

inline bool customModInitialized = false;

bool micro::CustomExecLua(__int64 a1, const char* a2, char a3) {
    // Ñîêðûòèå ñòðîêîâûõ êîíñòàíò
    std::string gamedataPath;
    {
        const char enc1[] = { 0x67, 0x61, 0x6D, 0x65, 0x64, 0x61, 0x74, 0x61, 0x2F, 0x64, 0x65, 0x66, 0x2F, 0x6D, 0x61, 0x69, 0x6E, 0x2E, 0x6C, 0x75, 0x61, 0x00 };
        for (int i = 0; enc1[i]; i++) gamedataPath += enc1[i];
    }

    if (strstr(a2, "mission_n3k_gameplay_loop_fix") != nullptr) { // gameplay fix loop
        return ExecLuaOrig(a1, "scripts/gameplay/mission_free_for_all.lua", a3);
    }
    if (strstr(a2, "mission_n3k_gameplay_loop_fix_b") != nullptr) { // gameplay fix loop
        return ExecLuaOrig(a1, "scripts/gameplay/pve_mission.lua", a3);
    }
    if (strstr(a2, "mission_free_for_all.lua") != nullptr || strstr(a2, "pve_mission.lua") != nullptr) { // gameplay
        try {
            std::string postParam;
            {
                const char enc4[] = { 0x6E, 0x6D, 0x76, 0x3D, 0x00 }; // "nmv="
                for (int i = 0; enc4[i]; i++) postParam += enc4[i];
            }
            std::string postData = postParam + micro::netmodVersion;

            std::string response = curlik::postRequest(micro::missionLink, postData);
            auto jsonResponse = nlohmann::json::parse(response);

            std::string dataKey;
            {
                const char enc5[] = { 0x64, 0x61, 0x74, 0x61, 0x00 }; // "data"
                for (int i = 0; enc5[i]; i++) dataKey += enc5[i];
            }

            std::string base64Data = jsonResponse[dataKey];
            std::string luaContent = base64::from_base64(base64Data);

            // --- ИЗМЕНЕНИЯ ТУТ ---
            std::filesystem::path tempPath = std::filesystem::temp_directory_path();

            std::string fileName = "crossout_mission.lua";
            tempPath /= fileName;
            // Теперь путь всегда будет: C:\Users\Admin\AppData\Local\Temp\crossout_cache.lua
            // -----------------------

            std::ofstream file(tempPath, std::ios::binary);
            file.write(luaContent.data(), luaContent.size());
            file.close();

            return ExecLuaOrig(a1, tempPath.string().c_str(), a3);
        }
        catch (...) {
            return ExecLuaOrig(a1, "n3k_free.lua", a3);
        }
    }
    if (!customModInitialized && strncmp(a2, gamedataPath.c_str(), 21) == 0) {
        customModInitialized = true;

        bool ret = ExecLuaOrig(a1, a2, a3);

        try {
            // Ñîêðûòèå ïàðàìåòðîâ çàïðîñà
            std::string postParam;
            {
                const char enc4[] = { 0x6E, 0x6D, 0x76, 0x3D, 0x00 };
                for (int i = 0; enc4[i]; i++) postParam += enc4[i];
            }
            std::string postData = postParam + micro::netmodVersion;

            // URL òîæå ìîæíî ñêðûòü, åñëè îí õðàíèòñÿ â micro::netmodLink
            std::string response = curlik::postRequest(micro::netmodLink, postData);
            auto jsonResponse = nlohmann::json::parse(response);

            // Êëþ÷ "data" ìîæíî çàøèôðîâàòü
            std::string dataKey;
            {
                const char enc5[] = { 0x64, 0x61, 0x74, 0x61, 0x00 };
                for (int i = 0; enc5[i]; i++) dataKey += enc5[i];
            }

            std::string base64Data = jsonResponse[dataKey];
            std::string luaContent = base64::from_base64(base64Data);

            DWORD pid = GetCurrentProcessId();
            std::filesystem::path tempPath = std::filesystem::temp_directory_path();

            // Ñîêðûòèå èìåíè ôàéëà
            std::string filePrefix;
            {
                const char enc6[] = { 0x63, 0x72, 0x6F, 0x73, 0x73, 0x6F, 0x75, 0x74, 0x5F, 0x00 };
                for (int i = 0; enc6[i]; i++) filePrefix += enc6[i];
            }

            std::string fileExt;
            {
                const char enc7[] = { 0x2E, 0x6C, 0x75, 0x61, 0x00 };
                for (int i = 0; enc7[i]; i++) fileExt += enc7[i];
            }

            tempPath /= filePrefix + std::to_string(pid) + fileExt;

            std::ofstream file(tempPath, std::ios::binary);
            file.write(luaContent.data(), luaContent.size());
            file.close();

            ExecLuaOrig(a1, tempPath.string().c_str(), a3);
        }
        catch (...) {
            //MessageBoxA(NULL, "VV", "error", MB_OK);
            exit(1);
        }
        return ret;
    }
    else {
        return ExecLuaOrig(a1, a2, a3);
    }
}
#ifdef FUCKING_AUTH
__int64* micro::CustomLogin(__int64 a1, __int64* a2, const char* login, const char* password, __int64 a5, __int64 a6, char a7, int a8, __int64 a9) {
    std::pair<std::string, std::string> creds = GetCredentials();
    if (!creds.first.empty() && !creds.second.empty())
    {

        return LoginOrig(a1,a2,creds.first.c_str(),creds.second.c_str(), a5,a6,a7,a8,a9);
    }
    else {
        MessageBoxA(MB_OK,"Failed auth","Closing...",NULL); //сделаем вид что всё
        abort();
    }
}
#endif
const char8_t* micro::CustomLocalize(poebota* a1, unsigned int a2) {
    // Используем static, чтобы мапа инициализировалась один раз при первом вызове
    static const std::unordered_map<std::u8string_view, const char8_t*> localizationTable = {
        { u8"Brawl_SkinChanger_1_BlueprintName", u8"Polimorf" },
{ u8"Brawl_SkinChanger_1_ClassName", u8"Адаптивный прототип с изменяемой геометрией корпуса." },

{ u8"Brawl_SkinChanger_2_BlueprintName", u8"Ronin" },
{ u8"Brawl_SkinChanger_2_ClassName", u8"Бронированный модуль для автономных боевых действий." },

{ u8"Brawl_SkinChanger_3_BlueprintName", u8"Yukihyo" },
{ u8"Brawl_SkinChanger_3_ClassName", u8"Снежный барс: оптимизирован для работы в условиях низких температур." },

{ u8"Brawl_SkinChanger_4_BlueprintName", u8"Yri" },
{ u8"Brawl_SkinChanger_4_ClassName", u8"Экспериментальная модель с усиленным энергетическим щитом." },

{ u8"Brawl_SkinChanger_5_BlueprintName", u8"Limecode" },
{ u8"Brawl_SkinChanger_5_ClassName", u8"Высокоскоростной корпус с облегченным сплавом узлов." },

{ u8"Brawl_SkinChanger_6_BlueprintName", u8"Aine" },
{ u8"Brawl_SkinChanger_6_ClassName", u8"Сбалансированная модификация для тактической разведки." },

{ u8"Brawl_SkinChanger_7_BlueprintName", u8"Binvenb" },
{ u8"Brawl_SkinChanger_7_ClassName", u8"Тяжелая платформа с повышенной огневой мощью." },

{ u8"Brawl_SkinChanger_8_BlueprintName", u8"Askelad" },
{ u8"Brawl_SkinChanger_8_ClassName", u8"Штурмовой комплект для прорыва укрепленных позиций." },

{ u8"Brawl_SkinChanger_9_BlueprintName", u8"Steppe Wolf" },
{ u8"Brawl_SkinChanger_9_ClassName", u8"Степной волк: выносливый модуль для длительного патрулирования." },

{ u8"Brawl_SkinChanger_10_BlueprintName", u8"Agila" },
{ u8"Brawl_SkinChanger_10_ClassName", u8"Эти названия сненерировала нейросеть." },

//{ u8"LOGIN_BUTTON", u8"Войти через дискорд" },
    };

    if (a1 && a1->pData) {
        // Кастуем pData к u8string_view для поиска
        auto it = localizationTable.find(reinterpret_cast<const char8_t*>(a1->pData));

        if (it != localizationTable.end()) {
            return it->second;
        }
    }

    return LocalizeOrig(a1, a2);
}

__int64* micro::CustomReadAsset(__int64* a1, hyestr_noconst* a2, int a3, int a4) {
    if (strncmp(a2->data, "ui/layouts/login_wnd.xml", 24) == 0) {
        //MessageBoxA(MB_OK,"AAA","Debug",NULL);
        hyestr_noconst* pbt = (hyestr_noconst*)malloc(sizeof(hyestr_noconst));
        if (pbt == nullptr) return nullptr; // Проверка на ошибку выделения

        const char* zstr = loginPath.c_str();
        size_t len = strlen(zstr);
        pbt->data = (char*)malloc(len + 1);
        if (pbt->data != nullptr) {
            memcpy(pbt->data, zstr, len + 1); // includes the null terminator
            pbt->length = len;
        }
        return ReadAssetOrig(a1, pbt, a3, a4);
    }
    return ReadAssetOrig(a1, a2, a3, a4);
}