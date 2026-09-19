#pragma once
#define WIN32_LEAN_AND_MEAN
#include <vector>
#include <atomic>
#include "../../include/lua5.1/lua.hpp"
#include <Windows.h>
#include <filesystem>

struct customLink {
	int64_t* unknown;
	char* link;
	int32_t length;
};

struct chatMsgStruct {
	const char* chatMsg;
	int size;
};

struct poebota {
	__int64* data;
	__int64 size;
};

struct hyestr {
	const char* data;         // m128i_i64[0] (байты 0-7)
	int32_t length;     // m128i_i32[2] (байты 8-11)
	int32_t padding;    // m128i_i32[3] (байты 12-15) — вероятно, не используется или занулен
};
__declspec(align(16)) struct hyestr_noconst {
	char* data;         // m128i_i64[0] (байты 0-7)
	int32_t length;     // m128i_i32[2] (байты 8-11)
	int32_t padding;    // m128i_i32[3] (байты 12-15) — вероятно, не используется или занулен
};

struct alignas(16) poebota_c {
	const char* data;
	uint32_t size;
	uint32_t padding;
};

struct poebotaRes {
	char* data;
	__int64 endaddr;
};

struct int128 {
	__int64 f;
	__int64 s;
};

struct pathWithSize {
	char* path;
	__int64 length;
};

#pragma pack(push, 1)
struct alignas(16) Vec3_aligned {
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
};
struct Vec3 {
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
};


struct Quat {
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
	float w = 1.0f;
};
__declspec(align(16)) struct Transform {
	Vec3 position{ 0.0f, 0.0f, 0.0f };
	uint8_t pad_position[4]{};
	Quat rotation;
	Vec3 scale{ 1.0f, 1.0f, 1.0f };
	uint8_t pad_scale[4]{};
};
struct EntityStruct;

//entity->methods->fGetClass()->name;
struct ClassInfo {
	void* vtable_or_parent;   // 0x00: qword_... dq 0
	uint32_t flags;           // 0x08: dword_... dd 0
	uint32_t padding;         // 0x0C: align 8 (заполнитель для выравнивания)
	const char* name;         // 0x10: dq offset aAnimatedentity
};

struct RetString {
	char unk1[32];
	const char* String;
};

struct EntityCalls {
	typedef EntityStruct*(__fastcall* tDestructor)(EntityStruct* that, char flag); //or ctor.. idk
	tDestructor fDestructor;

	typedef ClassInfo*(__fastcall* tGetClass)();
	tGetClass fGetClass;

	uint8_t unk1[48];
	typedef char(__fastcall* tSetProp)(EntityStruct* that, const char* propertyName, const char* propertyValue);
	tSetProp fSetProp;

};
struct EntityDef {
	uint8_t unk_00[8];
	uint32_t nameId;
};

struct EntityStruct {
	EntityCalls* methods;       // 0x00
	uint8_t unk_08[24];         // 0x08
	EntityDef* pDef;            // 0x20 (смещение 32)
	uint8_t unk_28[120];        // 0x28
	Transform transformation;   // 0xA0
};

struct GameCamera {
	// 0x0000
	uintptr_t ActiveCameraPtr;
	char pad0[8];

	// 0x0010: Координаты камеры (CamPos)
	Vec3 position;
	float pad1;             // 0x001C: Alignment

	// 0x0020: Точка фиксации/направления (CamJoint)
	Vec3 joint;
	char pad2[4];           // 0x002C

	// 0x0030: Вектор "вверх" (CamUpDir)
	Vec3 upDir;
	char pad3[8];           // 0x003C

	// 0x0044
	float nearClip;         // CamNearCP
	float farClip;          // CamFarCP
	float transformFormat;  // CamTransformFormat

	// 0x0050: Огромный блок неизвестных данных (ID 852 - 880)
	// От 0x50 до 0xC0 (112 байт)
	char pad_unknown_block[112];

	// 0x00C0: Альтернативная позиция? (CamPos1)
	Vec3 positionAlt;

	// 0x00CC: Еще один блок (ID 885 - 924)
	// От 0xCC до 0x170 (164 байта)
	char pad_long_gap[164];

	// 0x0170: Угол обзора в радианах
	float fovRad;           // CamFovRad
	float idk;              // 0x0174: Тот самый "idk" из таблицы
	char pad4[8];           // 0x0178

