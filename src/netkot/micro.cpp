#include "micro.h"
#include <filesystem>
#include <list>
#include <cstring>   // strlen/strstr (MSVC pulled these in transitively)
#include "memoryController.h"
#include "../util/wavesdiag.h"

void ReplaceStringInBuffer(char* buffer, size_t buffer_size, int current_length,
    const char* search, const char* replace) {
    char* pos = buffer;
    size_t search_len = strlen(search);
    size_t replace_len = strlen(replace);

    while ((pos = strstr(pos, search)) != nullptr) {
        size_t current_pos = pos - buffer;
        size_t tail_len = strlen(pos + search_len);

        if (current_pos + replace_len + tail_len >= buffer_size) {
            break;
        }
        memmove(pos + replace_len, pos + search_len, tail_len + 1);
        memcpy(pos, replace, replace_len);
        pos += replace_len;
        current_length = current_length - search_len + replace_len;
    }
}

void micro::ReplaceProtoKey(char* key) {
    //size_t key_len = strnlen(key, 32); // Проверяем длину без учета терминатора
    if (!key)
    {
        MessageBoxA(nullptr, "pkey is null", "Waves::Err", MB_OK);
        return;
    }
    //if (key_len != 32) { //[ 5 ] в 32 байтах может встретиться \x00
    //    MessageBoxA(nullptr, "wrong pkey length (32)", "Waves::Err", MB_OK);
    //    return;
    //}
    if (!xocore::vProtoKey)
    {
        MessageBoxA(nullptr, "wrong sig", "Waves::Err", MB_OK);
        return;
    }
    try {
        DWORD oldProtect;
        VirtualProtect(xocore::vProtoKey, 32, PAGE_READWRITE, &oldProtect);
        memcpy_s(xocore::vProtoKey, 32, key, 32);
        VirtualProtect(xocore::vProtoKey, 32, oldProtect, &oldProtect);
    }
    catch (...) {
        MessageBoxA(nullptr, "Your game will crash NOW. Because you have WRONG PROTO key.", "Waves::Err", MB_OK);
        abort();
    }
}
void micro::ReplaceRakKey(char* publicKey, char* privateKey) {
    //size_t key_len = strnlen(key, 96); // Проверяем длину без учета терминатора
    if (!publicKey || !privateKey)
    {
        MessageBoxA(nullptr, "rkey", "Waves::Err", MB_OK);
        return;
    }
    //if (key_len != 96) { //[ 4 ] в 96 байтах может встретиться \x00
    //    MessageBoxA(nullptr, "wrong rkey len (96)", "Waves::Err", MB_OK);
    //    return;
    //}
    if (xocore::vRakNetKeyPublic==nullptr || xocore::vRakNetKeyPrivate == nullptr)
    {
        MessageBoxA(nullptr, "wrong rsig", "Waves::Err", MB_OK);
        return;
    }

    //patch public
    try {
        DWORD oldProtect;
        VirtualProtect(xocore::vRakNetKeyPublic, 64, PAGE_READWRITE, &oldProtect);
        memcpy_s(xocore::vRakNetKeyPublic, 64, publicKey, 64);
        VirtualProtect(xocore::vRakNetKeyPublic, 64, oldProtect, &oldProtect);
    }
    catch (...) {
        MessageBoxA(nullptr, "Your game will crash NOW. Because you have WRONG Rkey.", "Waves::Err", MB_OK);
        abort();
    }

    //patch private
    try {
        DWORD oldProtect;
        VirtualProtect(xocore::vRakNetKeyPrivate, 32, PAGE_READWRITE, &oldProtect);
        memcpy_s(xocore::vRakNetKeyPrivate, 32, privateKey, 32);
        VirtualProtect(xocore::vRakNetKeyPrivate, 32, oldProtect, &oldProtect);
    }
    catch (...) {
        MessageBoxA(nullptr, "Your game will crash NOW. Because you have WRONG Rkey.", "Waves::Err", MB_OK);
        abort();
    }
}

inline uintptr_t* classptr_cached = nullptr;

long long micro::CustomSpawnBot(uintptr_t* classptr, int playerscount, char isUnkn) {
    WAVES_HOOK("CustomSpawnBot");
    classptr_cached = classptr;
    return micro::SpawnBotOrig(classptr, playerscount, isUnkn);
}

