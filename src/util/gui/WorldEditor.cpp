#include "WorldEditor.h"
#include <algorithm>
#include <fstream>
#include <sstream>
#include <random>
#include <memory>
#include <atomic>
#include <unordered_map>
#include <map>
#include <mutex>
#include "../../netkot/networksysController.h" // ExecuteLuaRpc для рантайм-спавна
#include <commdlg.h>
#ifdef _MSC_VER
#pragma comment(lib, "comdlg32.lib")
#endif
using std::min; using std::max;   // MSVC pulls min/max macros from <windows.h>; MinGW does not.
enum class EditorTool { Select, Move, Rotate, Scale, Pivot };
enum class TransformSpace { World, Local };
enum class PivotMode { Center, Single, CustomPivot }; // Center=вокруг общего центра, Single=каждый вокруг себя, CustomPivot=вокруг поставленной точки

// Объект карты. Может быть привязан к живой entity (entity != nullptr) —
// тогда трансформ читается/пишется в движок. Непривязанные объекты
// (например instance из props.mxml, которые нельзя заспавнить по Def)
// живут только в списке и попадают в файл при сохранении как есть.
struct MapObject {
    std::string name;
    std::string def;
    std::string entityClass;
    std::string group = "No Group";
    std::string customModel;
    std::string guid;        // GUID из файла или сгенерированный
    std::string skin;        // Skin / SkinName
    // Все атрибуты исходного XML-элемента в оригинальном порядке.
    // При сохранении переписываются только Pos/YPR/Scale и известные поля,
    // остальное (decal-параметры, свет, и т.д.) уходит в файл нетронутым.
    std::vector<std::pair<std::string, std::string>> attrs;
    std::string engineName; // имя entity в движке (NSTK_... для наших спавнов) — для lua-деспавна
    EntityStruct* entity = nullptr;
    bool selected = false;
    bool visible = true;
    bool physics = true;     // collision="true" / CollisionType не Disabled
    bool isDev = false;
    bool isProp = false;     // instance из props.mxml (не Entity)
    float position[3] = { 0.f, 0.f, 0.f };
    float rotation[3] = { 0.f, 0.f, 0.f }; // YPR в градусах, как в mxml
    float scale[3] = { 1.f, 1.f, 1.f };
};

// ---------- global state ------------------------------------
static std::vector<MapObject> mapObjects;

// Запрос на сброс состояния редактора при смене карты. CustomReadScene (хук
// загрузки сцены) выставляет флаг из ПОТОКА СЦЕНЫ; сам сброс делаем на потоке
// оверлея в DrawAndInput, чтобы не гонять mapObjects между потоками (иначе
// рендер иерархии читает вектор, пока сцена его чистит -> краш).
static std::atomic<bool> g_sceneResetRequested{ false };

// Мостик V2-пропсов: RC_<hash> -> {оригинальная модель, ClassID}. Наполняется
// из micro.cpp (поток сцены) при переспавне пропов, читается редактором (поток
// оверлея) при клике по пропу -> мьютекс обязателен.
struct PropModelMeta { std::string model; std::string classID; };
static std::unordered_map<std::string, PropModelMeta> g_propModelMap;
static std::mutex g_propModelMtx;

// Вызывается из micro.cpp::CustomReadScene на смене карты (поток сцены), ДО
// регистрации пропсов новой карты. Чистит мостик здесь же (тот же поток, до
// WorldEditorRegisterPropModel), а список объектов сбрасываем через флаг на
// потоке оверлея — иначе оверлей-сброс мог бы стереть свежие регистрации.
void WorldEditorRequestSceneReset() {
    g_sceneResetRequested = true;
    std::lock_guard<std::mutex> lk(g_propModelMtx);
    g_propModelMap.clear();
}

void WorldEditorRegisterPropModel(const std::string& rcDef, const std::string& modelName, const std::string& classID) {
    if (rcDef.empty()) return;
    std::lock_guard<std::mutex> lk(g_propModelMtx);
    g_propModelMap[rcDef] = { modelName, classID };
}

static bool LookupPropModel(const std::string& rcDef, std::string& outModel, std::string& outClassID) {
    std::lock_guard<std::mutex> lk(g_propModelMtx);
    auto it = g_propModelMap.find(rcDef);
    if (it == g_propModelMap.end()) return false;
    outModel = it->second.model;
    outClassID = it->second.classID;
    return true;
}

static EditorTool      currentTool = EditorTool::Select;
static TransformSpace  currentSpace = TransformSpace::World;
static PivotMode       currentPivot = PivotMode::Center;
static LayoutPreset    currentPreset = LayoutPreset::Custom;
static bool            showDevObjs = true;

// пути последних загруженных/сохранённых файлов
static std::string g_scenePath;
static std::string g_propsPath;
static float       g_spawnDistance = 15.f; // дистанция спавна перед камерой
static bool        showSettingsPopup = false;
// выключено по умолчанию: свободная камера летает на WASD и конфликтует
static bool        g_toolHotkeys = false;

// Пользовательская точка pivot (ПКМ в режиме Pivot)
static bool hasPivot = false;
static Vec3 customPivot = { 0.f, 0.f, 0.f };

// XRay-выделение — цепочка raycast'ов сквозь объекты
static bool xraySelect = false;
#ifdef XRAY_VIZUALIZE
static std::vector<Vec3> xrayHitChain; // мировые точки хитов для визуализации
#endif

static char searchBuffer[128] = "";

// -- create-modal state
static bool        showCreateModal = false;
static char        createName[128] = "New Object";
static char        createDef[128] = "";
static bool        createIsProp = false;

// ---- Def catalog / favourites -------------------------------------------
// Каталог известных дефов для меню спавна. Автозаполняется КАЖДЫМ дефом, что
// реально спавнили/загружали (никакого угадывания имён), плюс ручные
// добавления. favourite = избранное, group = произвольная категория.
// Персистится в текстовый файл рядом с DLL (tab-separated: fav\tgroup\tname).
struct DefCatEntry {
    std::string name;
    std::string group;      // "" = ungrouped
    bool favourite = false;
};
static std::vector<DefCatEntry> g_defCatalog;
static bool  g_defCatalogLoaded = false;
static char  g_defSearch[128] = "";
static int   g_defCtxIndex = -1;         // строка под контекстным меню
static char  g_defGroupBuf[64] = "";     // ввод группы в контекстном меню

// Полный список дефов движка (перечисляется по кнопке через EnumerateDefs),
// сгруппированный по имени класса. Не персистится — только для просмотра/выбора.
static std::map<std::string, std::vector<std::string>> g_engineDefsByClass;
static bool  g_engineDefsLoaded = false;
static int   g_engineDefsCount = 0;

static std::string DefCatalogPath() {
    char buf[MAX_PATH] = { 0 };
    HMODULE hm = nullptr;
    // модуль по адресу локальной функции = наша DLL, кладём файл в её папку
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        (LPCSTR)&DefCatalogPath, &hm);
    GetModuleFileNameA(hm, buf, MAX_PATH);
    std::string p(buf);
    size_t slash = p.find_last_of("\\/");
    return (slash == std::string::npos ? std::string() : p.substr(0, slash + 1)) + "waves_editor_defs.txt";
}

static void SaveDefCatalog() {
    std::ofstream f(DefCatalogPath(), std::ios::binary | std::ios::trunc);
    if (!f) return;
    for (auto& e : g_defCatalog)
        f << (e.favourite ? 1 : 0) << '\t' << e.group << '\t' << e.name << '\n';
}

static void LoadDefCatalog() {
    g_defCatalogLoaded = true;
    std::ifstream f(DefCatalogPath(), std::ios::binary);
    if (!f) return;
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t t1 = line.find('\t');
        if (t1 == std::string::npos) continue;
        size_t t2 = line.find('\t', t1 + 1);
        if (t2 == std::string::npos) continue;
        DefCatEntry e;
        e.favourite = (line[0] == '1');
        e.group = line.substr(t1 + 1, t2 - t1 - 1);
        e.name = line.substr(t2 + 1);
        if (!e.name.empty()) g_defCatalog.push_back(std::move(e));
    }
}

// Регистрирует деф в каталоге (если ещё нет). Дёргается при спавне/загрузке.
// RC_<hash> пропсы намеренно НЕ пишем: имена — хэши, для карты бесполезны.
static void RegisterDef(const std::string& def, const std::string& group = "") {
    if (def.empty()) return;
    if (def.rfind("RC_", 0) == 0) return;
    if (!g_defCatalogLoaded) LoadDefCatalog();
    for (auto& e : g_defCatalog) {
        if (e.name == def) {
            if (e.group.empty() && !group.empty()) { e.group = group; SaveDefCatalog(); }
            return;
        }
    }
    DefCatEntry e; e.name = def; e.group = group;
    g_defCatalog.push_back(std::move(e));
    SaveDefCatalog();
}

static void ToggleFavourite(const std::string& def) {
    if (!g_defCatalogLoaded) LoadDefCatalog();
    for (auto& e : g_defCatalog)
        if (e.name == def) { e.favourite = !e.favourite; SaveDefCatalog(); return; }
    DefCatEntry e; e.name = def; e.favourite = true;
    g_defCatalog.push_back(std::move(e));
    SaveDefCatalog();
}

// -- rename state
static int         renamingIndex = -1;
static char        renameBuf[128] = "";

char statusBarText[256] = "";
ImVec4 statusBarColor;

void UpdateStatusBar(const char* text, ImVec4 color) {
    statusBarColor = color;
    snprintf(statusBarText, sizeof(statusBarText), "%s", text);
}

static std::string GenerateGuid(); // определена ниже, в блоке MXML

// Спавн идёт через главный поток игры (см. GameLoopWork) — оттуда лямбда
// привязывает entity к записи по guid и взводит этот флаг, чтобы рендер-поток
// пересобрал selectedEntities.
static std::atomic<bool> g_selectionDirty{ false };

// Находит запись по guid и привязывает свежезаспавненную entity.
static void BindEntityByGuid(const std::string& guid, EntityStruct* ent, const std::string& engineName = "") {
    if (!ent) return;
    for (auto& o : mapObjects) {
        if (o.guid == guid && !o.entity) {
            o.entity = ent;
            o.engineName = engineName;
            break;
        }
    }
    g_selectionDirty = true;
}

// ===================== РАНТАЙМ-СПАВН ЧЕРЕЗ СЕРВЕРНЫЙ LUA =====================
// Нативный fSpawnEntity стабильно работает только в контексте загрузки сцены
// (там живёт V2-переспавн пропов); из game-loop хука он кидает исключение.
// Поэтому в рантайме спавним так же, как сама игра в своих gameplay-скриптах:
// lua `SpawnEntity(def, name)` через ExecuteLuaRpc (тот же канал, что чат-
// команда LuaRpc в ncmd.cpp). Lua сразу ставит entity на уникальную
// сентинел-позицию высоко над картой; мы сканируем entity-реестр, находим её
// по этой позиции, привязываем по guid и переносим настоящим fSetPos
// (SafeSetPos), который в рантайме работает.

// Каналы спавна, пробуются по очереди:
//  0 Native   — прямой fSpawnEntity через game-loop очередь. С исправленным
//               контейнером (*(ctx+0x28)) это стабильный и мгновенный путь:
//               спавнит сразу в целевой трансформ, привязка по guid в лямбде.
//  1 ScriptRun — консольная команда "scriptrun <lua>" (сценарный lua) — фолбэк
//               для дефов, которых нет в нативном реестре.
//  2 LuaRpc    — ExecuteLuaRpc из сетевой таблицы (как чат-команда LuaRpc)
struct PendingSpawn {
    std::string guid;
    std::string def;
    std::string name;   // уникальное имя entity (NSTK_...) — для последующего lua-деспавна
    Transform   target;
    Vec3        sentinel{};
    int         attempt = 0;      // текущий канал (0..2)
    bool        dispatched = false;
    int         framesLeft = 300; // ~5 сек на канал
};
static std::vector<PendingSpawn> g_pendingSpawns;
static int g_sentinelCounter = 0;

static bool CanServerLua() {
    return xocore::vGlobalLuaState && *reinterpret_cast<lua_State**>(xocore::vGlobalLuaState) &&
        xocore::vNetworkFuncTable && xocore::flua_pushlstring && networkCtrl::GotPThis;
}

static bool ExecuteServerLua(const std::string& lua) {
    if (!CanServerLua()) return false;
    try {
        lua_State* L = *reinterpret_cast<lua_State**>(xocore::vGlobalLuaState);
        lua_pushnumber(L, 0); // clientIdx — на ком выполнять
        xocore::flua_pushlstring(L, lua.c_str(), lua.length());
        auto* luaexec = (networkCtrl::LuaRpc*)(xocore::vNetworkFuncTable)[NetworkTableFuncPosition::ExecuteLuaRpc];
        luaexec(networkCtrl::pThisV, (__int64*)xocore::vGlobalLuaState);
        return true;
    }
    catch (...) {
        printf("WorldEditor: exception in ExecuteServerLua\n");
        return false;
    }
}

// В lua-строку идут только идентификаторы — вычищаем всё лишнее
static std::string LuaSanitize(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s)
        if (isalnum((unsigned char)c) || c == '_' || c == '/' || c == '.') out += c;
    return out;
}

static Vec3 NextSentinelPos() {
    int k = g_sentinelCounter++;
    // сетка 64x64 с шагом 9м высоко над картой (ниже карты бывают kill-зоны)
    return { -3200.f + (k % 64) * 9.f, 2800.f, -3200.f + ((k / 64) % 64) * 9.f };
}

static PendingSpawn MakePendingSpawn(const std::string& guid, const std::string& def, const Transform& target) {
    PendingSpawn p;
    p.guid = guid;
    p.def = LuaSanitize(def);
    p.name = "NSTK_";
    for (char c : guid) if (c != '-') p.name += c; // уникально и lua-безопасно
    p.target = target;
    p.sentinel = NextSentinelPos();
    return p;
}

static void AppendSpawnLua(std::string& script, const PendingSpawn& p) {
    char buf[512];
    snprintf(buf, sizeof(buf),
        "do local e = SpawnEntity(\"%s\", \"%s\") if e then e:SetPos(Vec3(%.2f,%.2f,%.2f)) end end ",
        p.def.c_str(), p.name.c_str(), p.sentinel.x, p.sentinel.y, p.sentinel.z);
    script += buf;
}

// Удаление entity из мира: lua Entity:Remove() по имени через оба канала
// (второй раз FindEntityByName вернёт nil — безопасно), фолбэк — нативный
// fDespawnEntity, если имени нет
static void QueueEngineRemove(const std::string& engineName, EntityStruct* fallbackEnt) {
    if (!engineName.empty()) {
        std::string lua = "do local e = FindEntityByName(\"" + LuaSanitize(engineName) +
            "\") if e then e:Remove() end end";
        printf("WorldEditor: remove '%s' via lua\n", engineName.c_str());
        BaseCommands::ExecuteLua(lua.c_str());
        if (CanServerLua()) ExecuteServerLua(lua);
        return;
    }
    if (fallbackEnt) {
        GameLoopWork::PushFuncToMainThread([fallbackEnt]() {
            try { DespawnEntity(fallbackEnt); }
            catch (...) { printf("WorldEditor: exception in native despawn\n"); }
            });
    }
}