	// 0x0180: Трансформация в редакторе чертежей
	float hangEditorTrans;
};
struct alignas(16) TraceLineResult {
	EntityStruct* hitEntity; // 0x00
	uint64_t pad08;          // 0x08
	uint64_t pad10;          // 0x10
	uint64_t pad18;          // 0x18
	uint32_t pad20;          // 0x20
	uint32_t pad24;          // 0x24
	uint64_t pad28;          // 0x28

	// Эти поля будут по смещению 0x30 и 0x40. 
	// Так как вся структура alignas(16), эти смещения тоже будут кратны 16.
	Vec3_aligned hitPosition;        // 0x30
	//uint32_t _pad_pos;       // Добиваем до 16 байт (12 + 4)

	Vec3_aligned hitNormal;          // 0x40
	//uint32_t _pad_norm;      // Добиваем до 16 байт (12 + 4)

	uint32_t final_pad;      // 0x50
};

#pragma pack(pop)

///////moyo

struct LuaStringReader {
	const char* code;
	size_t size;
	bool read;
};
/////////////


namespace xocore {
	inline int xoerrors = 0;
	inline bool sources_patched = false;
	inline bool isSetup = false;

	void NetScrap(std::string ApiSignUrl, std::string GameVersion);
	bool Setup();
	void SuspendThreads() noexcept;
	void ResumeThreads() noexcept;
	bool InitializeVariables();
	void PatchSources();
	inline bool hooksInitialized = false;

	// Выставляется в true в конце NetScrap (паттерны с сервера загружены или
	// точно не придут). Нужно, чтобы self-test проверял актуальные сигнатуры.
	inline std::atomic<bool> signaturesFetched{ false };

	// Ждёт загрузки сигнатур с сервера (или таймаута, тогда идут дефолтные).
	void WaitForSignatures(unsigned int timeoutMs) noexcept;

	// Self-test: прогоняет ВСЕ сигнатуры (тихо), пишет отчёт
	// "WavesDiag\\signature_report.txt" (что живо / что отвалилось) и
	// возвращает число битых. Работает в Release, отладчик не нужен.
	int RunSignatureDiagnostics() noexcept;

	// Parent process path
	inline std::string g_ParentProcessPath = "";

	// Define the function type for the original function
	struct lFuncDef {
		const char* name; const char* def; const char* desc; int (*cfunc)(lua_State* L);
	};
	using tLogPrint = __int64(__fastcall)(__int64 unknownConst,__int64 a1, unsigned int a2, unsigned int type, char* Format, va_list ArgList);
	using tAddCommandToBuffer = void(__fastcall)(uint64_t, void*, void*, int);
	
	//find by "nothing to upload", and xref up
	using tGetClientLogs = void(__fastcall)(void* unkn1, void* unkn2, const char* storageUrl, const char* sign);
	inline tGetClientLogs* fGetClientLogs = nullptr;
	
	// NB: GCC can't parse the MSVC `void(__fastcall)()` form with an empty
	// parameter list. On x64 there is only one calling convention, so dropping
	// __fastcall here is behaviourally identical and builds on both compilers.
	using tExecuteCommandBuffer = void(void);

	inline tAddCommandToBuffer* fAddCommandToBuffer = nullptr;
	inline tExecuteCommandBuffer* fExecuteCommandBuffer = nullptr;

	//можно найти по линковке функций. например RuleConsole
	inline lua_State* vGlobalLuaState = nullptr;
	//можно найти по строке __tostring
	using tlua_pushlstring = void(__fastcall)(lua_State*, const char*, size_t);
	inline tlua_pushlstring* flua_pushlstring = nullptr;

	//ищется по добавлению всяких функций. например RuleConsole
	using tLuaAddCFunction = void(__fastcall)(lua_State* L, lFuncDef* params);
	inline tLuaAddCFunction* fLuaAddCFunction = nullptr;

	// 4C 8B DC 49 89 5B ? 49 89 73 ? 57 48 81 EC ? ? ? ? 48 8B D9 49 89 4B
	using tLuaLoad = __int64(__fastcall)(lua_State* L,lua_Reader reader,void* data,const char* chunkname,const char* mode);
	inline tLuaLoad* fLuaLoad = nullptr;
	using tLuaPcall = __int64(__fastcall)(lua_State* L);
	inline tLuaPcall* fLuaPcall = nullptr;


	//внутри функции loadstring это функция которая вызывается с параметрами func(a1, 2, 0LL) к концу. В самой функции %s expected, got %s
	using tluaL_checklstring = const char* (__fastcall)(lua_State*, unsigned int, size_t*);
	inline tluaL_checklstring* fluaL_checklstring = nullptr;

