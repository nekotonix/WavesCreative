#pragma once
#include <windows.h>
#include <mutex>
#include <unordered_map>
#include "../core/xocore.h"
#include <functional>

struct EntityStruct;
struct Transform;

class GameLoopWork {
public:
    typedef LARGE_INTEGER(__fastcall* tGAMELOOP)();
    static inline tGAMELOOP GameLoopOrig = nullptr;
    static LARGE_INTEGER __fastcall CustomGameLoop();
    static void AddTransformTask(EntityStruct* ent, const Transform& t);
    static void PushFuncToMainThread(std::function<void()> func);

private:
    static inline std::mutex m_mutex;
    static inline std::unordered_map<EntityStruct*, Transform> m_updates;
    static inline std::mutex m_funcMutex;
    static inline std::vector<std::function<void()>> m_functions;
};
//todo: мб вынести сюда спавн