// Отправляет попытку спавна по текущему каналу pending'а
static void DispatchSpawnAttempt(PendingSpawn& p) {
    p.dispatched = true;
    p.framesLeft = 300;

    if (p.attempt == 0) {
        // нативный fSpawnEntity через игровой цикл — основной путь.
        // Спавним сразу в целевой трансформ, привязка по guid внутри лямбды.
        // Успех детектится IsGuidBound уже через кадр-два, поэтому даём короткий
        // таймаут: если деф не в нативном реестре, быстро уходим на lua-фолбэк.
        p.framesLeft = 45;
        printf("WorldEditor: spawn '%s' via native fSpawnEntity\n", p.def.c_str());
        std::string guid = p.guid, def = p.def;
        Transform t = p.target;
        GameLoopWork::PushFuncToMainThread([guid, def, t]() {
            try {
                EntityStruct* e = ::SpawnEntity(def.c_str(), nullptr, t);
                // fSpawnEntity применяет позицию/поворот, но НЕ scale — поэтому
                // форсим полный трансформ через fSetPos (иначе дубликат
                // масштабированного объекта спавнился в scale 1,1,1).
                if (e) SafeSetPos(e, t);
                BindEntityByGuid(guid, e);
            }
            catch (...) {
                printf("WorldEditor: native spawn exception for '%s'\n", def.c_str());
            }
            });
    }
    else if (p.attempt == 1) {
        // scriptrun: дебаг-консоль исполняет lua в сценарном окружении
        std::string script;
        AppendSpawnLua(script, p);
        printf("WorldEditor: spawn '%s' via scriptrun\n", p.def.c_str());
        BaseCommands::ExecuteLua(script.c_str());
    }
    else {
        std::string script;
        AppendSpawnLua(script, p);
        printf("WorldEditor: spawn '%s' via LuaRpc (channel %s)\n",
            p.def.c_str(), CanServerLua() ? "ok" : "UNAVAILABLE");
        if (!ExecuteServerLua(script))
            p.framesLeft = 1; // канала нет — сразу к следующей попытке
    }
}

// Одиночный спавн (Create/Duplicate/Show)
static bool QueueLuaSpawn(const std::string& guid, const std::string& def, const Transform& target) {
    g_pendingSpawns.push_back(MakePendingSpawn(guid, def, target));
    return true;
}

// Уже привязан? (нативный канал биндит напрямую, мимо сентинела)
static bool IsGuidBound(const std::string& guid) {
    for (auto& o : mapObjects)
        if (o.guid == guid) return o.entity != nullptr;
    return true; // записи нет — считать завершённым
}

// Каждый кадр: диспатчим попытки, ищем свежезаспавненные entity на
// сентинел-слое, привязываем и переносим на целевой трансформ.
static void ProcessPendingSpawns() {
    if (g_pendingSpawns.empty()) return;

    // не более 30 отправок за кадр, чтобы не заспамить консоль команд
    int dispatched = 0;
    for (auto& p : g_pendingSpawns) {
        if (p.dispatched) continue;
        DispatchSpawnAttempt(p);
        if (++dispatched >= 30) break;
    }

    try {
        uint32_t count = 0;
        std::vector<EntityStruct*> ents;
        GetActiveEntities(count, ents, nullptr, nullptr);
        for (auto* e : ents) {
            if (!e) continue;
            const Vec3& ep = e->transformation.position;
            if (fabsf(ep.y - 2800.f) > 4.f) continue; // не сентинел-слой
            for (auto it = g_pendingSpawns.begin(); it != g_pendingSpawns.end(); ++it) {
                if (fabsf(ep.x - it->sentinel.x) < 4.f && fabsf(ep.z - it->sentinel.z) < 4.f) {
                    printf("WorldEditor: bound '%s' (channel %d)\n", it->def.c_str(), it->attempt);
                    BindEntityByGuid(it->guid, e, it->name);
                    SafeSetPos(e, it->target); // настоящий трансформ через fSetPos
                    g_pendingSpawns.erase(it);
                    break;
                }
            }
        }
    }
    catch (...) {
        printf("WorldEditor: exception scanning entity registry\n");
    }

    for (auto it = g_pendingSpawns.begin(); it != g_pendingSpawns.end();) {
        if (it->dispatched && IsGuidBound(it->guid)) { // нативный канал уже привязал
            it = g_pendingSpawns.erase(it);
            continue;
        }
        if (it->dispatched && --it->framesLeft <= 0) {
            if (++it->attempt <= 2) {
                it->dispatched = false; // следующый канал отправится на след. кадре
                ++it;
            }
            else {
                printf("WorldEditor: spawn FAILED on all channels for '%s'\n", it->def.c_str());
                char msg[192];
                snprintf(msg, sizeof(msg), "Spawn failed (all channels): %s", it->def.c_str());
                UpdateStatusBar(msg, ImVec4(1.f, 0.2f, 0.2f, 1.f));
                it = g_pendingSpawns.erase(it);
            }
        }
        else ++it;
    }
}
// ============================================================================

////////////=========== HELPS ============////////////
Vec3 normalized(Vec3 v) {
    float lengthSq = v.x * v.x + v.y * v.y + v.z * v.z;
    if (lengthSq <= 1e-12f) {
        return { 0.0f, 0.0f, 0.0f };
    }
    float invLength = 1.0f / std::sqrt(lengthSq);
    return { v.x * invLength, v.y * invLength, v.z * invLength };
}

bool WorldToScreen(const Vec3& worldPos, GameCamera* cam, ImVec2& screenPos) {
    if (!cam) return false;

    Vec3 dir = GetCameraDir(cam);
    auto cross = [](Vec3 a, Vec3 b) -> Vec3 {
        return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
        };
    auto dot = [](Vec3 a, Vec3 b) -> float {
        return a.x * b.x + a.y * b.y + a.z * b.z;
        };

    Vec3 zaxis = normalized(dir); // Вперед
    Vec3 xaxis = normalized(cross(cam->upDir, zaxis)); // Вправо
    Vec3 yaxis = cross(zaxis, xaxis); // Вверх

    // Вектор от камеры до точки
    Vec3 delta = { worldPos.x - cam->position.x, worldPos.y - cam->position.y, worldPos.z - cam->position.z };

    float transformZ = dot(delta, zaxis);
    if (transformZ < 0.1f) return false; // Точка находится позади камеры, не рисуем

    float transformX = dot(delta, xaxis);
    float transformY = dot(delta, yaxis);

    ImGuiViewport* vp = ImGui::GetMainViewport();
    float aspect = vp->Size.x / vp->Size.y;
    float tanHalfFov = tanf(cam->fovRad / 2.0f);

    // Перевод в Normalized Device Coordinates (-1 до 1)
    float ndcX = transformX / (transformZ * tanHalfFov * aspect);
    float ndcY = transformY / (transformZ * tanHalfFov);

    // Перевод в пиксели экрана
    screenPos.x = vp->Pos.x + (vp->Size.x / 2.0f) * (1.0f + ndcX);
    screenPos.y = vp->Pos.y + (vp->Size.y / 2.0f) * (1.0f - ndcY);

    return true;
}

ImVec2 WorldEditor::GetMouseClientPos() {
    POINT p;
    if (GetCursorPos(&p)) {
        // Получаем дескриптор активного окна (твоей игры)
        HWND hwnd = target == nullptr ? GetActiveWindow() : target;
        ScreenToClient(hwnd, &p);
        return ImVec2((float)p.x, (float)p.y);
    }
    return ImVec2(0, 0);
}
////////////=========== CTORS ============////////////

WorldEditor::WorldEditor(HWND targetWindow) {
    target = targetWindow;
}
WorldEditor::~WorldEditor() {

}

////////////=========== GIZMO ============////////////

Quat MatrixToQuat(const float* m) {
    Quat q;
    // Удаляем масштаб (fabsf — защита от floating-point погрешностей)
    float sx = sqrtf(fabsf(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]));
    float sy = sqrtf(fabsf(m[4] * m[4] + m[5] * m[5] + m[6] * m[6]));
    float sz = sqrtf(fabsf(m[8] * m[8] + m[9] * m[9] + m[10] * m[10]));
    if (sx < 1e-6f) sx = 1.f;
    if (sy < 1e-6f) sy = 1.f;
    if (sz < 1e-6f) sz = 1.f;
    float m00 = m[0] / sx, m01 = m[4] / sy, m02 = m[8] / sz;
    float m10 = m[1] / sx, m11 = m[5] / sy, m12 = m[9] / sz;
    float m20 = m[2] / sx, m21 = m[6] / sy, m22 = m[10] / sz;

    float trace = m00 + m11 + m22;
    if (trace > 0.0f) {
        float s = 0.5f / sqrtf(trace + 1.0f);
        q.w = 0.25f / s;
        q.x = (m21 - m12) * s;
        q.y = (m02 - m20) * s;
        q.z = (m10 - m01) * s;
    }
    else {
        if (m00 > m11 && m00 > m22) {
            float s = 2.0f * sqrtf(fabsf(1.0f + m00 - m11 - m22));
            if (s < 1e-6f) s = 1e-6f;
            q.w = (m21 - m12) / s;
            q.x = 0.25f * s;
            q.y = (m01 + m10) / s;
            q.z = (m02 + m20) / s;
        }
        else if (m11 > m22) {
            float s = 2.0f * sqrtf(fabsf(1.0f + m11 - m00 - m22));
            if (s < 1e-6f) s = 1e-6f;
            q.w = (m02 - m20) / s;
            q.x = (m01 + m10) / s;
            q.y = 0.25f * s;
            q.z = (m12 + m21) / s;
        }
        else {
            float s = 2.0f * sqrtf(fabsf(1.0f + m22 - m00 - m11));
            if (s < 1e-6f) s = 1e-6f;
            q.w = (m10 - m01) / s;
            q.x = (m02 + m20) / s;
            q.y = (m12 + m21) / s;
            q.z = 0.25f * s;
        }
    }
    // Нормализуем — гарантия что движок не получит денормализованный кватернион
    float len = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (len > 1e-6f) { q.x /= len; q.y /= len; q.z /= len; q.w /= len; }
    else { q = { 0.f, 0.f, 0.f, 1.f }; } // fallback identity
    return q;
}

void TransformToMatrix(const Transform& t, float* m) {
    // Конвертация кватерниона в матрицу вращения 3x3
    float x2 = t.rotation.x + t.rotation.x;
    float y2 = t.rotation.y + t.rotation.y;
    float z2 = t.rotation.z + t.rotation.z;
    float xx = t.rotation.x * x2;   float xy = t.rotation.x * y2;   float xz = t.rotation.x * z2;
    float yy = t.rotation.y * y2;   float yz = t.rotation.y * z2;   float zz = t.rotation.z * z2;
    float wx = t.rotation.w * x2;   float wy = t.rotation.w * y2;   float wz = t.rotation.w * z2;

    // Сборка финальной матрицы 4x4 с учетом Scale и Position
    m[0] = (1.0f - (yy + zz)) * t.scale.x;
    m[1] = (xy + wz) * t.scale.x;
    m[2] = (xz - wy) * t.scale.x;
    m[3] = 0.0f;

    m[4] = (xy - wz) * t.scale.y;
    m[5] = (1.0f - (xx + zz)) * t.scale.y;
    m[6] = (yz + wx) * t.scale.y;
    m[7] = 0.0f;

    m[8] = (xz + wy) * t.scale.z;
    m[9] = (yz - wx) * t.scale.z;
    m[10] = (1.0f - (xx + yy)) * t.scale.z;
    m[11] = 0.0f;

    m[12] = t.position.x;
    m[13] = t.position.y;
    m[14] = t.position.z;
    m[15] = 1.0f;
}



void DrawGizmoAt(float* objectMatrix, GameCamera* cameraPtr, ImGuiViewport* vp, ImGuizmo::OPERATION operation, ImGuizmo::MODE mode) {
    if (!cameraPtr || !vp || !objectMatrix) return;
    Vec3 pos = cameraPtr->position;
    Vec3 up = cameraPtr->upDir;
    Vec3 dir = GetCameraDir(cameraPtr);
    auto cross = [](Vec3 a, Vec3 b) -> Vec3 {
        return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
        };

    auto normalize = [](Vec3 v) -> Vec3 {
        float len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
        return len > 0.0001f ? Vec3{ v.x / len, v.y / len, v.z / len } : Vec3{ 0,0,0 };
        };

    // Замени блок в Drawing::DrawGizmoAt
    Vec3 zaxis = normalize(dir); // Forward
    Vec3 xaxis = normalize(cross(up, zaxis)); // Right
    Vec3 yaxis = cross(zaxis, xaxis); // Up
    float viewMatrix[16];

    // Столбец 0 (X - Right)
    viewMatrix[0] = xaxis.x;
    viewMatrix[1] = yaxis.x;
    viewMatrix[2] = zaxis.x;
    viewMatrix[3] = 0.0f;
    // Столбец 1 (Y - Up)
    viewMatrix[4] = xaxis.y;
    viewMatrix[5] = yaxis.y;
    viewMatrix[6] = zaxis.y;
    viewMatrix[7] = 0.0f;
    // Столбец 2 (Z - Forward)
    viewMatrix[8] = xaxis.z;
    viewMatrix[9] = yaxis.z;
    viewMatrix[10] = zaxis.z;
    viewMatrix[11] = 0.0f;
    // Столбец 3 (Translation)
    viewMatrix[12] = -((xaxis.x * pos.x) + (xaxis.y * pos.y) + (xaxis.z * pos.z));
    viewMatrix[13] = -((yaxis.x * pos.x) + (yaxis.y * pos.y) + (yaxis.z * pos.z));
    viewMatrix[14] = -((zaxis.x * pos.x) + (zaxis.y * pos.y) + (zaxis.z * pos.z));
    viewMatrix[15] = 1.0f;
    //проекция
    float aspect = vp->Size.x / vp->Size.y;
    float yScale = 1.0f / std::tan(cameraPtr->fovRad / 2.0f);
    float xScale = yScale / aspect;
    //с кросса
    float zNear = 0.1f;
    float zFar = 10000.0f;
    float projMatrix[16] = {
        xScale, 0.0f, 0.0f, 0.0f,
        0.0f, yScale, 0.0f, 0.0f,
        0.0f, 0.0f, zFar / (zFar - zNear), 1.0f,
        0.0f, 0.0f, -(zFar * zNear) / (zFar - zNear), 0.0f
    };
    ImGuizmo::SetRect(vp->Pos.x, vp->Pos.y, vp->Size.x, vp->Size.y);

    // Используем переданные operation и mode
    ImGuizmo::Manipulate(viewMatrix, projMatrix, operation, mode, objectMatrix);
    if (ImGuizmo::IsOver()) {
        ImGui::TextColored(ImVec4(1.0f, 0.0f, 0.0f, 1.0f), "Over!");
    }
    if (ImGuizmo::IsUsing()) {
        ImGui::TextColored(ImVec4(1.0f, 0.0f, 0.0f, 1.0f), "Using!");
    }
}

void WorldEditor::DrawGizmoModeSelector() {
    if (ImGui::RadioButton("Translate", currentGizmoOperation == ImGuizmo::TRANSLATE)) currentGizmoOperation = ImGuizmo::TRANSLATE;
    ImGui::SameLine();
    if (ImGui::RadioButton("Rotate", currentGizmoOperation == ImGuizmo::ROTATE)) currentGizmoOperation = ImGuizmo::ROTATE;
    ImGui::SameLine();
    if (ImGui::RadioButton("Scale", currentGizmoOperation == ImGuizmo::SCALE)) currentGizmoOperation = ImGuizmo::SCALE;

    if (ImGui::RadioButton("Local", currentGizmoMode == ImGuizmo::LOCAL)) currentGizmoMode = ImGuizmo::LOCAL;
    ImGui::SameLine();
    if (ImGui::RadioButton("World", currentGizmoMode == ImGuizmo::WORLD)) currentGizmoMode = ImGuizmo::WORLD;
    ImGui::Separator();
}

void WorldEditor::DrawRayCastInfo() {
    if (raycastedEntity)
    {
        ImGui::TextColored(ImVec4(0.0f, 1.0f, 0.0f, 1.0f), "Hit Entity Address: %p", (void*)raycastedEntity);
        ImGui::Text("Hit World Pos: X:%.2f Y:%.2f Z:%.2f", raycastHitPos.x, raycastHitPos.y, raycastHitPos.z);
    }
    else
    {
        ImGui::TextColored(ImVec4(1.0f, 0.0f, 0.0f, 1.0f), "Entity is not selected");
    }
    ImGui::Separator();
}

