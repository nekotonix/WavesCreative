#include "WorldEditor.h"
enum class EditorTool { Select, Move, Rotate, Scale, Pivot };
enum class TransformSpace { World, Local };
enum class PivotMode { Center, Single, CustomPivot }; // Center=вокруг общего центра, Single=каждый вокруг себя, CustomPivot=вокруг поставленной точки

// Dummy structure to demonstrate UI functionality
struct MapObject {
    std::string name;
    std::string def;
    std::string entityClass;
    std::string group = "No Group";
    std::string customModel;
    bool selected = false;
    bool visible = true;
    bool physics = true;
    bool isDev = false;
    bool isProp = false;
    float position[3] = { 0.f, 0.f, 0.f };
    float rotation[3] = { 0.f, 0.f, 0.f };
    float scale[3] = { 1.f, 1.f, 1.f };

    MapObject() = default;

    MapObject(std::string name, std::string def, std::string entityClass,
        std::string group = "No Group", std::string customModel = "",
        bool selected = false, bool visible = true, bool physics = true,
        bool isDev = false, bool isProp = false)
        : name(std::move(name))
        , def(std::move(def))
        , entityClass(std::move(entityClass))
        , group(std::move(group))
        , customModel(std::move(customModel))
        , selected(selected)
        , visible(visible)
        , physics(physics)
        , isDev(isDev)
        , isProp(isProp)
    {
        position[0] = position[1] = position[2] = 0.f;
        rotation[0] = rotation[1] = rotation[2] = 0.f;
        scale[0] = scale[1] = scale[2] = 1.f;
    }
};

// ---------- global state ------------------------------------
static std::vector<MapObject> mapObjects = {
    { "SpawnPoint", "base_spawn", "SpawnPoint", "No Group", "", false, true,  false, false, false },
    { "Wall_01",    "base_wall",  "Wall",       "No Group", "", false, true,  true,  false, false },
    { "Wall_02",    "base_wall",  "Wall",       "No Group", "", false, true,  true,  false, true  },
};

static EditorTool      currentTool = EditorTool::Select;
static TransformSpace  currentSpace = TransformSpace::World;
static PivotMode       currentPivot = PivotMode::Center;
static LayoutPreset    currentPreset = LayoutPreset::Custom;
static bool            showDevObjs = true;
static bool            editorV2 = true;   // toggle V2 mode externally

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

// -- rename state
static int         renamingIndex = -1;
static char        renameBuf[128] = "";

char statusBarText[256] = "";
ImVec4 statusBarColor;

