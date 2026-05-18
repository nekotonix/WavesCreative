#include "gameloopwork.h"

void GameLoopWork::AddTransformTask(EntityStruct* ent, const Transform& t) {
    if (!ent) return;
    PushFuncToMainThread([ent, t] {
        xocore::Entities::fSetPos(ent, t);
    });
}

void GameLoopWork::PushFuncToMainThread(std::function<void()> func) {
    if (!func) return;

    std::lock_guard<std::mutex> lock(m_funcMutex);
    m_functions.push_back(std::move(func));
}

LARGE_INTEGER __fastcall GameLoopWork::CustomGameLoop() {
    // 1. Забираем любые кастомные функции (лямбды)
    std::vector<std::function<void()>> frameFuncs;
    {
        std::lock_guard<std::mutex> lock(m_funcMutex);
        if (!m_functions.empty()) {
            frameFuncs.swap(m_functions);
        }
    }

    // 2. Выполняем их все безопасно в главном потоке
    for (auto& func : frameFuncs) {
        try {
            func();
        }
        catch (...) {
            MessageBoxA(MB_OK, "Exception in custom functions", "Debug", NULL);
        }
    }

    // 3. Вызов оригинала
    if (GameLoopOrig) {
        return GameLoopOrig();
    }

    LARGE_INTEGER res;
    res.QuadPart = 0;
    return res;
}