	//ищется по всяким ссылкам gaijinent, gaijin, pixelstorm
	using tGetLink = customLink*(__fastcall)(customLink* ret, char a2, int64_t int128_structptr, int64_t int64_structptr);
	inline tGetLink* fGetLink = nullptr;

	//lua mods, search by Can't read file '%.*s' (или внутри функции которая вызывает gamedata/def/main.lua)
	using tReadLua = bool(__fastcall)(__int64 a1, poebota_c*, char a3);
	inline tReadLua* fReadLua = nullptr;

	//ProtoServer::ProcessHandshakeHelloAck: remote sent wrong identity on %s
	inline char* vProtoKey = nullptr;
	//RakNet::InitializeSecurity failed
	inline char* vRakNetKeyPublic = nullptr;
	inline char* vRakNetKeyPrivate = nullptr;

	//ищется по строке NetworkSystem. could not use LAN_LOCATOR, это указатель на адрес с проверкой if ( (v12 == 4 || ... ) одной строчкой выше этого принта
	inline char* vPatchLanLocator = nullptr;
	//аналогично LAN_LOCATOR, только ищем по строчке Lan multiplayer
	inline char* vPatchLanMultiplayer = nullptr;
	
	//каредитор хендлер это a1 в функции которая содержит строку #GARAGE_ERROR_CANT_LIFT_TIP (вроде ещё перед AnimatedEntity)
	inline uintptr_t* vCarEditor = nullptr; //a1 в функции которая содержит StopDecorateViewRelay. Идём немного вверх и там off_ это наш каредитор
	//в контроллере каредитора - case26
	//dword внутри функции установки детали из каредитор хендлера.
	inline uintptr_t* vCarEditorMaxEntities = nullptr; 
	//qword внутри функции установки детали из каредитор хендлера.
	inline uintptr_t* vCarEditorEntityChunks = nullptr; 

	using tPlaceCarPart = char (__fastcall)(uintptr_t a1, int a2);
	inline tPlaceCarPart* fPlaceCarPart = nullptr;
	using tTakeCarPart = char (__fastcall)(uintptr_t a1);
	inline tTakeCarPart* fTakeCarPart = nullptr;

	//для того чтобы убрать ограничения редактора. Сама функция ищется по строке NO_WELD_POINTS
	using tShowError = char (__fastcall)(int64_t state);
	inline tShowError* fShowError = nullptr;
	//откатывает детали. Находится внутри функции decal_sound, вызов выглядит так: fTurnBackPart(v6, 2u, 0);
	using tTurnBackPart = char * (__fastcall)(char* a1, unsigned int a2, unsigned int a3);
	inline tTurnBackPart* fTurnBackPart = nullptr;


	//в функции которая забинжена на кнопку PasteBtn. Ассемблерные адреса. Строка Couldn't get clipboard data
	inline char* mPatchPasteDesignLength_p1 = nullptr;
	inline char* mPatchPasteDesignLength_p2 = nullptr;
	inline char* mPatchPasteDesignLength_p3 = nullptr;
	inline char* mPatchPasteDesignLength_p4 = nullptr;

	inline uintptr_t* vNetworkFuncTable;

	inline uintptr_t* vMagicXmm; //ищется по строке Type: '%s', id: %d, def = '%s', xmm внутри

	//qword на функцию в которой есть строка CarEditor::SetFocusParts: entity not found, выше строки:
	/*
	while ( 1 )
    {
      v5 = *v3;
      ++v4;
      v6 = dword_7FF62D8E7C20;
      v7 = Smngr; <<ВОТВОТВОТВОТВОТВОТВОТВОТВОТ
      v8 = *v3 & 0xFFFFFF;
      dword_7FF62E08E7E8 = v4;
      if ( (unsigned int)v8 >= dword_7FF62D8E7C20 )
        break;
      v9 = *(_QWORD *)(Smngr + 8 * (v8 >> 11));
	*/

	//sv_kick
	//using tServerKick = __int64 __fastcall (__int64 nullptrr, unsigned int playerindex, unsigned int reason);
	//inline tServerKick* fServerKick = nullptr;
	
	//ищется по Jacob и первая ссылка. рандомит имя бота
	using tRandomBotName = char*();
	inline tRandomBotName* fRandomBotName = nullptr;

	inline uintptr_t* vBotClassOffset;

	inline char* vRemoveCrashReport;

	using tSpawnBot = __int64 __fastcall (uintptr_t* classptr, int playerscount, char isUnkn);
	inline tSpawnBot* fSpawnBot = nullptr;