void WorldEditor::SpawnEntity(GameCamera* cameraPtr, const char* def, bool isProp, float distance = 0.6f, const char* mobName = nullptr) {
    if (!def || def[0] == '\0') {
        UpdateStatusBar("Spawn failed: empty def", ImVec4(1.f, 0.2f, 0.2f, 1.f));
        return;
    }

    Transform CameraTrans;
    if (cameraPtr) {
        Vec3 dir = normalized(GetCameraDir(cameraPtr)); // без нормализации distance не имеет смысла
        CameraTrans.position.x = cameraPtr->position.x + dir.x * distance;
        CameraTrans.position.y = cameraPtr->position.y + dir.y * distance;
        CameraTrans.position.z = cameraPtr->position.z + dir.z * distance;
    }

    if (!isProp) RegisterDef(def); // пополняем каталог реальным дефом

    MapObject obj;
    obj.name = (mobName && mobName[0]) ? mobName : def;
    obj.def = def;
    obj.entityClass = isProp ? "PropInstance" : def;
    obj.guid = GenerateGuid();
    obj.isProp = isProp;
    obj.position[0] = CameraTrans.position.x;
    obj.position[1] = CameraTrans.position.y;
    obj.position[2] = CameraTrans.position.z;

    for (auto& o : mapObjects) o.selected = false;
    obj.selected = true;

    std::string guid = obj.guid;
    std::string defStr = obj.def;

    // объект кладём в список ДО запуска спавна — привязка ищет его по guid
    mapObjects.push_back(std::move(obj));

    if (!isProp) {
        // спавн через серверный lua — единственный стабильный путь в рантайме
        if (QueueLuaSpawn(guid, defStr, CameraTrans))
            UpdateStatusBar("Entity spawn queued (lua)", ImVec4(0.2f, 1.f, 0.2f, 1.f));
    }
    else {
        UpdateStatusBar("Prop record added (props can't be spawned live)", ImVec4(0.2f, 1.f, 0.2f, 1.f));
    }
}

bool WorldEditor::DoRayCastFromCamera(TraceLineResult* result) {
    GameCamera* cam = GetCamera();
    if (cam)
    {
        ImVec2 mousePos = GetMouseClientPos();
        ImVec2 screenSize = ImGui::GetMainViewport()->Size;

        // Перевод координат мыши в NDC (Normalized Device Coordinates от -1 до 1)
        float nx = (2.0f * mousePos.x) / screenSize.x - 1.0f;
        float ny = 1.0f - (2.0f * mousePos.y) / screenSize.y; // Инвертируем Y, так как в 3D ось Y смотрит вверх

        // Получаем базовые векторы камеры
        Vec3 forward = normalized(GetCameraDir(cam));
        auto cross = [](Vec3 a, Vec3 b) -> Vec3 {
            return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
            };
        Vec3 right = normalized(cross(cam->upDir, forward));
        Vec3 up = cross(forward, right); // Уже нормализован

        // Расчет направления луча с учетом FOV и соотношения сторон
        float aspect = screenSize.x / screenSize.y;
        float tanHalfFov = tanf(cam->fovRad / 2.0f);

        Vec3 rayDir;
        rayDir.x = forward.x + right.x * nx * aspect * tanHalfFov + up.x * ny * tanHalfFov;
        rayDir.y = forward.y + right.y * nx * aspect * tanHalfFov + up.y * ny * tanHalfFov;
        rayDir.z = forward.z + right.z * nx * aspect * tanHalfFov + up.z * ny * tanHalfFov;
        rayDir = normalized(rayDir); // Финальное направление луча

        // Формируем начальную и конечную точки
        Vec3 start = cam->position;
        float rayLength = 1000.0f; // Очень длинный луч
        Vec3 end = {
            start.x + rayDir.x * rayLength,
            start.y + rayDir.y * rayLength,
            start.z + rayDir.z * rayLength
        };

        // Пускаем луч (onlyStatic = false, чтобы искать Entity)
        TraceLineResult hitResult;
        if (TraceLine(start, end, false, hitResult))
        {
            *result = hitResult;
            return true;
        }
        else
        {
            return false;
        }
    }
    return false; // нет камеры
}

// Умножение кватернионов (q1 * q2)
static Quat QuatMul(const Quat& q1, const Quat& q2) {
    return {
        q1.w * q2.x + q1.x * q2.w + q1.y * q2.z - q1.z * q2.y,
        q1.w * q2.y - q1.x * q2.z + q1.y * q2.w + q1.z * q2.x,
        q1.w * q2.z + q1.x * q2.y - q1.y * q2.x + q1.z * q2.w,
        q1.w * q2.w - q1.x * q2.x - q1.y * q2.y - q1.z * q2.z
    };
}

// Нормализация кватерниона — всегда вызывать перед передачей в движок
static Quat QuatNormalize(const Quat& q) {
    float len = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (len > 1e-6f) return { q.x / len, q.y / len, q.z / len, q.w / len };
    return { 0.f, 0.f, 0.f, 1.f };
}

// Поворот вектора кватернионом (Rodrigues, без матричного умножения)
// Использовать вместо RotateByMatrix — не зависит от дрейфа матрицы
static Vec3 RotateByQuat(const Quat& q, Vec3 v) {
    // t = 2 * cross(q.xyz, v)
    float tx = 2.f * (q.y * v.z - q.z * v.y);
    float ty = 2.f * (q.z * v.x - q.x * v.z);
    float tz = 2.f * (q.x * v.y - q.y * v.x);
    return {
        v.x + q.w * tx + q.y * tz - q.z * ty,
        v.y + q.w * ty + q.z * tx - q.x * tz,
        v.z + q.w * tz + q.x * ty - q.y * tx
    };
}

// Извлечение кватерниона из pivotMatrix с Gram-Schmidt ортонормализацией.
// Критично для больших углов (>90°): ImGuizmo накапливает float-ошибки в матрице,
// колонки дрейфуют от ортонормальных → MatrixToQuat без этого даёт NaN/Inf.
static Quat MatrixToQuatOrtho(const float* m) {
    // Колонки rotation-части (column-major, перевод в row-vectors)
    float x0 = m[0], y0 = m[1], z0 = m[2]; // col0
    float x1 = m[4], y1 = m[5], z1 = m[6]; // col1

    // Нормализуем col0
    float len0 = sqrtf(x0 * x0 + y0 * y0 + z0 * z0);
    if (len0 < 1e-6f) return { 0.f, 0.f, 0.f, 1.f };
    x0 /= len0; y0 /= len0; z0 /= len0;

    // Ортогонализируем col1 относительно col0 (Gram-Schmidt)
    float dot01 = x0 * x1 + y0 * y1 + z0 * z1;
    x1 -= dot01 * x0; y1 -= dot01 * y0; z1 -= dot01 * z0;
    float len1 = sqrtf(x1 * x1 + y1 * y1 + z1 * z1);
    if (len1 < 1e-6f) return { 0.f, 0.f, 0.f, 1.f };
    x1 /= len1; y1 /= len1; z1 /= len1;

    // col2 = col0 Ч col1
    float x2 = y0 * z1 - z0 * y1;
    float y2 = z0 * x1 - x0 * z1;
    float z2 = x0 * y1 - y0 * x1;

    // Строим чистую матрицу и конвертируем
    float cm[16] = {
        x0,y0,z0,0.f,
        x1,y1,z1,0.f,
        x2,y2,z2,0.f,
        0.f,0.f,0.f,1.f
    };
    return MatrixToQuat(cm);
}

// Применяет только вращательную часть матрицы к вектору (оставлена для совместимости)
static Vec3 RotateByMatrix(const float* m, Vec3 v) {
    return {
        m[0] * v.x + m[4] * v.y + m[8] * v.z,
        m[1] * v.x + m[5] * v.y + m[9] * v.z,
        m[2] * v.x + m[6] * v.y + m[10] * v.z
    };
}

////////////=========== MXML (формат оригинальной игры) ============////////////
// PosHex/YPRHex/ScaleHex — это битовое представление IEEE-754 float,
// напечатанное как %x (ведущие нули отброшены: "0" = 0.0f, "80000000" = -0.0f).
// YPR — yaw/pitch/roll в ГРАДУСАХ, ось Y — вверх.

static std::string FloatToHex(float f) {
    uint32_t bits;
    memcpy(&bits, &f, sizeof(bits));
    char buf[16];
    snprintf(buf, sizeof(buf), "%x", bits);
    return buf;
}

static float HexToFloat(const std::string& s) {
    uint32_t bits = (uint32_t)strtoul(s.c_str(), nullptr, 16);
    float f;
    memcpy(&f, &bits, sizeof(f));
    return f;
}

// "4354e722 4244b662 c1caaf26" -> 3 float'а. Возвращает число распарсенных.
static int HexTripleToFloats(const std::string& s, float* out) {
    std::istringstream ss(s);
    std::string word;
    int n = 0;
    while (n < 3 && (ss >> word)) out[n++] = HexToFloat(word);
    return n;
}

static std::string FloatsToHexTriple(const float* v) {
    return FloatToHex(v[0]) + " " + FloatToHex(v[1]) + " " + FloatToHex(v[2]);
}

static constexpr float kDeg2Rad = 3.14159265358979323846f / 180.f;
static constexpr float kRad2Deg = 180.f / 3.14159265358979323846f;

// YPR (градусы) -> кватернион. Порядок: q = Ry(yaw) * Rx(pitch) * Rz(roll)
// (классический yaw-pitch-roll для Y-up мира).
static Quat YPRDegToQuat(const float* ypr) {
    float hy = ypr[0] * kDeg2Rad * 0.5f;
    float hp = ypr[1] * kDeg2Rad * 0.5f;
    float hr = ypr[2] * kDeg2Rad * 0.5f;
    Quat qy = { 0.f, sinf(hy), 0.f, cosf(hy) };
    Quat qx = { sinf(hp), 0.f, 0.f, cosf(hp) };
    Quat qz = { 0.f, 0.f, sinf(hr), cosf(hr) };
    return QuatNormalize(QuatMul(QuatMul(qy, qx), qz));
}

// Кватернион -> YPR (градусы). Обратная к YPRDegToQuat.
static void QuatToYPRDeg(const Quat& qin, float* ypr) {
    Quat q = QuatNormalize(qin);
    // элементы матрицы R = Ry*Rx*Rz (для вектор-столбцов)
    float m02 = 2.f * (q.x * q.z + q.w * q.y);
    float m12 = 2.f * (q.y * q.z - q.w * q.x);
    float m22 = 1.f - 2.f * (q.x * q.x + q.y * q.y);
    float m10 = 2.f * (q.x * q.y + q.w * q.z);
    float m11 = 1.f - 2.f * (q.x * q.x + q.z * q.z);
    float m20 = 2.f * (q.x * q.z - q.w * q.y);
    float m00 = 1.f - 2.f * (q.y * q.y + q.z * q.z);

    float sp = -m12;
    sp = std::clamp(sp, -1.f, 1.f);
    ypr[1] = asinf(sp) * kRad2Deg;
    if (fabsf(sp) > 0.99999f) { // gimbal lock: roll в yaw
        ypr[0] = atan2f(-m20, m00) * kRad2Deg;
        ypr[2] = 0.f;
    }
    else {
        ypr[0] = atan2f(m02, m22) * kRad2Deg;
        ypr[2] = atan2f(m10, m11) * kRad2Deg;
    }
}

// GUID в формате файлов игры: "0014AB63-933D-E446-B057-5337D34F7357"
static std::string GenerateGuid() {
    static std::mt19937 rng{ std::random_device{}() };
    std::uniform_int_distribution<uint32_t> dist(0, 15);
    const char* hex = "0123456789ABCDEF";
    const char* pattern = "XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX";
    std::string out;
    for (const char* p = pattern; *p; ++p)
        out += (*p == 'X') ? hex[dist(rng)] : *p;
    return out;
}

static std::string XmlEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        switch (c) {
        case '&':  out += "&amp;";  break;
        case '<':  out += "&lt;";   break;
        case '>':  out += "&gt;";   break;
        case '"':  out += "&quot;"; break;
        case '\'': out += "&apos;"; break;
        default:   out += c;        break;
        }
    }
    return out;
}

static std::string XmlUnescape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '&') {
            if (s.compare(i, 5, "&amp;") == 0) { out += '&'; i += 4; continue; }
            if (s.compare(i, 4, "&lt;") == 0) { out += '<'; i += 3; continue; }
            if (s.compare(i, 4, "&gt;") == 0) { out += '>'; i += 3; continue; }
            if (s.compare(i, 6, "&quot;") == 0) { out += '"'; i += 5; continue; }
            if (s.compare(i, 6, "&apos;") == 0) { out += '\''; i += 5; continue; }
        }
        out += s[i];
    }
    return out;
}

using AttrList = std::vector<std::pair<std::string, std::string>>;

static const std::string* FindAttr(const AttrList& attrs, const char* key) {
    for (auto& kv : attrs)
        if (kv.first == key) return &kv.second;
    return nullptr;
}

static void SetAttr(AttrList& attrs, const char* key, const std::string& val) {
    for (auto& kv : attrs)
        if (kv.first == key) { kv.second = val; return; }
    attrs.emplace_back(key, val);
}

static void RemoveAttr(AttrList& attrs, const char* key) {
    attrs.erase(std::remove_if(attrs.begin(), attrs.end(),
        [key](const std::pair<std::string, std::string>& kv) { return kv.first == key; }),
        attrs.end());
}

// Простейший парсер: вытаскивает элементы <tagName attr="val" ... /> из текста.
// Формат mxml у игры плоский (одна нода = один объект), полноценный XML не нужен.
static std::vector<AttrList> ParseMxmlElements(const std::string& content, const char* tagName) {
    std::vector<AttrList> result;
    const std::string open = std::string("<") + tagName;
    size_t pos = 0;
    while ((pos = content.find(open, pos)) != std::string::npos) {
        // после имени тега должен идти пробельный символ (не props_container и т.п.)
        size_t p = pos + open.size();
        if (p >= content.size() || !isspace((unsigned char)content[p])) { pos = p; continue; }
        size_t end = content.find('>', p);
        if (end == std::string::npos) break;

        AttrList attrs;
        while (p < end) {
            while (p < end && (isspace((unsigned char)content[p]) || content[p] == '/')) ++p;
            if (p >= end) break;
            size_t eq = content.find('=', p);
            if (eq == std::string::npos || eq > end) break;
            std::string key = content.substr(p, eq - p);
            // обрезаем пробелы
            while (!key.empty() && isspace((unsigned char)key.back())) key.pop_back();
            size_t q1 = content.find('"', eq);
            if (q1 == std::string::npos || q1 > end) break;
            size_t q2 = content.find('"', q1 + 1);
            if (q2 == std::string::npos) break;
            attrs.emplace_back(key, XmlUnescape(content.substr(q1 + 1, q2 - q1 - 1)));
            p = q2 + 1;
            if (q2 > end) end = content.find('>', q2); // значение содержало '>' — двигаем конец тега
        }
        result.push_back(std::move(attrs));
        pos = end + 1;
    }
    return result;
}

// Обновляет Pos/YPR/Scale-атрибуты объекта из его актуального трансформа
static void WriteTransformAttrs(MapObject& obj) {
    float pos[3] = { obj.position[0], obj.position[1], obj.position[2] };
    float ypr[3] = { obj.rotation[0], obj.rotation[1], obj.rotation[2] };
    float scl[3] = { obj.scale[0], obj.scale[1], obj.scale[2] };
    if (obj.entity) {
        const Transform& t = obj.entity->transformation;
        pos[0] = t.position.x; pos[1] = t.position.y; pos[2] = t.position.z;
        QuatToYPRDeg(t.rotation, ypr);
        scl[0] = t.scale.x; scl[1] = t.scale.y; scl[2] = t.scale.z;
    }
    SetAttr(obj.attrs, "PosHex", FloatsToHexTriple(pos));
    SetAttr(obj.attrs, "YPRHex", FloatsToHexTriple(ypr));
    const bool unitScale = fabsf(scl[0] - 1.f) < 1e-4f &&
                           fabsf(scl[1] - 1.f) < 1e-4f &&
                           fabsf(scl[2] - 1.f) < 1e-4f;
    if (unitScale) RemoveAttr(obj.attrs, "ScaleHex");
    else           SetAttr(obj.attrs, "ScaleHex", FloatsToHexTriple(scl));
}

// Читает трансформ объекта из атрибутов (после парсинга файла)
static void ReadTransformAttrs(MapObject& obj) {
    if (const std::string* v = FindAttr(obj.attrs, "PosHex")) HexTripleToFloats(*v, obj.position);
    if (const std::string* v = FindAttr(obj.attrs, "YPRHex")) HexTripleToFloats(*v, obj.rotation);
    obj.scale[0] = obj.scale[1] = obj.scale[2] = 1.f;
    if (const std::string* v = FindAttr(obj.attrs, "ScaleHex")) HexTripleToFloats(*v, obj.scale);
}