void micro::SpawnBots(int count) {
    if (classptr_cached == nullptr) {
        MessageBoxA(NULL, "Gameplay not found", "Waves::Error", MB_OK);
        return;
    }

    micro::SpawnBotOrig(classptr_cached, count, 0);
}

inline bool customModInitialized = false;

std::vector<poebota_c> vcpc;

//inline bool uiEnabled = true;
/*
//Читает файл:
__int64 data[40];
xocore::fReaderCtor(data);
poebota pbt;
static char buffer[MAX_PATH_LEN];
strcpy_s(buffer, MAX_PATH_LEN, "assets/props.mxml");
pbt.data = reinterpret_cast<__int64*>(buffer);
pbt.size = strlen("assets/props.mxml");
memoryCtrl::FakeReadFile(data, &pbt, 0, 74);
char* read_content = reinterpret_cast<char*>(data[28]);
unsigned int content_size = *reinterpret_cast<unsigned int*>(reinterpret_cast<char*>(data) + 232);

if (read_content != nullptr) {
    printf("Прочитано байт: %u\n", content_size);
    printf("Содержимое: %s\n", read_content);
}
else {
    printf("Буфер пуст или файл не найден.\n");
}
xocore::fReaderDtor(data);
*/

constexpr uint32_t fnv1a_32(const char* s, size_t count) {
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < count; ++i) {
        hash ^= (uint8_t)s[i];
        hash *= 16777619u;
    }
    return hash;
}

// Регистрирует кастомные Lua C-функции (AddLocalization и т.п.) в глобальный
// Lua-стейт игры. Идемпотентна и безопасна для вызова на КАЖДОМ хукнутом чтении
// lua: один раз успешно зарегистрировала - дальше no-op; если стейт ещё не готов
// (сигнатура не разрезолвлена) - тихо повторит на следующем вызове.
//
// Раньше регистрация висела ТОЛЬКО в ветке gamedata/def/sounds.lua. Если игра
// успевала прочитать sounds.lua до установки хука на fReadLua (гонка на старте),
// ветка не срабатывала, функции не регистрировались, и knowledge_base.lua / моды
// падали с "attempt to call global 'AddLocalization' (a nil value)" -> весь
// контент сваливался в "базовый креатив". Теперь регистрируем при первом же
// хукнутом чтении lua, когда стейт готов, независимо от порядка файлов.
static std::atomic<bool> g_customFuncsRegistered{ false };
static void EnsureCustomLuaFuncs() {
    if (g_customFuncsRegistered.load()) return;
    if (!xocore::vGlobalLuaState || !xocore::fLuaAddCFunction) return; // ещё не готово - повтор на след. вызове
    try {
        xocore::lFuncDef p;
        p = { "ScriptWriteFile", "void DeleteFile( string fileName, string data )", "write specified string into file", micro::ScriptWriteFile };
        xocore::fLuaAddCFunction(xocore::vGlobalLuaState, &p);
        p = { "DeleteFile", "int DeleteFile( string fileName )", "delete file", micro::ScriptDeleteFile };
        xocore::fLuaAddCFunction(xocore::vGlobalLuaState, &p);
        p = { "AddLocalization", "void AddLocalization( string techName, string newName )", "Adds localization to any str", micro::ScriptAddLocalization };
        xocore::fLuaAddCFunction(xocore::vGlobalLuaState, &p);
        p = { "RemoveLocalization", "void RemoveLocalization( string techName )", "Remove localization from any str", micro::ScriptRemoveLocalization };
        xocore::fLuaAddCFunction(xocore::vGlobalLuaState, &p);
        p = { "DebugBreak", "void DebugBreak( void )", "Breakpoint for debug", micro::ScriptDebugBreak };
        xocore::fLuaAddCFunction(xocore::vGlobalLuaState, &p);
        g_customFuncsRegistered.store(true);
        printf("Custom lua funcs registered\n");
    }
    catch (...) {
        printf("EnsureCustomLuaFuncs failed, will retry\n");
    }
}