void UpdateStatusBar(const char* text, ImVec4 color) {
    statusBarColor = color;
    snprintf(statusBarText, sizeof(statusBarText), "%s", text);
}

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
    Transform CameraTrans;
    if (cameraPtr) {
        Vec3 dir = GetCameraDir(cameraPtr);

        CameraTrans.position.x = cameraPtr->position.x + dir.x * distance;
        CameraTrans.position.y = cameraPtr->position.y + dir.y * distance;
        CameraTrans.position.z = cameraPtr->position.z + dir.z * distance;
    }

    EntityStruct* ent = ::SpawnEntity(def, mobName, CameraTrans);
    selectedEntities.clear();
    selectedEntities.push_back(ent);
    if (isProp) {
        //todo: add to proplist
    }
    else {
        //todo: add to defaultlist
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

    constexpr ImGuiWindowFlags overlayFlags = ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoBackground |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoMove;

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
            // =================================================================
            if (selectedEntities.size() == 1 && !useCustomPivot) {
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



void WorldEditor::DrawCreateModal() {
    if (!showCreateModal) return;

    ImGui::OpenPopup("Create Object##modal");

    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(320, 0), ImGuiCond_Appearing);

    if (ImGui::BeginPopupModal("Create Object##modal", &showCreateModal,
        ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings))
    {
        ImGui::Text("Object Name");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##CName", createName, IM_ARRAYSIZE(createName));

        ImGui::Spacing();
        ImGui::Text("Def  (cannot be changed later)");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##CDef", createDef, IM_ARRAYSIZE(createDef));

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        float btnW = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;

        if (ImGui::Button("Create", ImVec2(btnW, 0))) {
            MapObject obj;
            obj.name = (createName[0] != '\0') ? createName : "Unnamed";
            obj.def = createDef;
            obj.entityClass = createDef;
            obj.isProp = editorV2 ? createIsProp : false;
            mapObjects.push_back(obj);

            strncpy_s(createName, "New Object", IM_ARRAYSIZE(createName));
            createDef[0] = '\0';
            createIsProp = false;
            showCreateModal = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(btnW, 0))) {
            showCreateModal = false;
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
            if (ImGui::Button(ICON_SAVE)) { /* Save         */ }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Save");

            if (ImGui::Button(ICON_SAVEAS)) { /* Save As      */ }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Save As");

            if (ImGui::Button(ICON_SAVEMAP)) { /* Save Scene   */ }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Save Scene");

            if (ImGui::Button(ICON_LOAD)) { /* Load Scene   */ }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Load from file");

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

            if (ImGui::Button(ICON_TOOL_GROUPING " Group")) { /* grouping logic */ }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Group Selected");

            ImGui::Separator();

            ImGui::TextColored(statusBarColor, statusBarText);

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

                if (ImGui::Button(ICON_SETTINGS)) { /* settings */ }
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
            
            ImGui::TextColored(statusBarColor, statusBarText);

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
                std::string nameLower = obj.name;
                for (auto& c : nameLower) c = (char)tolower((unsigned char)c);
                if (nameLower.find(searchLower) == std::string::npos) continue;
            }

            ImGui::PushID(i);

            //у пропов меняем цвет
            bool colorPushed = false;
            if (editorV2 && obj.isProp) {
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
                if (editorV2)
                    label += obj.isProp ? ICON_PROP " " : ICON_BASEENTITY " ";
                label += obj.name;

                if (ImGui::Selectable(label.c_str(), obj.selected,
                    ImGuiSelectableFlags_AllowItemOverlap,
                    ImVec2(ImGui::GetContentRegionAvail().x - 60.f, 0)))
                {
                    if (!ImGui::GetIO().KeyCtrl)
                        for (auto& o : mapObjects) o.selected = false;
                    obj.selected = !obj.selected;
                }
            }

            //контекстменю
            if (ImGui::BeginPopupContextItem("##ctx")) {
                int ctxIdx = i;

                if (ImGui::MenuItem("Group")) {
                    applyToSelected(ctxIdx, [](MapObject& o) { o.group = "New Group"; });
                }
                if (ImGui::MenuItem("Duplicate")) {
                    std::vector<MapObject> copies;
                    bool anySelected = false;
                    for (auto& o : mapObjects) if (o.selected) { anySelected = true; break; }
                    if (anySelected) {
                        for (auto& o : mapObjects) {
                            if (o.selected) {
                                MapObject cp = o;
                                cp.name += "_copy";
                                cp.selected = false;
                                copies.push_back(cp);
                            }
                        }
                    }
                    else {
                        MapObject cp = mapObjects[ctxIdx];
                        cp.name += "_copy";
                        cp.selected = false;
                        copies.push_back(cp);
                    }
                    for (auto& cp : copies) mapObjects.push_back(cp);
                }
                if (ImGui::MenuItem("Rename")) {
                    renamingIndex = ctxIdx;
                    strncpy_s(renameBuf, mapObjects[ctxIdx].name.c_str(),
                        IM_ARRAYSIZE(renameBuf));
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Toggle Physics")) {
                    applyToSelected(ctxIdx, [](MapObject& o) { o.physics = !o.physics; });
                }
                if (ImGui::MenuItem("Toggle Hide")) {
                    applyToSelected(ctxIdx, [](MapObject& o) { o.visible = !o.visible; });
                }
                ImGui::Separator();
                if (ImGui::MenuItem(ICON_DELETE " Delete")) {
                    bool anySelected = false;
                    for (auto& o : mapObjects) if (o.selected) { anySelected = true; break; }
                    if (anySelected) {
                        mapObjects.erase(
                            std::remove_if(mapObjects.begin(), mapObjects.end(),
                                [](const MapObject& o) { return o.selected; }),
                            mapObjects.end());
                    }
                    else {
                        mapObjects.erase(mapObjects.begin() + ctxIdx);
                    }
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

            if (ImGui::SmallButton(visIcon))  obj.visible = !obj.visible;
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(obj.visible ? "Hide" : "Show");

            ImGui::SameLine();
            if (ImGui::SmallButton(physIcon)) obj.physics = !obj.physics;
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

        //center
        float cx = 0, cy = 0, cz = 0;
        float rx = 0, ry = 0, rz = 0;
        for (auto* o : sel) { cx += o->position[0]; cy += o->position[1]; cz += o->position[2]; }
        for (auto* o : sel) { rx += o->rotation[0]; ry += o->rotation[1]; rz += o->rotation[2]; }
        int n = (int)sel.size();
        float center[3] = { cx / n, cy / n, cz / n };
        float centerR[3] = { rx / n, ry / n, rz / n };

        ImGui::Text("Transform  (centre of selection)");
        ImGui::DragFloat3("Position##multi", center, 0.1f);
        ImGui::DragFloat3("Rotation##multi", centerR, 0.5f);
        ImGui::DragFloat3("Scale##multi", centerR, 0.05f);
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        bool allVisible = true, allPhysics = true;
        for (auto* o : sel) { allVisible &= o->visible; }
        for (auto* o : sel) { allPhysics &= o->physics; }

        bool vis = allVisible;
        if (ImGui::Checkbox("Visible##multi", &vis))
            for (auto* o : sel) o->visible = vis;

        ImGui::SameLine(140.f);
        bool phys = allPhysics;
        if (ImGui::Checkbox("Physics Enabled##multi", &phys))
            for (auto* o : sel) o->physics = phys;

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

    ImGui::Spacing();

    {
        char grpBuf[128];
        strncpy_s(grpBuf, obj->group.c_str(), IM_ARRAYSIZE(grpBuf));
        if (ImGui::InputText("Group", grpBuf, IM_ARRAYSIZE(grpBuf)))
            obj->group = grpBuf;
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::Text("Transform");
    ImGui::DragFloat3("Position", obj->position, 0.1f);
    ImGui::DragFloat3("Rotation", obj->rotation, 0.5f);
    ImGui::DragFloat3("Scale", obj->scale, 0.05f);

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

    ImGui::Checkbox("Visible", &obj->visible);
    ImGui::SameLine(140.f);
    ImGui::Checkbox("Physics Enabled", &obj->physics);

    if (editorV2) {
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
    if (!isShiftPressed) {
        selectedEntities.clear();
    }
    const bool isControlPressed = IsButtonPressed(VK_CONTROL);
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

    UpdateStatusBar("Click OK", ImVec4(0.0f, 1.0f, 0.0f, 1.0f));
}


void WorldEditor::InputProcessor() {
    if (GetForegroundWindow() != target) return;

    if (ImGui::IsAnyItemHovered() || ImGui::IsAnyItemActive() || ImGuizmo::IsOver())
        return;

    if (currentTool == EditorTool::Pivot) {
        static bool rmbWasDown = false;
        bool rmbDown = IsButtonPressed(VK_LBUTTON);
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

    //лкм выделение
    if (IsButtonPressed(VK_LBUTTON) && currentTool == EditorTool::Select) {
        HandleEntitySelection();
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

    if (editor_enabled) {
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