// Атрибуты нового Entity-объекта (порядок как в файлах игры)
static void InitDefaultEntityAttrs(MapObject& obj) {
    obj.attrs.clear();
    SetAttr(obj.attrs, "Guid", obj.guid);
    if (!obj.name.empty()) SetAttr(obj.attrs, "Name", obj.name);
    SetAttr(obj.attrs, "Def", obj.def);
    SetAttr(obj.attrs, "Model", "@");
    SetAttr(obj.attrs, "Skin", obj.skin.empty() ? "default" : obj.skin);
    SetAttr(obj.attrs, "dust", "true");
    SetAttr(obj.attrs, "disableOccludee", "false");
    SetAttr(obj.attrs, "fadeGroup", "Unknown");
    SetAttr(obj.attrs, "collision", obj.physics ? "true" : "false");
    SetAttr(obj.attrs, "hideInCinematic", "false");
    SetAttr(obj.attrs, "Relationship", "");
    SetAttr(obj.attrs, "Activity", "NONE");
}

// Сериализация одного элемента в строку "  <Tag a="b" ... />"
static void AppendElement(std::string& out, const char* tag, const AttrList& attrs) {
    out += "  <";
    out += tag;
    for (auto& kv : attrs) {
        out += " ";
        out += kv.first;
        out += "=\"";
        out += XmlEscape(kv.second);
        out += "\"";
    }
    out += " />\n";
}

struct PivotDragState {
    bool              active = false;
    Vec3              startPivot = {};
    std::vector<Vec3> startPos;
    std::vector<Quat> startRot;   //нормализованы при захвате
    std::vector<Vec3> startScale;
    float             matrix[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };

    void Begin(Vec3 pivot, const std::vector<EntityStruct*>& ents) {
        startPivot = pivot;
        startPos.clear(); startRot.clear(); startScale.clear();
        startPos.reserve(ents.size()); startRot.reserve(ents.size()); startScale.reserve(ents.size());
        for (auto* e : ents) {
            startPos.push_back(e->transformation.position);
            //нормализуем исходный кватернион
            startRot.push_back(QuatNormalize(e->transformation.rotation));
            Vec3 sc = e->transformation.scale;
            constexpr float kMin = 0.001f;
            sc.x = max(sc.x, kMin); sc.y = max(sc.y, kMin); sc.z = max(sc.z, kMin);
            startScale.push_back(sc);
        }
        Transform pt; pt.position = pivot; pt.scale = { 1,1,1 }; pt.rotation = { 0,0,0,1 };
        TransformToMatrix(pt, matrix);
        active = true;
    }
    void End() {
        active = false;
        startPos.clear(); startRot.clear(); startScale.clear();
    }
};
static PivotDragState s_drag;

void WorldEditor::DrawGizmo() {
    POINT p;
    GetCursorPos(&p);
    ImGuiIO& io = ImGui::GetIO();
    io.MousePos = ImVec2((float)p.x, (float)p.y);

    ImGuiViewport* mainVP = ImGui::GetMainViewport();
    ImGuizmo::AllowAxisFlip(false);
    ImGui::SetNextWindowViewport(mainVP->ID);
    ImGui::SetNextWindowPos(mainVP->Pos);
    ImGui::SetNextWindowSize(mainVP->Size);
    ImGui::SetNextWindowBgAlpha(0.0f);

    // NoInputs обязателен: оверлей на весь экран, без него он всегда "hovered"
    // и io.WantCaptureMouse блокирует выделение кликом. ImGuizmo читает мышь
    // напрямую из io и от window-инпутов не зависит.
    constexpr ImGuiWindowFlags overlayFlags = ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoBackground |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoInputs;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

    if (ImGui::Begin("##gizmo_overlay", nullptr, overlayFlags)) {
        ImGuizmo::SetDrawlist(ImGui::GetWindowDrawList());
        ImGuizmo::SetRect(mainVP->Pos.x, mainVP->Pos.y, mainVP->Size.x, mainVP->Size.y);
        GameCamera* cameraPtr = GetCamera();

        const bool showGizmo = (currentTool == EditorTool::Move ||
            currentTool == EditorTool::Rotate ||
            currentTool == EditorTool::Scale);
        ImGuizmo::OPERATION gizmoOp = ImGuizmo::TRANSLATE;
        if (currentTool == EditorTool::Rotate) gizmoOp = ImGuizmo::ROTATE;
        else if (currentTool == EditorTool::Scale) gizmoOp = ImGuizmo::SCALE;

        const ImGuizmo::MODE gizmoMode = (currentSpace == TransformSpace::Local)
            ? ImGuizmo::LOCAL : ImGuizmo::WORLD;
        currentGizmoMode = gizmoMode;

        if (cameraPtr && !selectedEntities.empty() && showGizmo) {
            constexpr float kMin = 0.001f;

            // Определяем pivot origin (используется и для single, и для multi)
            Vec3 groupCenter = { 0.f, 0.f, 0.f };
            for (auto* ent : selectedEntities) {
                groupCenter.x += ent->transformation.position.x;
                groupCenter.y += ent->transformation.position.y;
                groupCenter.z += ent->transformation.position.z;
            }
            float invN = 1.f / (float)selectedEntities.size();
            groupCenter.x *= invN; groupCenter.y *= invN; groupCenter.z *= invN;

            // CustomPivot доступен и для одного объекта
            const bool useCustomPivot = (currentPivot == PivotMode::CustomPivot && hasPivot);
            Vec3 pivotOrigin = useCustomPivot ? customPivot : groupCenter;

            // =================================================================
            // ОДИН ОБЪЕКТ — без custom pivot: стандартный путь (гизмо на объекте)
            //                с custom pivot: гизмо на pivotOrigin, объект орбитирует
            //
            // ВАЖНО (баг "поворот 180°→45°"): оверлей рендерится СВОИМ циклом с
            // выключенным VSync (OverlayManager Present(0,0)) — сотни кадров в сек,
            // а fSetPos применяется на игровом потоке по тику. Простой путь ниже
            // применяет ПОКАДРОВЫЙ инкремент поворота, читая живой (устаревший)
            // трансформ: за один игровой тик набегает много оверлей-кадров, каждый
            // читает тот же старый поворот, и «последний победил» → доезжает лишь
            // один кадр-инкремент. Translate/Scale в ImGuizmo самокорректируются к
            // абсолютной цели (мышь/старт-скейл), поэтому лаг им не мешает, а ROTATE
            // чисто инкрементный — и теряет кадры. Поэтому ОДИНОЧНЫЙ ПОВОРОТ гоним
            // через абсолютный s_drag-путь (deltaQuat от старта драга), который
            // невосприимчив к устаревшему чтению. Translate/Scale остаются здесь.
            if (selectedEntities.size() == 1 && !useCustomPivot && gizmoOp != ImGuizmo::ROTATE) {
                EntityStruct* entity = selectedEntities[0];
                float objectMatrix[16];
                TransformToMatrix(entity->transformation, objectMatrix);

                DrawGizmoAt(objectMatrix, cameraPtr, mainVP, gizmoOp, gizmoMode);

                if (ImGuizmo::IsUsing()) {
                    float mT[3], mR[3], mS[3];
                    ImGuizmo::DecomposeMatrixToComponents(objectMatrix, mT, mR, mS);
                    Transform t = entity->transformation;
                    t.position = { mT[0], mT[1], mT[2] };
                    t.scale = { max(mS[0], kMin), max(mS[1], kMin), max(mS[2], kMin) };
                    t.rotation = QuatNormalize(MatrixToQuat(objectMatrix));
                    SafeSetPos(entity, t);
                }

                if (s_drag.active) s_drag.End(); // сброс на случай переключения
            }
            // =================================================================
            // ЕДИНЫЙ ПУТЬ ДЛЯ MULTI И SINGLE+CUSTOMPIVOT
            // pivotMatrix живёт в s_drag.matrix между кадрами во время drag,
            // чтобы ImGuizmo накапливал вращение без ресета.
            // Quat извлекается через MatrixToQuatOrtho — Gram-Schmidt защищает
            // от дрейфа колонок матрицы при больших углах (>90°).
            // =================================================================
            else {
                bool isDragging = false;

                // Одиночный объект с custom pivot: PivotMode::Single не имеет смысла,
                // всегда орбитируем вокруг customPivot
                const bool isSingleObj = (selectedEntities.size() == 1);

                if (!s_drag.active) {
                    // Между drag'ами — переинициализируем матрицу в актуальный origin
                    Transform pt; pt.position = pivotOrigin; pt.scale = { 1,1,1 }; pt.rotation = { 0,0,0,1 };
                    TransformToMatrix(pt, s_drag.matrix);
                }

                DrawGizmoAt(s_drag.matrix, cameraPtr, mainVP, gizmoOp, gizmoMode);
                isDragging = ImGuizmo::IsUsing();

                if (isDragging) {
                    if (!s_drag.active)
                        s_drag.Begin(pivotOrigin, selectedEntities);

                    const int safeN = (int)min(selectedEntities.size(), s_drag.startPos.size());
                    float mT[3], mR[3], mS[3];
                    ImGuizmo::DecomposeMatrixToComponents(s_drag.matrix, mT, mR, mS);

                    if (gizmoOp == ImGuizmo::TRANSLATE) {
                        Vec3 delta = { mT[0] - s_drag.startPivot.x,
                                       mT[1] - s_drag.startPivot.y,
                                       mT[2] - s_drag.startPivot.z };
                        for (int i = 0; i < safeN; ++i) {
                            Transform t = selectedEntities[i]->transformation;
                            t.position = { s_drag.startPos[i].x + delta.x,
                                           s_drag.startPos[i].y + delta.y,
                                           s_drag.startPos[i].z + delta.z };
                            SafeSetPos(selectedEntities[i], t);
                        }
                    }
                    else if (gizmoOp == ImGuizmo::ROTATE) {
                        //чистый quat без дрейфа матрицы
                        Quat deltaQuat = QuatNormalize(MatrixToQuatOrtho(s_drag.matrix));

                        for (int i = 0; i < safeN; ++i) {
                            Transform t = selectedEntities[i]->transformation;

                            if (!isSingleObj && currentPivot == PivotMode::Single) {
                                //крутится на месте в сингле
                                Quat r = (gizmoMode == ImGuizmo::WORLD)
                                    ? QuatMul(deltaQuat, s_drag.startRot[i])
                                    : QuatMul(s_drag.startRot[i], deltaQuat);
                                t.rotation = QuatNormalize(r);
                            }
                            else {
                                // Center / CustomPivot / single+pivot: орбита вокруг pivot'а
                                Vec3 offset = { s_drag.startPos[i].x - s_drag.startPivot.x,
                                                s_drag.startPos[i].y - s_drag.startPivot.y,
                                                s_drag.startPos[i].z - s_drag.startPivot.z };
                                // Используем RotateByQuat — не зависит от дрейфа матрицы
                                Vec3 rotOff = RotateByQuat(deltaQuat, offset);
                                t.position = { s_drag.startPivot.x + rotOff.x,
                                               s_drag.startPivot.y + rotOff.y,
                                               s_drag.startPivot.z + rotOff.z };
                                Quat r = (gizmoMode == ImGuizmo::WORLD)
                                    ? QuatMul(deltaQuat, s_drag.startRot[i])
                                    : QuatMul(s_drag.startRot[i], deltaQuat);
                                t.rotation = QuatNormalize(r);
                            }
                            SafeSetPos(selectedEntities[i], t);
                        }
                    }
                    else if (gizmoOp == ImGuizmo::SCALE) {
                        mS[0] = max(mS[0], kMin);
                        mS[1] = max(mS[1], kMin);
                        mS[2] = max(mS[2], kMin);

                        for (int i = 0; i < safeN; ++i) {
                            Transform t = selectedEntities[i]->transformation;
                            if (!isSingleObj && currentPivot == PivotMode::Single) {
                            }
                            else {
                                Vec3 offset = { s_drag.startPos[i].x - s_drag.startPivot.x,
                                                s_drag.startPos[i].y - s_drag.startPivot.y,
                                                s_drag.startPos[i].z - s_drag.startPivot.z };
                                t.position = { s_drag.startPivot.x + offset.x * mS[0],
                                               s_drag.startPivot.y + offset.y * mS[1],
                                               s_drag.startPivot.z + offset.z * mS[2] };
                            }
                            t.scale = { max(s_drag.startScale[i].x * mS[0], kMin),
                                        max(s_drag.startScale[i].y * mS[1], kMin),
                                        max(s_drag.startScale[i].z * mS[2], kMin) };
                            SafeSetPos(selectedEntities[i], t);
                        }
                    }
                }

                if (!isDragging && s_drag.active)
                    s_drag.End();
            }

        }

        if (cameraPtr) {
            ImDrawList* dl = ImGui::GetWindowDrawList();

            //выбранные объекты
            for (EntityStruct* ent : selectedEntities) {
                if (!ent) continue;
                ImVec2 sp;
                if (WorldToScreen(ent->transformation.position, cameraPtr, sp)) {
                    dl->AddCircleFilled(sp, 7.f, IM_COL32(0, 0, 0, 220));
                    dl->AddCircleFilled(sp, 5.f, IM_COL32(255, 220, 0, 255));
                }
            }

            //пиво поин
            if (hasPivot) {
                ImVec2 sp;
                if (WorldToScreen(customPivot, cameraPtr, sp)) {
                    dl->AddCircleFilled(sp, 9.f, IM_COL32(0, 0, 0, 220));
                    dl->AddCircleFilled(sp, 7.f, IM_COL32(220, 50, 50, 255));
                    dl->AddCircleFilled(sp, 2.5f, IM_COL32(255, 200, 200, 255));
                }
            }

#ifdef XRAY_VIZUALIZE
            //рисуем линии между точками последнего xray-выстрела
            if (xraySelect && xrayHitChain.size() >= 2) {
                for (int i = 0; i + 1 < (int)xrayHitChain.size(); ++i) {
                    ImVec2 a, b;
                    bool aOk = WorldToScreen(xrayHitChain[i], cameraPtr, a);
                    bool bOk = WorldToScreen(xrayHitChain[i + 1], cameraPtr, b);
                    if (aOk && bOk) {
                        dl->AddLine(a, b, IM_COL32(100, 200, 255, 180), 1.5f);
                        dl->AddCircleFilled(b, 3.f, IM_COL32(100, 200, 255, 220));
                    }
                }
                ImVec2 entry;
                if (WorldToScreen(xrayHitChain[0], cameraPtr, entry))
                    dl->AddCircleFilled(entry, 4.f, IM_COL32(255, 255, 100, 220));
            }
#endif
        }
    }

    ImGui::End();
    ImGui::PopStyleVar(2);
}


////////////=========== SAVE / LOAD ============////////////

static bool ReadWholeFile(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

static bool WriteWholeFile(const std::string& path, const std::string& data) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(data.data(), (std::streamsize)data.size());
    return f.good();
}

// Диалог выбора файла. OFN_NOCHANGEDIR обязателен — игра зависит от своего cwd.
static std::string MxmlFileDialog(HWND owner, bool save, const char* defaultName) {
    char buf[MAX_PATH] = "";
    if (defaultName) snprintf(buf, sizeof(buf), "%s", defaultName);
    OPENFILENAMEA ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = "Map XML (*.mxml;*.xml)\0*.mxml;*.xml\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = buf;
    ofn.nMaxFile = sizeof(buf);
    ofn.lpstrDefExt = "mxml";
    ofn.Flags = OFN_NOCHANGEDIR | (save ? OFN_OVERWRITEPROMPT
                                        : (OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST));
    BOOL ok = save ? GetSaveFileNameA(&ofn) : GetOpenFileNameA(&ofn);
    return ok ? std::string(buf) : std::string();
}