bool micro::CustomExecLua(__int64 a1, poebota_c* a2, char a3) {
    std::string _dbgName = std::string("CustomExecLua: ") + (a2 && a2->data ? a2->data : "<null>");
    WAVES_HOOK(_dbgName.c_str());
    if (!g_SyncCompleted.load()) {
        // Поток игры заходит сюда и безопасно циклится.
        // Он не держит Loader Lock или Heap Lock, поэтому Git не зависнет!
        while (!g_SyncCompleted.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }

    // Гарантируем, что кастомные lua-функции доступны ДО того, как их вызовут
    // knowledge_base.lua или mod.lua - независимо от порядка чтения файлов.
    EnsureCustomLuaFuncs();

    printf("Fake lua %s\n", a2->data);
    if (strncmp(a2->data, "gamedata/knowledge_base.lua", 27) == 0) {
        bool ret = ExecLuaOrig(a1, a2, a3); // Сначала выполняем оригинал

        try {
            if (luamodenabled) {
                printf("Knowledge Netmod start\n");

                std::string postData = "nmv=001";

                std::string response = curlik::getRequest(micro::knowledgeLink);

                std::string luaContent = std::move(response);

                std::filesystem::path tempPath = std::filesystem::temp_directory_path() / "knowledge_temp.lua";

                std::ofstream file(tempPath, std::ios::binary);
                if (file.is_open()) {
                    file.write(luaContent.data(), luaContent.size());
                    file.close();

                    static std::list<std::string> persistentKnowledgePaths;
                    std::string pathStr = tempPath.string();
                    persistentKnowledgePaths.push_back(std::move(pathStr));

                    static poebota_c myNewZ;
                    myNewZ.data = persistentKnowledgePaths.back().c_str();
                    myNewZ.size = persistentKnowledgePaths.back().size();

                    ExecLuaOrig(a1, &myNewZ, a3);
                    printf("Knowledge initialization complete\n");
                }
                else {
                    printf("Failed to write temp knowledge file\n");
                }
            }
        }
        catch (const std::exception& e) {
            printf("Knowledge Netmod exception: %s\n", e.what());
        }
        return ret;
    }
    else if (!customModInitialized && strncmp(a2->data, "gamedata/def/sounds.lua", 23) == 0) {
        
        
        //MessageBoxA(NULL, a2->data, "Waves::ERROR", MB_OK);
        customModInitialized = true;
        // Функции уже зарегистрированы в EnsureCustomLuaFuncs() вверху хука;
        // вызов идемпотентен и здесь лишь страхует.
        EnsureCustomLuaFuncs();
        printf("Executing custom lua\n");

        bool ret = ExecLuaOrig(a1, a2, a3); //Возможна утечка памяти :з
        printf("Orig done\n");
        //MessageBoxA(NULL, a2, "Waves::ERROR", MB_OK);
        // Каждый блок изолирован в try/catch: падение одного мода (битый файл,
        // исключение) больше не роняет весь хук и не отменяет остальные моды.
        if (luamodenabled) try {
            //MessageBoxA(NULL, luamodLink.c_str(), "Waves::ERROR", MB_OK);
            HMODULE hModule = nullptr;
            GetModuleHandleEx(
                GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                (LPCTSTR)micro::CustomExecLua,
                &hModule
            );
            char dllPath[MAX_PATH];
            GetModuleFileNameA(hModule, dllPath, MAX_PATH);
            std::filesystem::path modPath = luamodLink;
            std::ifstream fileTest(modPath);
            if (!fileTest.is_open()) {
                // Файл занят или недоступен
                std::string errorMsg = "File " + modPath.string() + " is busy. Possible you have 2 instances of this game";
                printf("%s\n",errorMsg.c_str());
            }
            else {
                fileTest.close(); // Закрываем файл, так как он доступен
                static std::list<std::string> persistentModPaths;
                std::string pathStr = modPath.string();
                persistentModPaths.push_back(std::move(pathStr));

                static poebota_c myNewZ;
                myNewZ.data = persistentModPaths.back().c_str();
                myNewZ.size = persistentModPaths.back().size();
                ExecLuaOrig(a1, &myNewZ, a3);
            }
            printf("Luamod initialized\n");
        }
        catch (...) { printf("Luamod block failed (isolated)\n"); }

        if (true) try { //stickers
            printf("Decals start\n");
            memoryCtrl::ProcessPngFilesThread();
            printf("Decals initialized\n");

            //MessageBoxA(NULL, luamodLink.c_str(), "Waves::ERROR", MB_OK);
            HMODULE hModule = nullptr;
            GetModuleHandleEx(
                GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                (LPCTSTR)micro::CustomExecLua,
                &hModule
            );

            char dllPath[MAX_PATH];
            GetModuleFileNameA(hModule, dllPath, MAX_PATH);
            std::filesystem::path modPath = decalsLuaPath;
            //MessageBoxA(NULL, modPath.string().c_str(), "Waves::ERROR", MB_OK);
            std::ifstream fileTest(modPath);
            if (!fileTest.is_open()) {
                // Файл занят или недоступен
                std::string errorMsg = "File " + modPath.string() + " is busy. Possible you have 2 instances of this game";
                printf("%s\n",errorMsg.c_str());
            }
            else {
                fileTest.close(); // Закрываем файл, так как он доступен
                static std::list<std::string> persistentDecalPaths;
                std::string pathStr = modPath.string();
                persistentDecalPaths.push_back(std::move(pathStr));
                static poebota_c myNewZ;
                myNewZ.data = persistentDecalPaths.back().c_str();
                myNewZ.size = persistentDecalPaths.back().size();
                ExecLuaOrig(a1, &myNewZ, a3);
            }
            printf("Decals initialized\n");
        }
        catch (...) { printf("Decals block failed (isolated)\n"); }

        if (true) try //propsgen
        {
            __int64 data[40];
            xocore::fReaderCtor(data);

            // ВАЖНО: убедитесь, что структура poebota совпадает с нужной (poebota_c или своя)
            poebota pbt;
            static char buffer[MAX_PATH_LEN]; // Предполагается, что MAX_PATH_LEN определен
            strcpy_s(buffer, MAX_PATH_LEN, "assets/props.mxml");
            pbt.data = reinterpret_cast<__int64*>(buffer);
            pbt.size = strlen("assets/props.mxml");

            memoryCtrl::FakeReadFile(data, &pbt, 0, 74);
            char* read_content = reinterpret_cast<char*>(data[28]);
            unsigned int content_size = *reinterpret_cast<unsigned int*>(reinterpret_cast<char*>(data) + 232);
            const char* raw_data = (const char*)read_content;
            size_t pos = 0;
            std::string generatedLua = "";

            // Защита: если props.mxml не прочитался (null / пусто), НЕ входим в
            // цикл. content_size - 6 при content_size==0 даёт ~4 млрд (unsigned)
            // и приводит к чтению по нулевому указателю -> краш.
            if (raw_data && content_size >= 7)
            while (pos < content_size - 6) { // -6 чтобы не выйти за пределы при сравнении "Model"
                // Ищем слово "Model"
                if (memcmp(&raw_data[pos], "Model", 5) == 0) {
                    // Пропускаем "Model" (5 байт)
                    size_t search_ptr = pos + 5;

                    // Движемся вперед, пока не встретим открывающую кавычку "
                    while (search_ptr < content_size && raw_data[search_ptr] != '\"') {
                        search_ptr++;
                    }

                    if (search_ptr < content_size && raw_data[search_ptr] == '\"') {
                        search_ptr++; // Пропускаем саму кавычку
                        size_t val_start = search_ptr;

                        // Ищем закрывающую кавычку
                        while (search_ptr < content_size && raw_data[search_ptr] != '\0') {
                            search_ptr++;
                        }

                        if (search_ptr < content_size) {
                            std::string modelValue(&raw_data[val_start], search_ptr - val_start);

                            // --- Дальше твоя логика формирования Lua ---
                            uint32_t hash = fnv1a_32(modelValue.c_str(), modelValue.length());

                            generatedLua += "Def[\"RC_" + std::to_string(hash) + "\"]={\n";
                            generatedLua += "class=\"XoBaseEntity\",\n";
                            generatedLua += "model=\"assets/props/" + modelValue + "\",\n";
                            generatedLua += "network_sync=true,\n";
                            generatedLua += "physics = {static=true,material=\"Metal_Base\",mass=1000}\n";
                            generatedLua += "}\n";

                            pos = search_ptr + 1;
                            continue;
                        }
                    }
                }
                pos++;
            }

            // Создаем временный файл
            DWORD pid = GetCurrentProcessId();
            std::filesystem::path propsTempPath = tempPropsPath;

            std::ofstream file(propsTempPath, std::ios::binary);
            file.write(generatedLua.data(), generatedLua.size());
            file.close();

            xocore::fReaderDtor(data);

            static std::list<std::string> persistentPropsPaths;
            std::string pathStr = propsTempPath.string();
            persistentPropsPaths.push_back(std::move(pathStr));

            static poebota_c propsZ;
            propsZ.data = persistentPropsPaths.back().c_str();
            propsZ.size = persistentPropsPaths.back().size();
            ExecLuaOrig(a1, &propsZ, a3);

            // Удаляем временный файл
            /*std::error_code ec;
            if (std::filesystem::remove(propsTempPath, ec)) {
                printf("Props temp file deleted successfully\n");
            }
            else {
                printf("Failed to delete props temp file: %s\n", ec.message().c_str());
            }*/
            printf("Props mod end\n");
        }
        catch (...) { printf("Props block failed (isolated)\n"); }

        return ret;
    }
    else {
        return ExecLuaOrig(a1, a2, a3);
    }
}

/////////////переспавн как энтити


float HexStrToFloat(const std::string& hexStr) {
    if (hexStr.empty()) return 0.0f;
    uint32_t intRep = std::stoul(hexStr, nullptr, 16);
    float f = 0.0f;
    std::memcpy(&f, &intRep, sizeof(float));
    return f;
}

Quat YPRToQuat(float yaw, float pitch, float roll) {
    //degr to rads
    yaw *= 0.0174532925f;
    pitch *= 0.0174532925f;
    roll *= 0.0174532925f;

    float cy = cosf(yaw * 0.5f);
    float sy = sinf(yaw * 0.5f);
    float cp = cosf(pitch * 0.5f);
    float sp = sinf(pitch * 0.5f);
    float cr = cosf(roll * 0.5f);
    float sr = sinf(roll * 0.5f);
    Quat q;

    //used ZYX
    q.w = cr * cp * cy + sr * sp * sy;
    q.x = sr * cp * cy - cr * sp * sy;
    q.y = cr * sp * cy + sr * cp * sy;
    q.z = cr * cp * sy - sr * sp * cy;
    return q;
}

// 3. Парсер трех hex-значений, разделенных пробелом, в Vec3
Vec3 ParseHexToVec3(const std::string& hexLine, float defaultVal = 0.0f) {
    Vec3 v{ defaultVal, defaultVal, defaultVal };
    if (hexLine.empty()) return v;

    std::istringstream iss(hexLine);
    std::string x, y, z;

    if (iss >> x) v.x = HexStrToFloat(x);
    if (iss >> y) v.y = HexStrToFloat(y);
    if (iss >> z) v.z = HexStrToFloat(z);

    return v;
}


struct CustomPropData {
    std::string Name;
    std::string PosHex;
    std::string YPRHex;
    std::string SkinName;
    std::string ScaleHex;
    std::string CollisionType;
    std::string IgnoreOccluder;
    std::string FadeGroup;
    std::string ClassID;   // GUID render-content класса из props.mxml (для round-trip в редакторе)
};

// Определена в WorldEditor.cpp. Регистрирует связь RC_<hash> -> {модель, ClassID},
// чтобы редактор при клике по переспавненному пропу знал его оригинальный путь
// модели и писал правки обратно в props.mxml (а не как RC_-деф в scene.mxml).
void WorldEditorRegisterPropModel(const std::string& rcDef, const std::string& modelName, const std::string& classID);

// Глобальный (или классовый) вектор для сбора пропсов
std::vector<CustomPropData> GExtractedProps;

// Кастомный парсер для их изменённого MXML с учетом нуль-терминаторов (\0)
std::string ExtractValueFromMXML(const char* buffer, unsigned int size, const std::string& key, size_t startOffset, size_t endOffset) {
    for (size_t i = startOffset; i < endOffset - key.length(); ++i) {
        // Ищем ключ побайтово
        if (memcmp(buffer + i, key.c_str(), key.length()) == 0) {
            size_t j = i + key.length();

            // Ищем первую открывающую кавычку
            while (j < endOffset && buffer[j] != '"') {
                j++;
            }

            if (j < endOffset && buffer[j] == '"') {
                j++; // Пропускаем кавычку
                size_t valStart = j;

                // Ищем закрывающую кавычку
                while (j < endOffset && buffer[j] != '\0') {
                    j++;
                }

                if (j < endOffset) {
                    return std::string(buffer + valStart, j - valStart);
                }
            }
        }
    }
    return "";
}

// Определена в WorldEditor.cpp: просит редактор сбросить список объектов при
// смене карты (сам сброс происходит на потоке оверлея, тут только флаг).
void WorldEditorRequestSceneReset();

// Твой хук
__int64 micro::CustomReadScene(__int64 a1, __int64 a2, __m128* a3) {
    WAVES_HOOK("CustomReadScene");
    // диагностика: в этом контексте нативный спавн работает — важно знать поток
    printf("[readscene] tid=%lu\n", GetCurrentThreadId());

    // смена карты: старые entity редактора уже мертвы — чистим его иерархию,
    // иначе тронутые объекты (RC_-пропсы, копии) висят в списке следующей карты
    WorldEditorRequestSceneReset();

    if (!EditorV2Enabled) {
        return ReadSceneOrig(a1, a2, a3);
    }

    uintptr_t basePtr = *(uintptr_t*)xocore::vReplayManager; // читаем сам qword
    int value = *(int*)(basePtr + 189 * 4);                  // +756 байт

    if (value == 2)
    {
        return NULL;
    }
    printf("REPLAY IS: %d\n", value);

    __int64 paths_array = *reinterpret_cast<__int64*>(a2);
    unsigned int count = *reinterpret_cast<unsigned int*>(a2 + 8);

    printf("Files count: %u\n", count);

    for (unsigned int i = 0; i < count; ++i) {
        char* file_path = reinterpret_cast<char*>(paths_array + i * 268);
        printf("Reading: %s\n", file_path);

        __int64 data[40];
        xocore::fReaderCtor(data);
        poebota pbt;

        pbt.data = reinterpret_cast<__int64*>(file_path);
        pbt.size = strlen(file_path);

        memoryCtrl::FakeReadFile(data, &pbt, 0, 0x74); //движок хуёво читает (ну или там формат такой)

        char* read_content = reinterpret_cast<char*>(data[28]);
        unsigned int content_size = *reinterpret_cast<unsigned int*>(reinterpret_cast<char*>(data) + 232);
        
        //вытаскиваем с файла пропсы
        if (read_content != nullptr && content_size > 0) {
            printf("Read: %u\n", content_size);

            size_t offset = 0;
            while (offset < content_size) {
                bool found = false;
                for (size_t k = offset; k < content_size - 8; ++k) {
                    if (memcmp(read_content + k, "instance", 8) == 0) {
                        offset = k;
                        found = true;
                        break;
                    }
                }

                if (!found) break;

                size_t next_instance = content_size;
                for (size_t k = offset + 8; k < content_size - 8; ++k) {
                    if (memcmp(read_content + k, "instance", 8) == 0) {
                        next_instance = k;
                        break;
                    }
                }

                CustomPropData prop;
                prop.Name = ExtractValueFromMXML(read_content, content_size, "Name", offset, next_instance);
                prop.PosHex = ExtractValueFromMXML(read_content, content_size, "PosHex", offset, next_instance); // В декомпиле строка 'Poshex' (иногда с маленькой h)
                prop.YPRHex = ExtractValueFromMXML(read_content, content_size, "YPRHex", offset, next_instance);
                prop.SkinName = ExtractValueFromMXML(read_content, content_size, "SkinName", offset, next_instance);
                prop.ScaleHex = ExtractValueFromMXML(read_content, content_size, "ScaleHex", offset, next_instance);
                prop.CollisionType = ExtractValueFromMXML(read_content, content_size, "CollisionType", offset, next_instance);
                prop.IgnoreOccluder = ExtractValueFromMXML(read_content, content_size, "IgnoreOccluder", offset, next_instance);
                prop.FadeGroup = ExtractValueFromMXML(read_content, content_size, "FadeGroup", offset, next_instance);
                prop.ClassID = ExtractValueFromMXML(read_content, content_size, "ClassID", offset, next_instance);

                if (!prop.Name.empty()) {
                    GExtractedProps.push_back(prop);
                }

                offset = next_instance; // Прыгаем к следующему инстансу
            }
        }
        else {
            printf("Buffer is empty or file not found: %s\n", file_path);
        }

        xocore::fReaderDtor(data);
    }
    //спавним говно
    for (const auto& prop : GExtractedProps) {
        Transform initTransform;
        initTransform.position = ParseHexToVec3(prop.PosHex, 0.0f);
        initTransform.scale = ParseHexToVec3(prop.ScaleHex, 1.0f);
        Vec3 ypr = ParseHexToVec3(prop.YPRHex, 0.0f);
        initTransform.rotation = YPRToQuat(ypr.y, ypr.x, ypr.z);

        uint32_t hash = fnv1a_32(prop.Name.c_str(), prop.Name.length());
        std::string new_defName = "RC_" + std::to_string(hash);
        // мостик для редактора: RC_<hash> -> оригинальная модель + ClassID
        WorldEditorRegisterPropModel(new_defName, prop.Name, prop.ClassID);
        try {
            EntityStruct* spawnedEntity = SpawnEntity(new_defName.c_str(), nullptr, initTransform);
            if (!spawnedEntity) {
                // нет такого def или лимит энтитей — раньше nullptr улетал в
                // SetProperty и это ловилось как "EXCEPTION IN ENTITY SPAWN"
                printf("V2: spawn failed (null) for %s (%s)\n", new_defName.c_str(), prop.Name.c_str());
                continue;
            }
            try {
                SetProperty(spawnedEntity, "skin", prop.SkinName.c_str());
                SetProperty(spawnedEntity, "collision", prop.CollisionType.c_str());
                SetProperty(spawnedEntity, "disableOccludee", prop.IgnoreOccluder.c_str());
                SetProperty(spawnedEntity, "fadeGroup", prop.FadeGroup.c_str());
            }
            catch (...) {
                // не блокируем загрузку карты месседжбоксом на каждый проп
                printf("V2: exception in SetProperty for %s (%s)\n", new_defName.c_str(), prop.Name.c_str());
                continue;
            }
        }
        catch(...){
            printf("V2: exception in spawn for %s (%s)\n", new_defName.c_str(), prop.Name.c_str());
            continue;
        }
        //printf("Mob created at 0x%p (Original Name: %s, HashName: %s)\n",spawnedEntity, prop.Name.c_str(), new_defName.c_str());
    }

    GExtractedProps.clear(); //для некст карты
    return 0;
}

struct GameTranslationEntry {
    const char8_t* originalKey;   // +0
    const char8_t* translatedStr; // +8
    uint64_t metadata;            // +16 (здесь обычно длины строк)
};

struct CustomEntry {
    std::u8string translatedText;
    std::u8string originalKeyCopy; // Копия ключа для стабильного указателя
    GameTranslationEntry fakeEntry;
};

// Основная таблица: ключ (оригинал) -> структура с переводом и оберткой
static std::unordered_map<std::u8string, CustomEntry> localizationTable;

__int64 micro::CustomLocalizeSecond(__int64 a1, poebota_c* a2) {
    std::string _dbgName = std::string("CustomLocalizeSecond: ") + (a2 && a2->data ? reinterpret_cast<const char*>(a2->data) : "<null>");
    WAVES_HOOK(_dbgName.c_str());
    __int64 originalResult = LocalizeSecondOrig(a1, a2);

    if (a1 && a2 && a2->data) {
        // 1. Приводим char* к char8_t* через reinterpret_cast
        const char8_t* u8key_ptr = reinterpret_cast<const char8_t*>(a2->data);

        // 2. Создаем view для поиска
        std::u8string_view key_view(u8key_ptr);

        // 3. Поиск (теперь типы совпадают)
        auto it = localizationTable.find(std::u8string(key_view));

        if (it != localizationTable.end()) {
            CustomEntry& entry = it->second;

            if (originalResult != 0) {
                entry.fakeEntry.metadata = *(uint64_t*)(originalResult + 16);
                // Кастуем при чтении из памяти игры
                entry.fakeEntry.originalKey = reinterpret_cast<const char8_t*>(*(const char**)(originalResult + 0));
            }
            else {
                entry.fakeEntry.metadata = (uint64_t)entry.translatedText.length();
                entry.fakeEntry.originalKey = u8key_ptr;
            }

            entry.fakeEntry.translatedStr = entry.translatedText.c_str();

            return (__int64)&entry.fakeEntry;
        }
    }

    return originalResult;
}

//lua custom
int __fastcall micro::ScriptWriteFile(lua_State* Ls) {
    lua_State* L = *reinterpret_cast<lua_State**>(Ls);
    if (lua_gettop(L) != 2) {
        return 0;
    }

    if (!lua_isstring(L, 1) || !lua_isstring(L, 2)) {
        return 0;
    }
    size_t a, b;
    const char* file_pathp = xocore::fluaL_checklstring(L, 1, &a);
    const char* contentp = xocore::fluaL_checklstring(L, 2, &b);

    std::string file_path(file_pathp, a);
    std::string content(contentp, b);

    std::ofstream file(file_path, std::ios::trunc);
    if (!file.is_open()) {
        return 0;
    }

    file << content;
    file.close();

    return 0;
}
int __fastcall micro::ScriptDeleteFile(lua_State* Ls) {
    lua_State* L = *reinterpret_cast<lua_State**>(Ls);
    if (lua_gettop(L) != 1) {
        return 0;
    }

    if (!lua_isstring(L, 1)) {
        return 0;
    }
    size_t path_len;
    const char* file_path = xocore::fluaL_checklstring(L, 1, &path_len);

    std::string file_path_str(file_path, path_len);

    if (std::remove(file_path_str.c_str()) != 0) {
        return 0;
    }

    return 0;
}

void micro::AddLocalization(const std::string& orig, const std::string& translation) {
    std::u8string u8orig(reinterpret_cast<const char8_t*>(orig.data()), orig.size());
    std::u8string u8trans(reinterpret_cast<const char8_t*>(translation.data()), translation.size());

    // Создаем или получаем запись
    CustomEntry& entry = localizationTable[u8orig];

    entry.translatedText = u8trans;
    entry.originalKeyCopy = u8orig;

    // Настраиваем структуру, которую "скормим" игре
    entry.fakeEntry.originalKey = entry.originalKeyCopy.c_str();
    entry.fakeEntry.translatedStr = entry.translatedText.c_str();

    // Формируем метаданные (на основе твоих логов [+16])
    // Похоже, там упакованы длины. Для начала поставим длину перевода.
    // Если будут проблемы с отображением, можно копировать метаданные из оригинала в хуке.
    entry.fakeEntry.metadata = (uint64_t)entry.translatedText.length();
}

void micro::RemoveLocalization(const std::string& orig) {
    std::u8string u8orig(reinterpret_cast<const char8_t*>(orig.data()), orig.size());

    // Просто удаляем из мапы. 
    // Хук CustomLocalizeSecond автоматически переключится на оригинал.
    localizationTable.erase(u8orig);
}

//lua custom
int __fastcall micro::ScriptAddLocalization(lua_State* Ls) {
    lua_State* L = *reinterpret_cast<lua_State**>(Ls);
    if (lua_gettop(L) != 2) {
        return 0;
    }

    if (!lua_isstring(L, 1) || !lua_isstring(L, 2)) {
        return 0;
    }

    size_t len_orig, len_trans;
    const char* orig_p = xocore::fluaL_checklstring(L, 1, &len_orig);
    const char* trans_p = xocore::fluaL_checklstring(L, 2, &len_trans);

    micro::AddLocalization(std::string(orig_p, len_orig), std::string(trans_p, len_trans));

    return 0;
}

int __fastcall micro::ScriptRemoveLocalization(lua_State* Ls) {
    lua_State* L = *reinterpret_cast<lua_State**>(Ls);
    if (lua_gettop(L) != 1) {
        return 0;
    }

    if (!lua_isstring(L, 1)) {
        return 0;
    }

    size_t len_orig;
    const char* orig_p = xocore::fluaL_checklstring(L, 1, &len_orig);

    micro::RemoveLocalization(std::string(orig_p, len_orig));

    return 0;
}
int __fastcall micro::ScriptDebugBreak(lua_State* Ls) {
    __debugbreak();

    return 0;
}