	//ищется по выполнениям луа. Например ApplyLuaConfig, concmd_string, ... сложный реверс
	/*using tExecuteLua = __int64 __fastcall (__int64, void* helperFuncPtr, __int64 a3, __int64 a4, __int64 LuaStateOffset22Elements);
	inline tExecuteLua* fExecuteLua = nullptr;
	inline void* execLuaHelperFn = nullptr;
	inline void* cleanLuaHelperFn = nullptr;

	//math.randomseed
	using tEasyLuaExecute = bool __fastcall (__int64 a1, pathWithSize* a2, const char* a3, char a4); //a1 is null, a2 is luastr, a3 is lua_env, a4 is ?? flag
	inline tEasyLuaExecute* fEasyLuaExecute = nullptr;*/

	//using tGetUserGameFolder = char* __fastcall ();
	//inline tGetUserGameFolder* fGetUserGameFolder = nullptr;

	//imgui
	inline char* vui_inspector = nullptr;
	inline char* vcam_carDebugSettings = nullptr;
	inline char* vcinematic_editor = nullptr;
	inline char* vcar_physics_imgui = nullptr;

	//в той же функции которая имеет строку %s: invalid mass value!. Находится на строке вида *(float *)&dword_7FF6C3F1B440 * 0.27777779;
	inline float* vSpeedLimit = nullptr;
	//memory
	//предпоследняя перед концом tGetFileList
	using tGetFileData = __int64* __fastcall (poebota* path_data, __int64* optional_buffer);
	inline tGetFileData* fGetFileData = nullptr;
	//ищется по строке ui/test_layouts/*.xml, после неё первый memcpy, а после него сразу же идёт он
	using tGetFileList = __int64* __fastcall (poebotaRes* result, poebota* input, __int64 limit);
	inline tGetFileList* fGetFileList = nullptr;
	//ищется по File not found
	using tReadFile = __int64* __fastcall (__int64* a1, poebota* a2, __int64 a3, unsigned int a4);
	inline tReadFile* fReadFile = nullptr;
	//__int64 *__fastcall pkz(__int64 *a1, __m128i *a2, int a3, int a4)
	//читает raw данные с файла. внутри fReadFile
	using tReadAsset = __int64* __fastcall (__int64* a1, hyestr_noconst* a2, int a3, int a4);
	inline tReadAsset* fReadAsset = nullptr;
	//char* read_content = reinterpret_cast<char*>(data[28]);
	//unsigned int content_size = *reinterpret_cast<unsigned int*>(reinterpret_cast<char*>(data) + 232);
	using tReaderCtor = __int64* __fastcall (__int64* a1); //создаёт структуру для чтения. __int64[40]
	inline tReaderCtor* fReaderCtor = nullptr;
	using tReaderDtor = __int64* __fastcall (__int64* a1); //удаляет структуру для чтения
	inline tReaderDtor* fReaderDtor = nullptr;

	//идут в паре. Можно найти в конце ui/test_layouts/*.xml
	//От 16.07.2026 поменяли
	/*using tMemoryDeallocate = char __fastcall (__int64 a1, void* block);
	inline tMemoryDeallocate* fMemoryDeallocate = nullptr;
	using tMemoryDeallocateFeature = __int64* __fastcall (void* a1);
	inline tMemoryDeallocateFeature* fMemoryDeallocateFeature = nullptr;*/
	using tMemoryDeallocate = char __fastcall (unsigned __int64 block);
	inline tMemoryDeallocate* fMemoryDeallocate = nullptr;
	using tMemoryDeallocateFallback = __int64* __fastcall (__int64 block);
	inline tMemoryDeallocateFallback* fMemoryDeallocateFallback = nullptr;

	using tGpuFeatureLevel = __int64 __fastcall (__int64 a1);
	inline tGpuFeatureLevel* fGpuFeatureLevel = nullptr;

	using tReadScene = __int64 __fastcall (__int64 a1, __int64 a2, __m128* a3);
	inline tReadScene* fReadScene = nullptr;
	
	//для реплеев в локальной игре
	inline char* vPatchReplay = nullptr;
	using tStartReplayRecord = __int64 __fastcall (__int64 a1); //to lock on hangar loading
	inline tStartReplayRecord* fStartReplayRecord = nullptr; //by string levelsCounter
	using tIsHangar = __int64 __fastcall (__int64 a1);
	inline tIsHangar* fIsHangar = nullptr; //by string is_hangar
	inline int* vReplayManager = nullptr;
	//using tLoadLevelX = __int64 __fastcall (__int64 a1, __int64 a2); //to get if hangar
	//inline tLoadLevelX* fLoadLevelX = nullptr; //levelsCounter