// scene.mxml: <EntityContainer> / <Entity ... />
bool WorldEditor::SaveSceneFile(const std::string& path) {
    std::string out = "<?xml version=\"1.0\"?>\n<EntityContainer>\n";
    int count = 0;
    for (auto& obj : mapObjects) {
        if (obj.isProp) continue;
        if (obj.guid.empty()) obj.guid = GenerateGuid();
        if (obj.attrs.empty()) InitDefaultEntityAttrs(obj);
        SetAttr(obj.attrs, "Guid", obj.guid);
        if (!obj.name.empty()) SetAttr(obj.attrs, "Name", obj.name);
        else                   RemoveAttr(obj.attrs, "Name");
        if (!obj.def.empty())  SetAttr(obj.attrs, "Def", obj.def);
        if (!obj.skin.empty()) SetAttr(obj.attrs, "Skin", obj.skin);
        // collision есть не у всех классов (свет/декали) — не навязываем его,
        // но если он был в файле или физику выключили, пишем актуальное значение
        if (FindAttr(obj.attrs, "collision") || !obj.physics)
            SetAttr(obj.attrs, "collision", obj.physics ? "true" : "false");
        WriteTransformAttrs(obj);
        AppendElement(out, "Entity", obj.attrs);
        ++count;
    }
    out += "</EntityContainer>\n";
    if (!WriteWholeFile(path, out)) {
        UpdateStatusBar("Save failed: cannot write file", ImVec4(1.f, 0.2f, 0.2f, 1.f));
        return false;
    }
    char msg[300];
    snprintf(msg, sizeof(msg), "Saved %d entities -> %s", count, path.c_str());
    UpdateStatusBar(msg, ImVec4(0.2f, 1.f, 0.2f, 1.f));
    return true;
}

// props.mxml: <props_container> / <instance ... />
bool WorldEditor::SavePropsFile(const std::string& path) {
    std::string out = "<?xml version=\"1.0\"?>\n<props_container>\n";
    int count = 0;
    for (auto& obj : mapObjects) {
        if (!obj.isProp) continue;
        if (obj.guid.empty()) obj.guid = GenerateGuid();
        if (obj.attrs.empty()) {
            // новый проп, созданный в редакторе: def хранит ClassID
            SetAttr(obj.attrs, "Guid", obj.guid);
            SetAttr(obj.attrs, "ClassID", obj.def);
            SetAttr(obj.attrs, "Name", obj.name);
        }
        SetAttr(obj.attrs, "Guid", obj.guid);
        if (!obj.name.empty()) SetAttr(obj.attrs, "Name", obj.name);
        WriteTransformAttrs(obj);
        // пустой SkinName не пишем — реальные props.mxml его опускают
        if (!obj.skin.empty())            SetAttr(obj.attrs, "SkinName", obj.skin);
        else                              RemoveAttr(obj.attrs, "SkinName");
        // не трогаем неизвестные значения CollisionType — только наш Disabled
        const std::string* ct = FindAttr(obj.attrs, "CollisionType");
        if (!obj.physics)                     SetAttr(obj.attrs, "CollisionType", "Disabled");
        else if (ct && *ct == "Disabled")     RemoveAttr(obj.attrs, "CollisionType");
        AppendElement(out, "instance", obj.attrs);
        ++count;
    }
    out += "</props_container>\n";
    if (!WriteWholeFile(path, out)) {
        UpdateStatusBar("Save failed: cannot write file", ImVec4(1.f, 0.2f, 0.2f, 1.f));
        return false;
    }
    char msg[300];
    snprintf(msg, sizeof(msg), "Saved %d props -> %s", count, path.c_str());
    UpdateStatusBar(msg, ImVec4(0.2f, 1.f, 0.2f, 1.f));
    return true;
}

// Загружает scene.mxml или props.mxml (тип определяется по корневому тегу).
// Entity-объекты спавнятся в мир по Def, инстансы пропов остаются в списке
// (их нельзя заспавнить по Def) и при сохранении уходят в файл без потерь.
bool WorldEditor::LoadMxmlFile(const std::string& path) {
    std::string content;
    if (!ReadWholeFile(path, content)) {
        UpdateStatusBar("Load failed: cannot read file", ImVec4(1.f, 0.2f, 0.2f, 1.f));
        return false;
    }

    const bool isProps = content.find("<props_container") != std::string::npos;
    const bool isScene = content.find("<EntityContainer") != std::string::npos;
    if (!isProps && !isScene) {
        UpdateStatusBar("Load failed: not a scene.mxml / props.mxml", ImVec4(1.f, 0.2f, 0.2f, 1.f));
        return false;
    }

    // выкидываем старые объекты этой категории (заспавненные — деспавним)
    {
        for (auto& o : mapObjects) {
            if (o.isProp != isProps || !o.entity) continue;
            selectedEntities.erase(std::remove(selectedEntities.begin(), selectedEntities.end(), o.entity),
                selectedEntities.end());
            QueueEngineRemove(o.engineName, o.entity);
            o.entity = nullptr;
        }
        mapObjects.erase(std::remove_if(mapObjects.begin(), mapObjects.end(),
            [isProps](const MapObject& o) { return o.isProp == isProps; }),
            mapObjects.end());
    }

    auto elements = ParseMxmlElements(content, isProps ? "instance" : "Entity");
    int total = 0;

    std::vector<PendingSpawn> newPendings;

    for (auto& attrs : elements) {
        MapObject obj;
        obj.attrs = std::move(attrs);
        obj.isProp = isProps;
        if (const std::string* v = FindAttr(obj.attrs, "Guid")) obj.guid = *v;
        if (obj.guid.empty()) obj.guid = GenerateGuid();
        if (const std::string* v = FindAttr(obj.attrs, "Name")) obj.name = *v;
        ReadTransformAttrs(obj);

        if (isProps) {
            if (const std::string* v = FindAttr(obj.attrs, "ClassID")) obj.def = *v;
            obj.entityClass = "PropInstance";
            if (const std::string* v = FindAttr(obj.attrs, "SkinName")) obj.skin = *v;
            const std::string* ct = FindAttr(obj.attrs, "CollisionType");
            obj.physics = !(ct && *ct == "Disabled");
            if (obj.name.empty()) obj.name = "prop_" + obj.guid.substr(0, 8);
        }
        else {
            if (const std::string* v = FindAttr(obj.attrs, "Def")) obj.def = *v;
            RegisterDef(obj.def); // деф из scene.mxml — в каталог
            obj.entityClass = obj.def;
            if (const std::string* v = FindAttr(obj.attrs, "Skin")) obj.skin = *v;
            const std::string* col = FindAttr(obj.attrs, "collision");
            obj.physics = !(col && *col == "false");
            // obj.name намеренно НЕ дефолтим в def: Name пишется в файл только
            // если он был в оригинале или объект переименовали

            Transform t;
            t.position = { obj.position[0], obj.position[1], obj.position[2] };
            t.rotation = YPRDegToQuat(obj.rotation);
            t.scale = { obj.scale[0], obj.scale[1], obj.scale[2] };
            newPendings.push_back(MakePendingSpawn(obj.guid, obj.def, t));
        }
        ++total;
        mapObjects.push_back(std::move(obj));
    }

    // спавн раздаёт ProcessPendingSpawns (каскад каналов, рассылка порциями)
    for (auto& p : newPendings)
        g_pendingSpawns.push_back(std::move(p));

    if (isProps) g_propsPath = path; else g_scenePath = path;

    char msg[300];
    if (isProps)
        snprintf(msg, sizeof(msg), "Loaded %d props from %s", total, path.c_str());
    else
        snprintf(msg, sizeof(msg), "Loaded %d entities from %s (spawning...)", total, path.c_str());
    UpdateStatusBar(msg, ImVec4(0.2f, 1.f, 0.2f, 1.f));
    return true;
}

static bool AnyObjects(bool props) {
    for (auto& o : mapObjects) if (o.isProp == props) return true;
    return false;
}

void WorldEditor::DoSave() {
    bool didSomething = false;
    if (AnyObjects(false)) {
        std::string path = g_scenePath;
        if (path.empty()) path = MxmlFileDialog(target, true, "scene.mxml");
        if (!path.empty() && SaveSceneFile(path)) { g_scenePath = path; didSomething = true; }
    }
    if (AnyObjects(true)) {
        std::string path = g_propsPath;
        if (path.empty()) path = MxmlFileDialog(target, true, "props.mxml");
        if (!path.empty() && SavePropsFile(path)) { g_propsPath = path; didSomething = true; }
    }
    if (!didSomething && !AnyObjects(false) && !AnyObjects(true))
        UpdateStatusBar("Nothing to save", ImVec4(1.f, 0.8f, 0.2f, 1.f));
}

void WorldEditor::DoSaveAs() {
    std::string path = MxmlFileDialog(target, true, "scene.mxml");
    if (path.empty()) return;
    if (SaveSceneFile(path)) g_scenePath = path;
}

// Сохраняет карту целиком: scene.mxml + props.mxml рядом
void WorldEditor::DoSaveMap() {
    std::string scenePath = MxmlFileDialog(target, true, "scene.mxml");
    if (scenePath.empty()) return;
    if (SaveSceneFile(scenePath)) g_scenePath = scenePath;
    if (AnyObjects(true)) {
        std::string propsPath = scenePath;
        size_t slash = propsPath.find_last_of("\\/");
        propsPath = (slash == std::string::npos) ? "props.mxml"
            : propsPath.substr(0, slash + 1) + "props.mxml";
        if (SavePropsFile(propsPath)) g_propsPath = propsPath;
    }
}

void WorldEditor::DoLoad() {
    std::string path = MxmlFileDialog(target, false, nullptr);
    if (path.empty()) return;
    LoadMxmlFile(path);
    SyncHierarchyFromSelection();
}

////////////=========== ВЫДЕЛЕНИЕ: ИЕРАРХИЯ <-> МИР ============////////////

void WorldEditor::SyncSelectionFromHierarchy() {
    selectedEntities.clear();
    for (auto& o : mapObjects)
        if (o.selected && o.entity)
            selectedEntities.push_back(o.entity);
}

void WorldEditor::SyncHierarchyFromSelection() {
    for (auto& o : mapObjects)
        o.selected = o.entity != nullptr &&
        std::find(selectedEntities.begin(), selectedEntities.end(), o.entity) != selectedEntities.end();
}

// Удаляет выделенные объекты (или объект contextIndex, если выделения нет),
// деспавня их из мира через главный поток игры
void WorldEditor::DeleteSelectedObjects(int contextIndex) {
    bool anySelected = false;
    for (auto& o : mapObjects) if (o.selected) { anySelected = true; break; }

    std::vector<MapObject> keep;
    keep.reserve(mapObjects.size());
    for (int i = 0; i < (int)mapObjects.size(); ++i) {
        const bool doomed = anySelected ? mapObjects[i].selected : (i == contextIndex);
        if (doomed) {
            MapObject& o = mapObjects[i];
            if (o.entity) {
                selectedEntities.erase(std::remove(selectedEntities.begin(), selectedEntities.end(), o.entity),
                    selectedEntities.end());
                QueueEngineRemove(o.engineName, o.entity);
                o.entity = nullptr;
            }
        }
        else keep.push_back(std::move(mapObjects[i]));
    }
    mapObjects.swap(keep);
}

void WorldEditor::DuplicateSelectedObjects(int contextIndex) {
    bool anySelected = false;
    for (auto& o : mapObjects) if (o.selected) { anySelected = true; break; }

    std::vector<MapObject> copies;
    struct DupReq { std::string guid, def; Transform t; };
    std::vector<DupReq> spawns;
    for (int i = 0; i < (int)mapObjects.size(); ++i) {
        auto& src = mapObjects[i];
        if (!(anySelected ? src.selected : (i == contextIndex))) continue;
        MapObject cp = src;
        cp.name += "_copy";
        cp.selected = false;
        cp.guid = GenerateGuid();
        cp.entity = nullptr;
        if (src.entity && !cp.isProp && !cp.def.empty())
            spawns.push_back({ cp.guid, cp.def, src.entity->transformation });
        copies.push_back(std::move(cp));
    }
    // сперва кладём копии в список (привязка ищет по guid), потом спавним
    for (auto& cp : copies) mapObjects.push_back(std::move(cp));
    for (auto& r : spawns)
        QueueLuaSpawn(r.guid, r.def, r.t);
}

// Hide = деспавн (трансформ кэшируется в записи), Show = респавн по def.
// У движка не нашлось свойства видимости, поэтому честный despawn/respawn.
void WorldEditor::SetObjectVisible(MapObject& obj, bool visible) {
    if (visible == obj.visible) return;
    obj.visible = visible;

    if (!visible && obj.entity) {
        // кэшируем актуальный трансформ, чтобы респавн и сохранение не потеряли его
        const Transform& t = obj.entity->transformation;
        obj.position[0] = t.position.x; obj.position[1] = t.position.y; obj.position[2] = t.position.z;
        QuatToYPRDeg(t.rotation, obj.rotation);
        obj.scale[0] = t.scale.x; obj.scale[1] = t.scale.y; obj.scale[2] = t.scale.z;

        EntityStruct* e = obj.entity;
        obj.entity = nullptr;
        selectedEntities.erase(std::remove(selectedEntities.begin(), selectedEntities.end(), e),
            selectedEntities.end());
        QueueEngineRemove(obj.engineName, e);
    }
    else if (visible && !obj.entity && !obj.isProp && !obj.def.empty()) {
        Transform t;
        t.position = { obj.position[0], obj.position[1], obj.position[2] };
        t.rotation = YPRDegToQuat(obj.rotation);
        t.scale = { obj.scale[0], obj.scale[1], obj.scale[2] };
        QueueLuaSpawn(obj.guid, obj.def, t);
    }
}

// Применяет obj.physics к живой entity через свойство "collision"
// (тот же ключ использует V2-переспавн пропов в micro.cpp)
void WorldEditor::ApplyObjectPhysics(MapObject& obj) {
    if (!obj.entity) return;
    EntityStruct* e = obj.entity;
    const bool phys = obj.physics;
    GameLoopWork::PushFuncToMainThread([e, phys]() {
        try { SetProperty(e, "collision", phys ? "true" : "false"); }
        catch (...) { printf("WorldEditor: exception in SetProperty(collision)\n"); }
        });
}

#define TOOLBAR_HEIGHT 35.0f

#define NSTK_EDITOR_TITLE "Neostick Map Editor"
#define NSTK_TOOLBAR_TITLE "Neostick Map Toolbar"
#define NSTK_HIERARCHY_TITLE "Neostick Map Hierarchy"


#define SIDEBAR_WIDTH 42.0f

