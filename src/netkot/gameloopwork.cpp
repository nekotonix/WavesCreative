#include "gameloopwork.h"
#include "../util/wavesdiag.h"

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
    WAVES_HOOK("CustomGameLoop");
    // диагностика: с каких потоков вообще вызывается этот хук
    static thread_local bool announced = false;
    if (!announced) {
        announced = true;
        printf("[gameloop] tick from tid=%lu\n", GetCurrentThreadId());
    }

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
            // месседжбокс здесь блокировал главный поток игры на каждую ошибку
            printf("GameLoopWork: exception in queued function\n");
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