	//это return в функции со строкой "DEBUG MSG: line %d, key: %s
	// return PossibleLocalize(&v10);
	//в целом много где используется
	//using tGetLocalize = const char8_t* (__fastcall)(poebota_c* a1);
	//inline tGetLocalize* fGetLocalize = nullptr;
	using tGetLocalizeNames = const __int64 (__fastcall)(__int64 a1, poebota_c* a2);
	inline tGetLocalizeNames* fGetLocalizeNames = nullptr; //недалеко от строки CHAT_REPLY

	//камера
	inline uintptr_t* vIegCam; //qword внутри GetCameraPos
	inline float* vFovCvar; //float хранилище от квара cam_fpsFovInit
	//РАБОТА С ЭНТИТЯМИ
	//ПОЛУЧЕНИЕ ВСЕХ ЭНТИТЕЙ
	inline uintptr_t* vStringTableArray;
	inline uintptr_t* vEntitiesTable;
	inline uintptr_t* vSomeEntitiesMask;
	using tGetClassByName = uint16_t* __fastcall (const char* class_name);
	inline tGetClassByName* fGetClassByName = nullptr; //рядом со строкой GroupWindow,  (v34 = sub_7FF6DB7B5840(v33);)
	//РАБОТА
	namespace Entities {
		using tSetPos = __int64 __fastcall (EntityStruct* entityPtr, Transform position);
		inline tSetPos* fSetPos = nullptr; //в сетпосе без валидации

		using tHashDefName = __int32 __fastcall (unsigned __int32* result, const char* DefName, __int64 DefLength);
		inline tHashDefName* fHashDefName = nullptr; //внутри lua функции SpawnEntity

		inline uintptr_t* vSomeQwordForSearch;
		using tSearchDefByHash = __int64 __fastcall (__int64* someqword, unsigned int hashedDef);
		inline tSearchDefByHash* fSearchDefByHash = nullptr; //внутри lua функции SpawnEntity

		inline uintptr_t* vQwordForSpawn;
		using tSpawnEntity = __int64 __fastcall (uintptr_t* qword_ptr,unsigned __int16** hashed_def,unsigned __int16* a3, const char* sixteen_zeros, hyestr* a5,int a6,__int64 a7,Transform* a8,char a9,__int32* a10,unsigned __int8 a11);
		inline tSpawnEntity* fSpawnEntity = nullptr; //внутри lua функции SpawnEntity

		// Адрес глобала word_142BF2470 = рантайм-id базового класса Entity.
		// Передаётся как a3 в fSpawnEntity. CreateEntity проверяет is-a так:
		//   v20=*a3; walk def ancestry `while(id > v20)`; ok if id==v20.
		// Хардкод a3=67 был МЕНЬШЕ всех реальных class-id, цикл никогда не
		// находил <=67 и уходил за конец массива ancestry -> AV (V2 ловил как
		// "exception in spawn", ручной спавн крашил игру). &word_142BF2470
		// гарантированно присутствует в ancestry любой Entity, поэтому цикл
		// корректно останавливается на совпадении. Движок сам передаёт этот же
		// глобал (ReadEntityFromXml и кодовые спавнеры).
		inline unsigned __int16* vEntityBaseClassId = nullptr;
		
		using tDespawnEntity = __int64 __fastcall (EntityStruct* entityPtr, __int64 unk); //unk = 0 для Despawn
		inline tDespawnEntity* fDespawnEntity = nullptr; //внутри lua функции Despawn
	}
	//
	inline uintptr_t* vQwordForTraceLine; //внутри lua TraceLine, при вызове fTraceLine
	using tTraceLine = __int64 __fastcall (TraceLineResult* outResult, void* physicsWorldContext, Vec3_aligned* endPos, Vec3_aligned* startPos, void* ignoredEntity, int collisionMask, int unknownFlag);
	inline tTraceLine* fTraceLine = nullptr; //функция со строкой # of calls to TraceLine
	
	using tGAMELOOP = LARGE_INTEGER __fastcall ();
	inline tGAMELOOP* fGAMELOOP = nullptr; //буквально вся игра. главный поток. Ищем часть строки "Negative delta time detected,", идём вверх. Искомая функция должна иметь цикл и возвращаемое значение LARGE_INTEGER
}