void WorldEditor::ApplyPreset(LayoutPreset preset) {
    RECT rect;
    GetClientRect(target, &rect);

    POINT topLeft = { 0, 0 };
    ClientToScreen(target, &topLeft);

    float tX = static_cast<float>(topLeft.x);
    float tY = static_cast<float>(topLeft.y);
    float tW = static_cast<float>(rect.right - rect.left);
    float tH = static_cast<float>(rect.bottom - rect.top);

    float toolbarH = TOOLBAR_HEIGHT;
    float usableH = tH - toolbarH;
#ifdef BLENDER_PANEL
    float sidebarW = SIDEBAR_WIDTH;
    float usableW = tW - sidebarW;
#endif

    if (preset == LayoutPreset::Lunacy) {
#ifdef BLENDER_PANEL
        float leftPanelW = usableW * 0.25f;
        float rightPanelW = usableW * 0.25f;

        ImGui::SetWindowPos(NSTK_HIERARCHY_TITLE, ImVec2(tX + sidebarW, tY + toolbarH), ImGuiCond_Always);
        ImGui::SetWindowSize(NSTK_HIERARCHY_TITLE, ImVec2(leftPanelW, usableH), ImGuiCond_Always);
#else
        float leftPanelW = tW * 0.15f;
        float rightPanelW = tW * 0.15f;
        ImGui::SetWindowPos(NSTK_HIERARCHY_TITLE, ImVec2(tX, tY + toolbarH), ImGuiCond_Always);
        ImGui::SetWindowSize(NSTK_HIERARCHY_TITLE, ImVec2(leftPanelW, usableH), ImGuiCond_Always);
#endif

        ImGui::SetWindowPos(NSTK_EDITOR_TITLE, ImVec2(tX + tW - rightPanelW, tY + toolbarH), ImGuiCond_Always);
        ImGui::SetWindowSize(NSTK_EDITOR_TITLE, ImVec2(rightPanelW, usableH), ImGuiCond_Always);
    }
    else if (preset == LayoutPreset::Blender) {
        float rightPanelW = tW * 0.20f;
        float halfH = usableH * 0.5f;

        ImGui::SetWindowPos(NSTK_HIERARCHY_TITLE, ImVec2(tX + tW - rightPanelW, tY + toolbarH), ImGuiCond_Always);
        ImGui::SetWindowSize(NSTK_HIERARCHY_TITLE, ImVec2(rightPanelW, halfH), ImGuiCond_Always);

        ImGui::SetWindowPos(NSTK_EDITOR_TITLE, ImVec2(tX + tW - rightPanelW, tY + toolbarH + halfH), ImGuiCond_Always);
        ImGui::SetWindowSize(NSTK_EDITOR_TITLE, ImVec2(rightPanelW, halfH), ImGuiCond_Always);
    }
}
#ifdef BLENDER_PANEL
void WorldEditor::DrawLeftSidebar() {
    ImGuiViewport* viewport = ImGui::GetMainViewport();

    const int buttonCount = 4;
    const float buttonSize = SIDEBAR_WIDTH - 8.0f;
    const float spacing = 8.0f;
    const float paddingY = 10.0f;
    const float marginX = 8.0f;
    const float marginY = 8.0f;

    float windowHeight = (buttonCount * buttonSize) + ((buttonCount - 1) * spacing) + (paddingY * 2);

    ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x + marginX, viewport->Pos.y + TOOLBAR_HEIGHT + marginY));
    ImGui::SetNextWindowSize(ImVec2(SIDEBAR_WIDTH, windowHeight));

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4, paddingY));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, spacing));

    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.12f, 0.12f, 0.12f, 0.90f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.0f, 0.0f, 0.0f, 0.5f));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar
        | ImGuiWindowFlags_NoResize
        | ImGuiWindowFlags_NoMove
        | ImGuiWindowFlags_NoScrollbar
        | ImGuiWindowFlags_NoSavedSettings;

    if (ImGui::Begin("##LeftSidebar", nullptr, flags)) {
        auto ToolButton = [&](EditorTool tool, const char* icon, const char* label) {
            bool isActive = (currentTool == tool);

            if (isActive) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.17f, 0.39f, 0.65f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.47f, 0.78f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.28f, 0.56f, 0.90f, 1.0f));
            }
            else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1, 1, 1, 0.1f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1, 1, 1, 0.2f));
            }

            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f); // Скругление самих кнопок

            if (ImGui::Button(icon, ImVec2(buttonSize, buttonSize))) {
                currentTool = tool;
            }

            if (ImGui::IsItemHovered()) ImGui::SetTooltip(label);

            ImGui::PopStyleVar();
            ImGui::PopStyleColor(3);
            };

        ToolButton(EditorTool::Select, (const char*)u8"\uE257", "Select (W)");
        ToolButton(EditorTool::Move, (const char*)u8"\uE121", "Move (G)");
        ToolButton(EditorTool::Rotate, (const char*)u8"\uE144", "Rotate (R)");
        ToolButton(EditorTool::Scale, (const char*)u8"\uE2EC", "Scale (S)");
    }

    ImGui::End();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(4);
}
#endif



// case-insensitive substring (пустая игла = совпадает всегда)
static bool StrContainsCI(const std::string& hay, const char* needle) {
    if (!needle || !needle[0]) return true;
    std::string h = hay, n = needle;
    std::transform(h.begin(), h.end(), h.begin(), [](unsigned char c) { return (char)::tolower(c); });
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return (char)::tolower(c); });
    return h.find(n) != std::string::npos;
}

