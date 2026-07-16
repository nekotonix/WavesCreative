#include "unlimitEditor.h"
#include "../util/wavesdiag.h"

char Editor::FakeShowError(int64_t state)
{
	WAVES_HOOK("FakeShowError");
	if ((GetAsyncKeyState('Z') & 0x8000 && !(GetAsyncKeyState(VK_CONTROL) & 0x8000)) || forceDisableErrors)
		return 1; //no error
    
	return Editor::ShowErrorOrig(state);
}

char* Editor::FakeTurnBackPart(char* a1, unsigned int a2, unsigned int a3)
{
	WAVES_HOOK("FakeTurnBackPart");
	if (GetAsyncKeyState('Z') & 0x8000 && !(GetAsyncKeyState(VK_CONTROL) & 0x8000)   )
		return 0;

	return Editor::TurnBackOrig(a1, a2, a3);
}

void Editor::MirrorSelectedCarEditor() {
    if (CarEditorGetGhostPart() != nullptr) return;
    EntityStruct* ent = CarEditorGetHoveredPart();
    if (ent == nullptr) return;

    Transform newTrans = ent->transformation;
    float targetScaleX = (newTrans.scale.x == -1.0f) ? 1.0f : -1.0f;
    newTrans.scale.x = targetScaleX;

    SafeSetPos(ent, newTrans);

    // Запускаем проверку в фоновом потоке, чтобы не вешать UI
    std::thread([ent, targetScaleX]() {
        int attempts = 0;
        bool success = false;

        // Ждем не бесконечно (максимум 2 секунды), чтобы избежать вечного цикла
        while (attempts < 20000000) {
            // Важно: проверка должна быть потокобезопасной!
            if (ent->transformation.scale.x == targetScaleX) {
                success = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::nanoseconds(100)); //0.0001ms
            attempts++;
        }
        printf("atts: %d\n", attempts);
        printf("succ: %d\n", success);

        if (success) {
            GameLoopWork::PushFuncToMainThread([] {
                    ReplacePartAtCurrentPosition();
                });
        }
        }).detach();
}