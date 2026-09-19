#pragma once
#include "../core/xocore.h"
#include <random>
#include <algorithm>
#include "unlimitEditor.h"
#include <thread>
#include "gameloopwork.h"
#include <vector>
#include <string>
#include <utility>

extern GameCamera* GetCamera();
extern Vec3 GetCameraDir(GameCamera* camera);
extern uint16_t GetClassIdFromName(const char* class_name);
extern bool IsValidClass(EntityStruct* entity, uint16_t target_class_id);
extern bool CheckEntityPrefix(EntityStruct* entity, const char* prefix);
extern void GetActiveEntities(uint32_t& out_count, std::vector<EntityStruct*>& out_pointers, const char* prefix_filter, const char* class_filter);
extern void ScanAllEntities();
extern bool SearchDefInTable(__int64* result, const char* name);
extern std::string GenerateRandomName(size_t length);
extern EntityStruct* SpawnEntity(const char* defName, const char* mobName, Transform initTransform);
extern void DespawnEntity(EntityStruct* entity);
extern const char* GetEntityDefName(EntityStruct* entity); //+0x20 is const char* Name
// Перечисляет ВСЕ дефы движка: out = список {имя дефа, имя класса}. Класс =
// категория для группировки (XoBaseEntity/XoLight/...). Обход таблицы дефов
// (*vSomeQwordForSearch) по бакетам; резолв имён через string-пул vMagicXmm.
extern void EnumerateDefs(std::vector<std::pair<std::string, std::string>>& out);
extern std::string GetEntityName(EntityStruct* entity); //+0x20 is const char* Name
extern std::string GetEntityWorldName(EntityStruct* entity); //имя в мире через string table (пустая строка при неудаче)
extern void SetProperty(EntityStruct* entity, const char* key, const char* val);
extern EntityStruct* SpawnEntity(const char* defName, const char* mobName);
extern bool TraceLine(const Vec3& start, const Vec3& end, bool onlyStatic, TraceLineResult& outResult);

extern EntityStruct* CarEditorGetGhostPart();
extern EntityStruct* CarEditorGetHoveredPart();
extern void ReplacePartAtCurrentPosition();
extern void SafeSetPos(EntityStruct* ent, Transform t);

extern bool EditorV2Enabled;