// Правая панель Create Object: поиск + избранное + группы + список. Клик по
// имени подставляет его в поле Def. ПКМ по строке — задать группу / удалить.
static void DrawDefBrowserPanel() {
    if (!g_defCatalogLoaded) LoadDefCatalog();

    ImGui::Text("Def Browser");
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##defsearch", "search...", g_defSearch, IM_ARRAYSIZE(g_defSearch));

    const bool canAdd = createDef[0] != '\0';
    if (!canAdd) ImGui::BeginDisabled();
    if (ImGui::Button("+ Add 'Def' to favourites", ImVec2(-1, 0))) {
        RegisterDef(createDef);
        for (auto& e : g_defCatalog) if (e.name == createDef) e.favourite = true;
        SaveDefCatalog();
    }
    if (!canAdd) ImGui::EndDisabled();
    ImGui::Separator();

    int pendingRemove = -1;
    ImGui::BeginChild("##deflist", ImVec2(0, 0), false);

    if (g_defCatalog.empty())
        ImGui::TextWrapped("Empty. Spawn or load objects to fill this list, or type a Def above and press '+ Add'.");

    auto pass = [&](const DefCatEntry& e) {
        return StrContainsCI(e.name, g_defSearch) || StrContainsCI(e.group, g_defSearch);
    };

    auto row = [&](int idx) {
        DefCatEntry& e = g_defCatalog[idx];
        ImGui::PushID(idx);
        if (ImGui::SmallButton(e.favourite ? "*" : "o")) { e.favourite = !e.favourite; SaveDefCatalog(); }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(e.favourite ? "Unfavourite" : "Favourite");
        ImGui::SameLine();
        const bool sel = (strcmp(createDef, e.name.c_str()) == 0);
        if (ImGui::Selectable(e.name.c_str(), sel))
            strncpy_s(createDef, e.name.c_str(), IM_ARRAYSIZE(createDef) - 1);
        if (ImGui::IsItemHovered() && !e.group.empty()) ImGui::SetTooltip("group: %s", e.group.c_str());
        if (ImGui::BeginPopupContextItem("row")) {
            ImGui::TextDisabled("%s", e.name.c_str());
            ImGui::SetNextItemWidth(160);
            ImGui::InputTextWithHint("##grp", "group name", g_defGroupBuf, IM_ARRAYSIZE(g_defGroupBuf));
            if (ImGui::Button("Set group")) { e.group = g_defGroupBuf; SaveDefCatalog(); ImGui::CloseCurrentPopup(); }
            ImGui::SameLine();
            if (ImGui::Button("Clear")) { e.group.clear(); SaveDefCatalog(); ImGui::CloseCurrentPopup(); }
            ImGui::Separator();
            if (ImGui::Button("Remove from catalog")) { pendingRemove = idx; ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        }
        ImGui::PopID();
    };

    // 1) Favourites (float to top, показываем только тут)
    bool anyFav = false;
    for (auto& e : g_defCatalog) if (e.favourite && pass(e)) { anyFav = true; break; }
    if (anyFav && ImGui::CollapsingHeader("Favourites", ImGuiTreeNodeFlags_DefaultOpen))
        for (int i = 0; i < (int)g_defCatalog.size(); ++i)
            if (g_defCatalog[i].favourite && pass(g_defCatalog[i])) row(i);

    // 2) группы (непустые, уникальные, сортированы) — без избранных
    std::vector<std::string> groups;
    for (auto& e : g_defCatalog)
        if (!e.group.empty() && !e.favourite &&
            std::find(groups.begin(), groups.end(), e.group) == groups.end())
            groups.push_back(e.group);
    std::sort(groups.begin(), groups.end());
    for (auto& g : groups) {
        bool any = false;
        for (auto& e : g_defCatalog) if (!e.favourite && e.group == g && pass(e)) { any = true; break; }
        if (!any) continue;
        if (ImGui::CollapsingHeader(g.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
            for (int i = 0; i < (int)g_defCatalog.size(); ++i)
                if (!g_defCatalog[i].favourite && g_defCatalog[i].group == g && pass(g_defCatalog[i])) row(i);
    }

    // 3) ungrouped — без избранных
    bool anyUn = false;
    for (auto& e : g_defCatalog) if (!e.favourite && e.group.empty() && pass(e)) { anyUn = true; break; }
    if (anyUn && ImGui::CollapsingHeader("Ungrouped", ImGuiTreeNodeFlags_DefaultOpen))
        for (int i = 0; i < (int)g_defCatalog.size(); ++i)
            if (!g_defCatalog[i].favourite && g_defCatalog[i].group.empty() && pass(g_defCatalog[i])) row(i);

    // ---- Все дефы движка (перечисление по кнопке) -------------------------
    ImGui::Separator();
    if (!g_engineDefsLoaded) {
        if (ImGui::Button("Load all engine defs", ImVec2(-1, 0))) {
            std::vector<std::pair<std::string, std::string>> defs;
            EnumerateDefs(defs);
            g_engineDefsByClass.clear();
            int shown = 0;
            for (auto& d : defs) {
                if (d.first.rfind("RC_", 0) == 0) continue; // синтетические V2-пропсы — шум
                g_engineDefsByClass[d.second.empty() ? "(no class)" : d.second].push_back(d.first);
                ++shown;
            }
            for (auto& kv : g_engineDefsByClass) {
                std::sort(kv.second.begin(), kv.second.end());
                kv.second.erase(std::unique(kv.second.begin(), kv.second.end()), kv.second.end());
            }
            g_engineDefsCount = shown;
            g_engineDefsLoaded = true;
        }
    }
    else {
        ImGui::Text("Engine defs: %d in %d classes", g_engineDefsCount, (int)g_engineDefsByClass.size());
        ImGui::SameLine();
        if (ImGui::SmallButton("Reload")) { g_engineDefsLoaded = false; g_engineDefsByClass.clear(); }

        auto isFav = [&](const std::string& name) {
            for (auto& e : g_defCatalog) if (e.name == name) return e.favourite;
            return false;
        };

        for (auto& kv : g_engineDefsByClass) {
            const std::string& cls = kv.first;
            const bool classMatches = StrContainsCI(cls, g_defSearch);
            bool any = classMatches;
            if (!any)
                for (auto& nm : kv.second) if (StrContainsCI(nm, g_defSearch)) { any = true; break; }
            if (!any) continue;

            char hdr[192];
            snprintf(hdr, sizeof(hdr), "%s (%d)###ecls_%s", cls.c_str(), (int)kv.second.size(), cls.c_str());
            if (ImGui::CollapsingHeader(hdr)) {
                // видимые (с учётом поиска) имена этого класса -> клиппер, чтобы
                // не рисовать тысячи Selectable каждый кадр для больших классов
                static std::vector<const std::string*> vis;
                vis.clear();
                for (auto& nm : kv.second)
                    if (classMatches || StrContainsCI(nm, g_defSearch)) vis.push_back(&nm);

                ImGuiListClipper clip;
                clip.Begin((int)vis.size());
                while (clip.Step()) {
                    for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                        const std::string& nm = *vis[i];
                        ImGui::PushID(vis[i]);
                        if (ImGui::SmallButton(isFav(nm) ? "*" : "o")) ToggleFavourite(nm);
                        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Add/remove favourite");
                        ImGui::SameLine();
                        const bool sel = (strcmp(createDef, nm.c_str()) == 0);
                        if (ImGui::Selectable(nm.c_str(), sel))
                            strncpy_s(createDef, nm.c_str(), IM_ARRAYSIZE(createDef) - 1);
                        ImGui::PopID();
                    }
                }
            }
        }
    }

    ImGui::EndChild();

    if (pendingRemove >= 0 && pendingRemove < (int)g_defCatalog.size()) {
        g_defCatalog.erase(g_defCatalog.begin() + pendingRemove);
        SaveDefCatalog();
    }
}

void WorldEditor::DrawCreateModal() {
    if (!showCreateModal) return;

    ImGui::OpenPopup("Create Object##modal");

    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(660, 420), ImGuiCond_Appearing);

    if (ImGui::BeginPopupModal("Create Object##modal", &showCreateModal,
        ImGuiWindowFlags_NoSavedSettings))
    {
        // ЛЕВАЯ колонка: поля + кнопки. Ширина фикс, чтобы браузер занял остаток.
        const float leftW = 300.f;
        ImGui::BeginChild("##createLeft", ImVec2(leftW, 0), false);
        {
            ImGui::Text("Object Name");
            ImGui::SetNextItemWidth(-1);
            ImGui::InputText("##CName", createName, IM_ARRAYSIZE(createName));

            ImGui::Spacing();
            ImGui::Text("Def  (cannot be changed later)");
            ImGui::SetNextItemWidth(-1);
            ImGui::InputText("##CDef", createDef, IM_ARRAYSIZE(createDef));

            if (EditorV2Enabled) {
                ImGui::Spacing();
                ImGui::Checkbox("Is Prop (record only, saved to props.mxml)", &createIsProp);
            }

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            float btnW = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;

            if (ImGui::Button("Create", ImVec2(btnW, 0))) {
                const char* mobName = (createName[0] != '\0') ? createName : nullptr;
                SpawnEntity(GetCamera(), createDef,
                    EditorV2Enabled ? createIsProp : false,
                    g_spawnDistance, mobName);

                // Shift+Create — окно НЕ закрываем и поля (Def/имя) сохраняем,
                // чтобы быстро наспавнить много объектов подряд без переоткрытия.
                if (!ImGui::GetIO().KeyShift) {
                    strncpy_s(createName, "New Object", IM_ARRAYSIZE(createName));
                    createDef[0] = '\0';
                    createIsProp = false;
                    showCreateModal = false;
                    ImGui::CloseCurrentPopup();
                }
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Hold Shift to create multiple without closing");

            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(btnW, 0))) {
                showCreateModal = false;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndChild();

        ImGui::SameLine();

        // ПРАВАЯ колонка: браузер дефов
        ImGui::BeginChild("##createRight", ImVec2(0, 0), true);
        DrawDefBrowserPanel();
        ImGui::EndChild();

        ImGui::EndPopup();
    }
}

void WorldEditor::DrawSettingsPopup() {
    if (!showSettingsPopup) return;

    ImGui::OpenPopup("Editor Settings##modal");
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    if (ImGui::BeginPopupModal("Editor Settings##modal", &showSettingsPopup,
        ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
    {
        ImGui::Text("Spawn");
        ImGui::SliderFloat("Spawn distance", &g_spawnDistance, 1.f, 200.f, "%.0f m");

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text("View / Input");
        ImGui::Checkbox("Show dev objects", &showDevObjs);
        ImGui::Checkbox("Q/W/E/R tool hotkeys", &g_toolHotkeys);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("May conflict with free-camera WASD movement");

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text("Files");
        ImGui::TextDisabled("scene: %s", g_scenePath.empty() ? "<not set>" : g_scenePath.c_str());
        ImGui::TextDisabled("props: %s", g_propsPath.empty() ? "<not set>" : g_propsPath.c_str());

        ImGui::Spacing();
        if (ImGui::Button("Close", ImVec2(120, 0))) {
            showSettingsPopup = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void WorldEditor::DrawToolbar() {
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->Pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(viewport->Size.x, TOOLBAR_HEIGHT), ImGuiCond_Always);

    ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar |
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.f, 10.f));

    if (ImGui::Begin(NSTK_TOOLBAR_TITLE, nullptr, flags)) {
        if (ImGui::BeginMenuBar()) {
            ImGui::TextColored(ImVec4(0.921f, 0.705f, 0.203f, 1.f), "NEOSTICK");
            ImGui::Separator();

            //управляющие кнопки
            if (ImGui::Button(ICON_SAVE)) { DoSave(); }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Save (to last used files)");

            if (ImGui::Button(ICON_SAVEAS)) { DoSaveAs(); }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Save As... (entities -> scene.mxml)");

            if (ImGui::Button(ICON_SAVEMAP)) { DoSaveMap(); }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Save Map (scene.mxml + props.mxml)");

            if (ImGui::Button(ICON_LOAD)) { DoLoad(); }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Load scene.mxml / props.mxml");

            ImGui::Separator();

            //презеты это легендарно
            {
                const char* presetNames[] = { "Custom", "Lunacy", "Blender" };
                int item = (int)currentPreset;
                ImGui::SetNextItemWidth(140);
                if (ImGui::Combo("##LayoutPresets", &item, presetNames, IM_ARRAYSIZE(presetNames))) {
                    currentPreset = (LayoutPreset)item;
                    ApplyPreset(currentPreset);
                }
            }

            ImGui::Separator();

            if (ImGui::Button(ICON_TOOL_CREATE " Create")) {
                showCreateModal = true;
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Create Object");

            ImGui::Separator();

            //gizmo tools
            auto ToolButton = [](const char* icon, EditorTool tool, const char* tip) {
                bool active = (currentTool == tool);
                if (active)
                    ImGui::PushStyleColor(ImGuiCol_Button,
                        ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
                if (ImGui::Button(icon)) currentTool = tool;
                if (active) ImGui::PopStyleColor();
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
                };

            ToolButton(ICON_TOOL_SELECT, EditorTool::Select, "Select  [Q]");
            ToolButton(ICON_TOOL_MOVE, EditorTool::Move, "Move    [W]");
            ToolButton(ICON_TOOL_ROTATE, EditorTool::Rotate, "Rotate  [E]");
            ToolButton(ICON_TOOL_SCALE, EditorTool::Scale, "Scale   [R]");
            ToolButton(ICON_TOOL_CREATE, EditorTool::Pivot, "Pivot");

            ImGui::Separator();

            //xray toggle
            {
                if (xraySelect)
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.6f, 0.2f, 0.2f, 1.0f));
                if (ImGui::Button(ICON_XRAY)) xraySelect = !xraySelect;  // замени XRAY_ICON на нужную иконку
                if (xraySelect) ImGui::PopStyleColor();
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip(xraySelect ? "XRay Select: ON (chains raycasts through objects)"
                        : "XRay Select: OFF");
            }

            ImGui::Separator();



            // Mirror X/Y/Z — инвертирует скейл по оси для всех выделенных объектов

            {
                auto MirrorButton = [this](const char* label, int axis, const char* tip) {
                    if (ImGui::Button(label)) {
                        for (auto* ent : selectedEntities) {
                            Transform t = ent->transformation;
                            if (axis == 0) t.scale.x = -t.scale.x;
                            else if (axis == 1) t.scale.y = -t.scale.y;
                            else                t.scale.z = -t.scale.z;
                            SafeSetPos(ent, t);
                        }
                    }
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
                    };
                MirrorButton("MX", 0, "Mirror X  (flip scale.x sign)");
                MirrorButton("MY", 1, "Mirror Y  (flip scale.y sign)");
                MirrorButton("MZ", 2, "Mirror Z  (flip scale.z sign)");
            }




            ImGui::Separator();

            {
                bool isWorld = (currentSpace == TransformSpace::World);
                if (isWorld)
                    ImGui::PushStyleColor(ImGuiCol_Button,
                        ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
                if (ImGui::Button("World")) currentSpace = TransformSpace::World;
                if (isWorld) ImGui::PopStyleColor();
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Transform: World Space");

                bool isLocal = (currentSpace == TransformSpace::Local);
                if (isLocal)
                    ImGui::PushStyleColor(ImGuiCol_Button,
                        ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
                if (ImGui::Button("Local")) currentSpace = TransformSpace::Local;
                if (isLocal) ImGui::PopStyleColor();
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Transform: Local Space");
            }

            ImGui::Separator();

            //pivot
            {
                bool isCenter = (currentPivot == PivotMode::Center);
                if (isCenter)
                    ImGui::PushStyleColor(ImGuiCol_Button,
                        ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
                if (ImGui::Button("Center")) currentPivot = PivotMode::Center;
                if (isCenter) ImGui::PopStyleColor();
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Rotate/Scale around group center");

                bool isSingle = (currentPivot == PivotMode::Single);
                if (isSingle)
                    ImGui::PushStyleColor(ImGuiCol_Button,
                        ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
                if (ImGui::Button("Single")) currentPivot = PivotMode::Single;
                if (isSingle) ImGui::PopStyleColor();
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Rotate/Scale each object around itself");

                bool isCustom = (currentPivot == PivotMode::CustomPivot);
                if (isCustom)
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.6f, 0.2f, 0.2f, 1.0f));
                if (ImGui::Button("Pivot")) currentPivot = PivotMode::CustomPivot;
                if (isCustom) ImGui::PopStyleColor();
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Rotate/Scale around custom pivot point\n(use Pivot tool + RMB to place)");
            }

            ImGui::Separator();

            if (ImGui::Button(ICON_TOOL_GROUPING " Group")) {
                static int groupCounter = 0;
                ++groupCounter;
                char groupName[32];
                snprintf(groupName, sizeof(groupName), "Group %d", groupCounter);
                bool any = false;
                for (auto& o : mapObjects)
                    if (o.selected) { o.group = groupName; any = true; }
                UpdateStatusBar(any ? "Grouped selected objects" : "Nothing selected to group",
                    any ? ImVec4(0.2f, 1.f, 0.2f, 1.f) : ImVec4(1.f, 0.8f, 0.2f, 1.f));
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Group Selected");

            ImGui::Separator();

            //v2 editor
            {
                const float rightPadding = 8.f;
                const float buttonWidth = 28.f;
                const float buttonCount = 2.f;
                const float totalWidth = buttonWidth * buttonCount
                    + ImGui::GetStyle().ItemSpacing.x * (buttonCount - 1)
                    + rightPadding;

                float cursorX = ImGui::GetContentRegionMax().x - totalWidth;
                if (cursorX > ImGui::GetCursorPosX())
                    ImGui::SetCursorPosX(cursorX);

                if (ImGui::Button(ICON_SETTINGS)) { showSettingsPopup = true; }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Settings");


                if (EditorV2Enabled)
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.6f, 0.2f, 0.2f, 1.0f));
                if (ImGui::Button(ICON_V2_EDITOR)) {
                    if (!EditorV2Enabled) {
                        ImGui::OpenPopup("(!) Confirm V2 Editor"); // Попап для включения
                    }
                    else {
                        ImGui::OpenPopup("(!) Disable V2 Editor"); // Попап для выключения
                    }
                }

                // --- ПОПАП: ПОДТВЕРЖДЕНИЕ ВКЛЮЧЕНИЯ ---

// Устанавливаем отступы: 20 пикселей по горизонтали, 20 по вертикали
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.f, 20.f));

                if (ImGui::BeginPopupModal("(!) Confirm V2 Editor", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {

                    ImGui::Text("V2 Editor allows you to move any object.");
                    ImGui::Spacing();

                    ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "Note: It is unstable and requires a map or game restart.");
                    ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "WARNING: CURRENT MAP WILL RESET ALL YOUR CUSTOM OBJECTS NOW.");

                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::Spacing();

                    // Центрирование кнопок (код остается прежним, но теперь он учитывает новые отступы)
                    float button_width = 120.0f;
                    float space_between_buttons = ImGui::GetStyle().ItemSpacing.x;
                    float total_buttons_width = (button_width * 2.0f) + space_between_buttons;
                    ImGui::SetCursorPosX((ImGui::GetWindowSize().x - total_buttons_width) * 0.5f);

                    if (ImGui::Button("Yes, Enable", ImVec2(button_width, 0))) {
                        EditorV2Enabled = true;
                        BaseCommands::ExecuteDebugCommand("map_reload");
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("Cancel", ImVec2(button_width, 0))) {
                        ImGui::CloseCurrentPopup();
                    }

                    ImGui::EndPopup();
                }
                ImGui::PopStyleVar(); // Обязательно возвращаем стиль назад!
                // --- ПОПАП: ПОДТВЕРЖДЕНИЕ ОТКЛЮЧЕНИЯ ---
                if (ImGui::BeginPopupModal("(!) Disable V2 Editor", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {

                    ImGui::Dummy(ImVec2(0.0f, 5.0f)); // Небольшой отступ сверху
                    ImGui::Indent(15.0f);            // Сдвигаем всё содержимое вправо на 15px

                    ImGui::BeginGroup();             // Группируем, чтобы ширина считалась правильно
                    ImGui::Text("Are you sure you want to disable V2 Editor?");
                    ImGui::Spacing();
                    ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "WARNING: MAP WILL RELOAD AND ALL CUSTOM OBJECTS WILL BE RESET.");
                    ImGui::EndGroup();

                    ImGui::Unindent(15.0f);          // Возвращаем как было для кнопок или сепаратора

                    ImGui::Spacing();

                    float button_width = 120.0f;
                    float space_between_buttons = ImGui::GetStyle().ItemSpacing.x;
                    float total_buttons_width = (button_width * 2.0f) + space_between_buttons;
                    ImGui::SetCursorPosX((ImGui::GetWindowSize().x - total_buttons_width) * 0.5f);

                    if (ImGui::Button("Yes, Disable", ImVec2(button_width, 0))) {
                        EditorV2Enabled = false;
                        BaseCommands::ExecuteDebugCommand("map_reload");
                        ImGui::CloseCurrentPopup();
                    }

                    ImGui::SameLine();

                    if (ImGui::Button("Cancel", ImVec2(button_width, 0))) {
                        ImGui::CloseCurrentPopup();
                    }

                    ImGui::EndPopup();
                }

                // Окончание логики кнопки
                if (EditorV2Enabled) ImGui::PopStyleColor(); // (Если вы делали PushStyleColor выше)

                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip(EditorV2Enabled ? "v2 on" : "v2 off"); // Заменил xraySelect на EditorV2Enabled для правильной привязки тултипа
            }

            ImGui::TextColored(statusBarColor, "%s", statusBarText);

            ImGui::EndMenuBar();
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

void WorldEditor::DrawHierarchy() {
    if (!ImGui::Begin(NSTK_HIERARCHY_TITLE, &EditorMinimized)) {
        ImGui::End();
        return;
    }

    float btnSize = ImGui::GetFrameHeight();
    float searchW = ImGui::GetContentRegionAvail().x
        - (btnSize + ImGui::GetStyle().ItemSpacing.x) * 3.f
        - ImGui::GetStyle().ItemSpacing.x;

    ImGui::SetNextItemWidth(searchW);
    {
        std::string hint = std::string(ICON_SEARCH) + " Search...";
        ImGui::InputTextWithHint("##Search", hint.c_str(),
            searchBuffer, IM_ARRAYSIZE(searchBuffer));
    }

    ImGui::SameLine();
    if (ImGui::Button(ICON_TOOL_CREATE "##NewObj", ImVec2(btnSize, btnSize))) {
        showCreateModal = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Create New Object");

    ImGui::SameLine();
    {
        const char* devIcon = showDevObjs ? ICON_DEV_SHOWN : ICON_DEV_HIDDEN;
        if (ImGui::Button(devIcon, ImVec2(btnSize, btnSize)))
            showDevObjs = !showDevObjs;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip(showDevObjs ? "Hide Dev Objects" : "Show Dev Objects");
    }

    ImGui::Separator();

    if (ImGui::BeginChild("HierarchyList", ImVec2(0, 0), false)) {

        auto getSelected = []() -> std::vector<int> {
            std::vector<int> sel;
            for (int i = 0; i < (int)mapObjects.size(); ++i)
                if (mapObjects[i].selected) sel.push_back(i);
            return sel;
            };

        auto applyToSelected = [&](int contextIndex,
            const std::function<void(MapObject&)>& fn) {
                bool anySelected = false;
                for (auto& o : mapObjects) if (o.selected) { anySelected = true; break; }
                if (anySelected) {
                    for (auto& o : mapObjects) if (o.selected) fn(o);
                }
                else {
                    fn(mapObjects[contextIndex]);
                }
            };

        std::string searchLower = searchBuffer;
        for (auto& c : searchLower) c = (char)tolower((unsigned char)c);

        for (int i = 0; i < (int)mapObjects.size(); ++i) {
            auto& obj = mapObjects[i];

            if (obj.isDev && !showDevObjs) continue;

            if (searchLower[0] != '\0') {
                std::string nameLower = obj.name + "\n" + obj.def; // ищем и по имени, и по def
                for (auto& c : nameLower) c = (char)tolower((unsigned char)c);
                if (nameLower.find(searchLower) == std::string::npos) continue;
            }

            ImGui::PushID(i);

            //у пропов меняем цвет
            bool colorPushed = false;
            if (EditorV2Enabled && obj.isProp) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.75f, 0.60f, 0.05f, 1.f));
                ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.55f, 0.42f, 0.03f, 1.f));
                ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.65f, 0.50f, 0.04f, 1.f));
                colorPushed = true;
            }

            float cursorY = ImGui::GetCursorPosY();

            if (renamingIndex == i) {
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 60.f);
                if (ImGui::InputText("##Rename", renameBuf, IM_ARRAYSIZE(renameBuf),
                    ImGuiInputTextFlags_EnterReturnsTrue |
                    ImGuiInputTextFlags_AutoSelectAll))
                {
                    if (renameBuf[0] != '\0') obj.name = renameBuf;
                    renamingIndex = -1;
                }
                if (!ImGui::IsItemActive() && !ImGui::IsItemHovered() &&
                    ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                {
                    renamingIndex = -1;
                }
            }
            else {
                std::string label;
                if (EditorV2Enabled)
                    label += obj.isProp ? ICON_PROP " " : ICON_BASEENTITY " ";
                // Name опционален в файле — показываем def, если имени нет
                label += !obj.name.empty() ? obj.name
                    : (!obj.def.empty() ? obj.def : "<unnamed>");

                if (ImGui::Selectable(label.c_str(), obj.selected,
                    ImGuiSelectableFlags_AllowItemOverlap,
                    ImVec2(ImGui::GetContentRegionAvail().x - 60.f, 0)))
                {
                    if (!ImGui::GetIO().KeyCtrl)
                        for (auto& o : mapObjects) o.selected = false;
                    obj.selected = !obj.selected;
                    SyncSelectionFromHierarchy(); // подсветка/гизмо в мире
                }
            }

            //контекстменю
            if (ImGui::BeginPopupContextItem("##ctx")) {
                int ctxIdx = i;

                if (ImGui::MenuItem("Group")) {
                    applyToSelected(ctxIdx, [](MapObject& o) { o.group = "New Group"; });
                }
                if (ImGui::MenuItem("Duplicate")) {
                    DuplicateSelectedObjects(ctxIdx);
                }
                if (ImGui::MenuItem("Rename")) {
                    renamingIndex = ctxIdx;
                    strncpy_s(renameBuf, mapObjects[ctxIdx].name.c_str(),
                        IM_ARRAYSIZE(renameBuf));
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Toggle Physics")) {
                    applyToSelected(ctxIdx, [this](MapObject& o) {
                        o.physics = !o.physics;
                        ApplyObjectPhysics(o);
                        });
                }
                if (ImGui::MenuItem("Toggle Hide")) {
                    applyToSelected(ctxIdx, [this](MapObject& o) {
                        SetObjectVisible(o, !o.visible);
                        });
                }
                ImGui::Separator();
                if (ImGui::MenuItem(ICON_DELETE " Delete")) {
                    DeleteSelectedObjects(ctxIdx); // деспавнит из мира и убирает из списка
                    if (colorPushed) { ImGui::PopStyleColor(3); colorPushed = false; }
                    ImGui::EndPopup();
                    ImGui::PopID();
                    break;
                }
                ImGui::EndPopup();
            }

            float rightOffset = ImGui::GetWindowContentRegionMax().x - 52.f;
            ImGui::SameLine(rightOffset);
            ImGui::SetCursorPosY(cursorY);

            const char* visIcon = obj.visible ? ICON_SHOWN : ICON_HIDDEN;
            const char* physIcon = obj.physics ? ICON_PHYSICS_ENABLED : ICON_PHYSICS_DISABLED;

            if (ImGui::SmallButton(visIcon))  SetObjectVisible(obj, !obj.visible);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(obj.visible ? "Hide" : "Show");

            ImGui::SameLine();
            if (ImGui::SmallButton(physIcon)) { obj.physics = !obj.physics; ApplyObjectPhysics(obj); }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip(obj.physics ? "Disable Physics" : "Enable Physics");

            if (colorPushed) ImGui::PopStyleColor(3);
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    ImGui::End();
}

void WorldEditor::DrawEditor() {
    if (!ImGui::Begin(NSTK_EDITOR_TITLE, &EditorMinimized)) {
        ImGui::End();
        return;
    }

    std::vector<MapObject*> sel;
    for (auto& obj : mapObjects)
        if (obj.selected) sel.push_back(&obj);

    if (sel.empty()) {
        ImGui::TextDisabled("Select an object to edit.");
        ImGui::End();
        return;
    }

    //multi-select
    if (sel.size() > 1) {
        ImGui::TextDisabled("%d objects selected", (int)sel.size());
        ImGui::Separator();
        ImGui::Spacing();

        // актуализируем кэш позиции у привязанных объектов
        for (auto* o : sel) {
            if (o->entity) {
                o->position[0] = o->entity->transformation.position.x;
                o->position[1] = o->entity->transformation.position.y;
                o->position[2] = o->entity->transformation.position.z;
            }
        }

        //center
        float cx = 0, cy = 0, cz = 0;
        for (auto* o : sel) { cx += o->position[0]; cy += o->position[1]; cz += o->position[2]; }
        int n = (int)sel.size();
        float center[3] = { cx / n, cy / n, cz / n };
        float prevCenter[3] = { center[0], center[1], center[2] };

        ImGui::Text("Transform  (centre of selection)");
        if (ImGui::DragFloat3("Position##multi", center, 0.1f)) {
            float d[3] = { center[0] - prevCenter[0], center[1] - prevCenter[1], center[2] - prevCenter[2] };
            for (auto* o : sel) {
                o->position[0] += d[0]; o->position[1] += d[1]; o->position[2] += d[2];
                if (o->entity) {
                    Transform t = o->entity->transformation;
                    t.position = { o->position[0], o->position[1], o->position[2] };
                    SafeSetPos(o->entity, t);
                }
            }
        }
        ImGui::TextDisabled("Rotate/Scale of a group: use the gizmo");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        bool allVisible = true, allPhysics = true;
        for (auto* o : sel) { allVisible &= o->visible; }
        for (auto* o : sel) { allPhysics &= o->physics; }

        bool vis = allVisible;
        if (ImGui::Checkbox("Visible##multi", &vis))
            for (auto* o : sel) SetObjectVisible(*o, vis);

        ImGui::SameLine(140.f);
        bool phys = allPhysics;
        if (ImGui::Checkbox("Physics Enabled##multi", &phys))
            for (auto* o : sel) { o->physics = phys; ApplyObjectPhysics(*o); }

        ImGui::End();
        return;
    }

    MapObject* obj = sel[0];

    {
        char nameBuf[128];
        strncpy_s(nameBuf, obj->name.c_str(), IM_ARRAYSIZE(nameBuf));
        ImGui::SetNextItemWidth(-1.f);
        if (ImGui::InputText("##ObjName", nameBuf, IM_ARRAYSIZE(nameBuf)))
            obj->name = nameBuf;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Object Name");
    }

    ImGui::Separator();

    ImGui::LabelText("Def", "%s", obj->def.c_str());
    ImGui::LabelText("EntityClass", "%s", obj->entityClass.c_str());
    if (!obj->guid.empty())
        ImGui::LabelText("Guid", "%s", obj->guid.c_str());
    if (!obj->entity && !obj->isProp)
        ImGui::TextColored(ImVec4(1.f, 0.7f, 0.2f, 1.f), "Not spawned in world (file record only)");

    ImGui::Spacing();

    {
        char grpBuf[128];
        strncpy_s(grpBuf, obj->group.c_str(), IM_ARRAYSIZE(grpBuf));
        if (ImGui::InputText("Group", grpBuf, IM_ARRAYSIZE(grpBuf)))
            obj->group = grpBuf;
    }

    {
        char skinBuf[128];
        strncpy_s(skinBuf, obj->skin.c_str(), IM_ARRAYSIZE(skinBuf));
        if (ImGui::InputText("Skin", skinBuf, IM_ARRAYSIZE(skinBuf)))
            obj->skin = skinBuf;
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::Text("Transform");
    // Пока пользователь не крутит поля — показываем живой трансформ entity.
    // Во время редактирования кэш не перетираем, иначе Euler-поля "прыгают"
    // из-за неоднозначности разложения кватерниона.
    static bool transformEditActive = false;
    if (obj->entity && !transformEditActive) {
        const Transform& t = obj->entity->transformation;
        obj->position[0] = t.position.x; obj->position[1] = t.position.y; obj->position[2] = t.position.z;
        QuatToYPRDeg(t.rotation, obj->rotation);
        obj->scale[0] = t.scale.x; obj->scale[1] = t.scale.y; obj->scale[2] = t.scale.z;
    }

    bool trChanged = false;
    trChanged |= ImGui::DragFloat3("Position", obj->position, 0.1f);
    bool anyActive = ImGui::IsItemActive();
    trChanged |= ImGui::DragFloat3("Rotation", obj->rotation, 0.5f);
    anyActive |= ImGui::IsItemActive();
    trChanged |= ImGui::DragFloat3("Scale", obj->scale, 0.05f);
    anyActive |= ImGui::IsItemActive();
    transformEditActive = anyActive;

    if (trChanged && obj->entity) {
        Transform t = obj->entity->transformation;
        t.position = { obj->position[0], obj->position[1], obj->position[2] };
        t.rotation = YPRDegToQuat(obj->rotation);
        t.scale = { obj->scale[0], obj->scale[1], obj->scale[2] };
        SafeSetPos(obj->entity, t);
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    {
        char modelBuf[256];
        strncpy_s(modelBuf, obj->customModel.c_str(), IM_ARRAYSIZE(modelBuf));
        if (ImGui::InputText("Custom Model", modelBuf, IM_ARRAYSIZE(modelBuf)))
            obj->customModel = modelBuf;
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    {
        bool vis = obj->visible;
        if (ImGui::Checkbox("Visible", &vis))
            SetObjectVisible(*obj, vis);
        ImGui::SameLine(140.f);
        if (ImGui::Checkbox("Physics Enabled", &obj->physics))
            ApplyObjectPhysics(*obj);
    }

    if (EditorV2Enabled) {
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::Text("V2 Properties");
        ImGui::Checkbox("Is Prop", &obj->isProp);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Prop objects are highlighted in the hierarchy");
    }

    ImGui::End();
}

/////////////////////////////// ИНПУТ ///////////////////////////////
/////////////////////////////// ИНПУТ ///////////////////////////////
/////////////////////////////// ИНПУТ ///////////////////////////////
//ГЛОБАЛЬНО ЛОВИТ НАЖАТИЯ
inline bool IsButtonPressed(int button) {
    return (GetAsyncKeyState(button) & 0x8000) != 0;
}

void WorldEditor::HandleEntitySelection() {
    TraceLineResult result;

    if (!DoRayCastFromCamera(&result)) {
        UpdateStatusBar("Entity is not captured (click of none)", ImVec4(1.0f, 0.0f, 0.0f, 1.0f));
        return;
    }

    if (result.hitEntity == nullptr) {
        UpdateStatusBar("Entity is nullptr", ImVec4(1.0f, 0.0f, 0.0f, 1.0f));
        return;
    }

    const bool isShiftPressed = IsButtonPressed(VK_LSHIFT) || IsButtonPressed(VK_RSHIFT);
    const bool isControlPressed = IsButtonPressed(VK_CONTROL);
    // Ctrl = убрать из выделения, Shift = добавить, без модификаторов = заменить.
    // Очищать список можно только когда ни Shift, ни Ctrl не зажаты — иначе
    // Ctrl-toggle никогда не находил объект в уже очищенном списке.
    if (!isShiftPressed && !isControlPressed) {
        selectedEntities.clear();
    }
    auto it = std::find(selectedEntities.begin(), selectedEntities.end(), result.hitEntity);

    if (isControlPressed) {
        if (it != selectedEntities.end())
            selectedEntities.erase(it);
    }
    else {
        if (it == selectedEntities.end())
            selectedEntities.push_back(result.hitEntity);
    }

    //xray режим
    if (xraySelect) {
        GameCamera* cam = GetCamera();
        if (cam) {
            Vec3 rayDir = normalized(GetCameraDir(cam));

#ifdef XRAY_VIZUALIZE
            xrayHitChain.clear();
            xrayHitChain.push_back({ result.hitPosition.x,result.hitPosition.y,result.hitPosition.z });
#endif
            TraceLineResult chainResult = result;
            constexpr int kMaxXRayDepth = 32;
            for (int depth = 0; depth < kMaxXRayDepth; ++depth) {
                Vec3 chainStart = {
                    chainResult.hitPosition.x + rayDir.x * 0.01f,
                    chainResult.hitPosition.y + rayDir.y * 0.01f,
                    chainResult.hitPosition.z + rayDir.z * 0.01f
                };
                Vec3 chainEnd = {
                    chainStart.x + rayDir.x * 1000.f,
                    chainStart.y + rayDir.y * 1000.f,
                    chainStart.z + rayDir.z * 1000.f
                };

                TraceLineResult next;
                if (!TraceLine(chainStart, chainEnd, false, next)) break;
                if (!next.hitEntity) break;

                auto existIt = std::find(selectedEntities.begin(), selectedEntities.end(), next.hitEntity);
                if (existIt == selectedEntities.end())
                    selectedEntities.push_back(next.hitEntity);

#ifdef XRAY_VIZUALIZE
                xrayHitChain.push_back({ next.hitPosition.x,next.hitPosition.y,next.hitPosition.z });
#endif
                chainResult = next;
            }
        }
    }

    // Регистрируем неизвестные entity в иерархии — так объект карты, выбранный
    // кликом, можно переименовать/погруппировать и он попадёт в сохранение
    for (EntityStruct* ent : selectedEntities) {
        bool known = false;
        for (auto& o : mapObjects)
            if (o.entity == ent) { known = true; break; }
        if (known) continue;

        MapObject obj;
        const char* defName = GetEntityDefName(ent);
        obj.def = defName ? defName : "";
        obj.entityClass = obj.def;
        obj.engineName = GetEntityWorldName(ent); // для lua-деспавна; "" если не прочиталось
        obj.guid = GenerateGuid();
        obj.entity = ent;

        // V2-проп? Деф вида RC_<hash> — это переспавненный инстанс из props.mxml.
        // Помечаем его как prop и подставляем ОРИГИНАЛЬНУЮ модель + ClassID из
        // мостика, чтобы правки ушли обратно в props.mxml (<instance Name=модель
        // ClassID=guid>), а не в scene.mxml как RC_-деф.
        std::string mdl, cid;
        if (!obj.def.empty() && LookupPropModel(obj.def, mdl, cid)) {
            obj.isProp = true;
            obj.entityClass = "PropInstance";
            obj.name = mdl;                              // props.mxml: Name = путь модели
            SetAttr(obj.attrs, "ClassID", cid);
            SetAttr(obj.attrs, "Name", mdl);
        }
        else {
            obj.name = !obj.engineName.empty() ? obj.engineName
                : (obj.def.empty() ? "picked_entity" : obj.def);
        }
        mapObjects.push_back(std::move(obj));
    }

    SyncHierarchyFromSelection();
    UpdateStatusBar("Click OK", ImVec4(0.0f, 1.0f, 0.0f, 1.0f));
}


void WorldEditor::InputProcessor() {
    if (GetForegroundWindow() != target) return;

    //хоткеи инструментов (опционально: конфликтуют с WASD свободной камеры)
    if (g_toolHotkeys && !ImGui::GetIO().WantTextInput) {
        if (IsButtonPressed('Q')) currentTool = EditorTool::Select;
        else if (IsButtonPressed('W')) currentTool = EditorTool::Move;
        else if (IsButtonPressed('E')) currentTool = EditorTool::Rotate;
        else if (IsButtonPressed('R')) currentTool = EditorTool::Scale;
    }

    // Ctrl+D — дублировать выделенные объекты. Edge-detect (одно срабатывание на
    // нажатие) и не в текстовых полях, чтобы не мешать вводу Def/имени.
    {
        static bool dupWasDown = false;
        const bool dupDown = IsButtonPressed(VK_CONTROL) && IsButtonPressed('D');
        if (dupDown && !dupWasDown && !ImGui::GetIO().WantTextInput) {
            DuplicateSelectedObjects(-1);
            UpdateStatusBar("Duplicated selection (Ctrl+D)", ImVec4(0.4f, 0.8f, 1.0f, 1.0f));
        }
        dupWasDown = dupDown;
    }

    // клики по окнам редактора не должны улетать в мир
    if (ImGui::GetIO().WantCaptureMouse ||
        ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) ||
        ImGui::IsAnyItemHovered() || ImGui::IsAnyItemActive() || ImGuizmo::IsOver())
        return;

    if (currentTool == EditorTool::Pivot) {
        static bool rmbWasDown = false;
        bool rmbDown = IsButtonPressed(VK_RBUTTON); // ПКМ, как в тултипах
        if (rmbDown && !rmbWasDown) {
            TraceLineResult result;
            if (DoRayCastFromCamera(&result)) {
                customPivot = { result.hitPosition.x,result.hitPosition.y,result.hitPosition.z };
                hasPivot = true;
                currentPivot = PivotMode::CustomPivot;
                UpdateStatusBar("Pivot placed", ImVec4(0.8f, 0.3f, 0.3f, 1.0f));
            }
        }
        rmbWasDown = rmbDown;
        return;
    }

    //лкм выделение. Без модификаторов — по фронту нажатия (иначе replace-режим
    //дёргается каждый кадр). С Shift/Ctrl — непрерывно, пока кнопка зажата:
    //так работает "покраска" выделения ведением мыши по объектам.
    if (currentTool == EditorTool::Select) {
        static bool lmbWasDown = false;
        bool lmbDown = IsButtonPressed(VK_LBUTTON);
        const bool paintMode = IsButtonPressed(VK_LSHIFT) || IsButtonPressed(VK_RSHIFT) ||
                               IsButtonPressed(VK_CONTROL);
        if (lmbDown && (!lmbWasDown || paintMode))
            HandleEntitySelection();
        lmbWasDown = lmbDown;
    }
}
////////////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////////////
void WorldEditor::DrawAndInput() {
    if (GetForegroundWindow() == target) {

        bool insertIsDown = IsButtonPressed(VK_INSERT);

        if (insertIsDown && !editor_alreadyPressed) {
            editor_enabled = !editor_enabled;
            if (editor_enabled) {
                BaseCommands::ExecuteDebugCommand("showCursor"); //курсор не пропадает
                BaseCommands::ExecuteDebugCommand("set ui_draw 0"); //убираем интерфейс игры
                BaseCommands::ExecuteDebugCommand("set cam_mode 10"); //свободная камера
            }
            else {
                BaseCommands::ExecuteDebugCommand("hideCursor"); //как обычно
                BaseCommands::ExecuteDebugCommand("set ui_draw 1"); //возвращаем интерфейс игры
                BaseCommands::ExecuteDebugCommand("set cam_mode 0"); //обычная камера
            }
        }
        editor_alreadyPressed = insertIsDown;
    }

    // смена карты: выкидываем устаревшие записи. Их entity уже уничтожены
    // движком при тир-дауне старой сцены -> НЕ деспавним (указатели висячие),
    // просто чистим список/выделение/очередь и пути файлов.
    if (g_sceneResetRequested.exchange(false)) {
        mapObjects.clear();
        selectedEntities.clear();
        g_pendingSpawns.clear();
        g_scenePath.clear();
        g_propsPath.clear();
        g_selectionDirty = false;
        UpdateStatusBar("Scene changed - editor list cleared", ImVec4(0.7f, 0.7f, 0.7f, 1.f));
    }

    // ловим entity, заспавненные через серверный lua (работает и при скрытом UI)
    ProcessPendingSpawns();

    if (editor_enabled) {
        // спавн доехал — пересобираем выделение
        if (g_selectionDirty.exchange(false))
            SyncSelectionFromHierarchy();

        InputProcessor();
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.15f, 0.15f, 0.15f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.30f, 0.30f, 0.30f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.40f, 0.40f, 0.40f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.25f, 0.25f, 0.25f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.35f, 0.35f, 0.35f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.20f, 0.20f, 0.20f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_TitleBgActive, ImVec4(0.22f, 0.22f, 0.22f, 1.0f));

        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.1f);

        DrawToolbar();
        DrawEditor();
        DrawHierarchy();
        DrawCreateModal();
        DrawSettingsPopup();
#ifdef BLENDER_PANEL
        DrawLeftSidebar();
#endif
        DrawGizmo();

        ImGui::PopStyleVar();
        ImGui::PopStyleColor(7);
    }
}
/*
binds:
INS toggle editor
G = Gizmo grab
S = Gizmo scale
R = Gizmo rotate
Shift A = New obj
X = Despawn
M = Group
H = Hide
*/