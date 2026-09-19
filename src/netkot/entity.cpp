#include "entity.h"

bool EditorV2Enabled = false;

GameCamera* GetCamera() {
	if (!xocore::vIegCam || !*xocore::vIegCam) return nullptr;
	return *(GameCamera**)xocore::vIegCam;
}

Vec3 GetCameraDir(GameCamera* camera) {
	if (!camera) return { 0.0f, 0.0f, 0.0f };

	// Направление = Точка взгляда (joint) - Позиция глаза (position)
	Vec3 dir;
	dir.x = camera->joint.x - camera->position.x;
	dir.y = camera->joint.y - camera->position.y;
	dir.z = camera->joint.z - camera->position.z;

	return dir;
}

uint16_t GetClassIdFromName(const char* class_name) {
	if (!class_name) return 0;

	// ЗАМЕНИ НА СВОЙ АДРЕС ИЛИ ПАТТЕРН-СКАНЕР
	// Например: uintptr_t func_addr = base_address + 0x205840; (если база была 7FF6CA000000)

	uint16_t* ptr_id = xocore::fGetClassByName(class_name);

	// Если функция вернула валидный указатель, разыменовываем его
	return ptr_id ? *ptr_id : 0;
}

// Проверка типа (отсеивает служебные объекты)
// target_class_id - это ID класса, который мы ищем (например, ID базового GameObject)
bool IsValidClass(EntityStruct* entity, uint16_t target_class_id) {
	// В IDA: v5 = *(_QWORD *)(v11 + 8);
	uint16_t* class_ids = *(uint16_t**)((uintptr_t)entity + 8);
	if (!class_ids) return false;

	uint16_t current_id = *class_ids;
	if (current_id == target_class_id) return true;

	// В IDA: while ( v14 > v12 ) ...
	// Массив отсортирован по убыванию, ищем наш ID
	while (current_id > target_class_id) {
		class_ids++; // Сдвигаемся на следующий uint16_t
		current_id = *class_ids;
		if (current_id == target_class_id) return true;
	}
	return false;
}

// Проверка префикса имени
bool CheckEntityPrefix(EntityStruct* entity, const char* prefix) {
	if (!prefix || prefix[0] == '\0') return true; // Если префикс не задан, пропускаем всё

	// В IDA: v15 = (unsigned __int16)*(_DWORD *)(v11 + 28);
	uint32_t name_info = *(uint32_t*)((uintptr_t)entity + 28);
	uint16_t name_offset = (uint16_t)name_info;
	uint16_t table_index = (name_info >> 16) & 0xFFF;

	// В IDA: v17 = *(_QWORD *)(xmmword_7FF6CCDA7380 + 8LL * ...);
	// ВАЖНО: Тебе нужно добавить xocore::vStringTableArray (адрес xmmword_7FF6CCDA7380)
	uintptr_t string_table = *(uintptr_t*)(xocore::vStringTableArray + 8 * table_index);
	if (!string_table) return false;

	// В IDA: v18 = *(_DWORD *)(v17 + v15 + 8); (Длина строки)
	uint32_t str_len = *(uint32_t*)(string_table + name_offset + 8);

	// В IDA: v16 + v17 (Указатель на char*)
	const char* str_data = (const char*)(string_table + name_offset + 12);

	size_t prefix_len = strlen(prefix);
	if (str_len < prefix_len) return false;

	// В IDA: memcmp((const void *)(v16 + v17), Prefix, (unsigned int)v5)
	return memcmp(str_data, prefix, prefix_len) == 0;
}

// Замените std::vector<uintptr_t> на std::vector<MyUnknownStruct*>
// Добавили class_filter (строка) вместо хардкодного uint16_t
void GetActiveEntities(uint32_t& out_count, std::vector<EntityStruct*>& out_pointers, const char* prefix_filter = nullptr, const char* class_filter = nullptr) {
	out_count = 0;
	out_pointers.clear();

	uintptr_t registry_base = *(uintptr_t*)(*(uintptr_t*)xocore::vSomeEntitiesMask + 24);
	if (!registry_base) return;

	// Получаем ID класса один раз перед циклом, чтобы не нагружать процессор
	uint16_t target_class_id = 0;
	if (class_filter) {
		target_class_id = GetClassIdFromName(class_filter);
		if (target_class_id == 0) {
			printf("Class '%s' not found in engine dictionary!\n", class_filter);
			return; // Если класс не найден, нет смысла сканировать
		}
	}

	uint32_t* level2_bitset = *(uint32_t**)(registry_base + 40);
	uint32_t capacity = *(uint32_t*)(registry_base + 48);
	uint32_t dword_count = (capacity + 31) / 32;

	for (uint32_t i = 0; i < dword_count; ++i) {
		uint32_t mask = level2_bitset[i];
		if (!mask) continue;

		unsigned long bit_pos;
		while (_BitScanForward(&bit_pos, mask)) {
			mask ^= (1 << bit_pos);

			uint32_t entity_id = (i * 32) + bit_pos;
			uint32_t chunk_index = entity_id >> 11;
			uint32_t local_index = entity_id & 0x7FF;

			uintptr_t chunk_ptr = *(uintptr_t*)(*(uintptr_t*)xocore::vEntitiesTable + 8 * chunk_index);

			if (chunk_ptr) {
				EntityStruct* entity_ptr = *(EntityStruct**)(chunk_ptr + 16 * local_index + 8);

				if (entity_ptr) {
					// 1. Фильтр по классу
					if (target_class_id != 0 && !IsValidClass(entity_ptr, target_class_id)) {
						continue;
					}

					// 2. Фильтр по префиксу
					if (prefix_filter && !CheckEntityPrefix(entity_ptr, prefix_filter)) {
						continue;
					}

					out_pointers.push_back(entity_ptr);
					out_count++;
				}
			}
		}
	}
}

void ScanAllEntities() {
	uintptr_t base = *(uintptr_t*)(xocore::vSomeEntitiesMask);
	uintptr_t v14 = *(uintptr_t*)(base + 24); // +24 байта
	uint32_t maxCount = *(uint32_t*)(v14 + 48); // +48 байт
	printf("By our cap is %d \n", maxCount);


	uint32_t out_count = 0;
	std::vector<EntityStruct*> out_pointers{};

	GetActiveEntities(out_count, out_pointers, nullptr, nullptr);
	for (int i = 0; i < out_pointers.size(); i++) {
		EntityStruct* entity = out_pointers[i];
		// Теперь поля доступны через точку/стрелку
		const char* classname = entity->methods->fGetClass()->name;
		printf("Entity at: %p (%s) | Pos: X:%.2f Y:%.2f Z:%.2f, defname: %s\n",
			entity,
			classname,
			entity->transformation.position.x,
			entity->transformation.position.y,
			entity->transformation.position.z,
			GetEntityDefName(entity));
		Transform newTransformation = entity->transformation;
		//newTransformation.position = { 3.0f, 2.0f, 1.0f };
		//newTransformation.scale = { 4.2f, 1.0f, 1.0f };
		//xocore::Entities::fSetPos(entity, newTransformation);
	}

	printf("Count: %d %lld\n", out_count, out_pointers.size());

}

bool SearchDefInTable(__int64* result, const char* name) {
	unsigned __int32 result_hash = 0;
	xocore::Entities::fHashDefName(&result_hash, name, strlen(name));
	*result = xocore::Entities::fSearchDefByHash(*(__int64**)xocore::Entities::vSomeQwordForSearch, result_hash);
	if (*result == 0)
	{
		return false;
	}
	return true;
}

std::string GenerateRandomName(size_t length) {
	const std::string characters = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
	std::random_device rd;
	std::mt19937 generator(rd());
	std::uniform_int_distribution<> distribution(0, characters.size() - 1);

	std::string random_str;
	for (size_t i = 0; i < length; ++i) {
		random_str += characters[distribution(generator)];
	}
	return random_str;
}

// Безопасное чтение памяти игры: ReadProcessMemory не кидает AV на плохом
// указателе, а просто возвращает FALSE
template <typename T>
static bool SafeReadMem(uintptr_t addr, T& out) {
	SIZE_T n = 0;
	return ReadProcessMemory(GetCurrentProcess(), (LPCVOID)addr, &out, sizeof(T), &n) && n == sizeof(T);
}

EntityStruct* SpawnEntity(const char* defName, const char* mobName, Transform initTransform) {
	// пошаговая диагностика: спавн в рантайме нестабилен, лог показывает где обрыв
	printf("[spawn] tid=%lu def=%s\n", GetCurrentThreadId(), defName ? defName : "(null)");

	if (!xocore::Entities::vQwordForSpawn) {
		printf("[spawn] vQwordForSpawn is null (pattern not found)\n");
		return nullptr;
	}
	uintptr_t first_raw = 0;
	if (!SafeReadMem((uintptr_t)xocore::Entities::vQwordForSpawn, first_raw) || !first_raw) {
		printf("[spawn] *vQwordForSpawn unreadable/null (vQwordForSpawn=%p)\n",
			(void*)xocore::Entities::vQwordForSpawn);
		return nullptr;
	}
	uintptr_t* first = (uintptr_t*)first_raw;

	// container = *(ctx + 0x28). Движок во ВСЕХ спавн-хелперах (проверено в IDA:
	// SpawnEntity-хелперы + Clip/SceneCollision спавнеры) берёт EntityContainer как
	// *(ctx + 40), т.е. индекс [5], а НЕ [3] (+0x18). Старый [3] читал мусор →
	// "first[3] unreadable/null" и краш при вызове fSpawnEntity с битым this.
	uintptr_t spawnTarget = 0;
	if (!SafeReadMem((uintptr_t)(first + 5), spawnTarget) || !spawnTarget) {
		printf("[spawn] container *(ctx+0x28) unreadable/null (ctx=%p)\n", (void*)first);
		return nullptr;
	}

	__int64 hashed_def = 0;
	if (!SearchDefInTable(&hashed_def, defName)) {
		printf("[spawn] def '%s' not found in table\n", defName);
		return nullptr;
	}
	// a3 = адрес рантайм-id базового класса Entity (word_142BF2470). CreateEntity
	// делает is-a проверку: v20=*a3; идёт по ancestry дефа `while(id > v20)`; ok
	// если id==v20. Раньше сюда передавали &idk1 c ХАРДКОДОМ 67 — он меньше всех
	// реальных class-id, цикл не находил <=67 и уходил за конец массива ancestry
	// -> access violation (V2 ловил "exception in spawn", ручной спавн крашил
	// игру). &word_142BF2470 гарантированно есть в ancestry любой Entity.
	if (!xocore::Entities::vEntityBaseClassId) {
		printf("[spawn] vEntityBaseClassId is null (sig not resolved) — aborting spawn to avoid crash\n");
		return nullptr;
	}
	printf("[spawn] first=%p target=%p hashed=%p — calling fSpawnEntity\n",
		(void*)first, (void*)spawnTarget, (void*)hashed_def);
	alignas(16) char zeros[16] = { 0 };
	hyestr nameStr;

	std::string tempName;
	if (mobName == nullptr) {
		tempName = GenerateRandomName(16);
		nameStr.data = tempName.c_str();
	}
	else {
		nameStr.data = mobName;
	}
	nameStr.length = strlen(nameStr.data);

	__int32 sx = -1;
	// ПОСЛЕДНИЙ аргумент (a11) ДОЛЖЕН быть 1, а не 0.
	// CreateEntity (fSpawnEntity) содержит клиентский assert:
	//   if (isClient && *networkId == -1 && !a11) __debugbreak();
	// "Try to spawn network entity w/o specified networkId". Мы — клиент на
	// приватном сервере, а Chassis_* и прочие геймплей-энтити СЕТЕВЫЕ, networkId
	// не задан (sx=-1) → при a11=0 движок падал. a11=1 уводит на ветку
	// "заспавнить ЛОКАЛЬНУЮ сетевую энтити с сгенерированным id" (движковые
	// спавнеры не падают лишь потому, что крутятся серверно, isClient=0).
	__int64 retaddr = xocore::Entities::fSpawnEntity((uintptr_t*)spawnTarget, (unsigned __int16**)hashed_def, xocore::Entities::vEntityBaseClassId, zeros, &nameStr, 1, 0LL, &initTransform, 0, &sx, 1);

	printf("[spawn] fSpawnEntity returned %p\n", (void*)retaddr);
	return (EntityStruct*)retaddr;
}

void DespawnEntity(EntityStruct* entity) {
	xocore::Entities::fDespawnEntity(entity, 0);
}
void SetProperty(EntityStruct* entity, const char* key, const char* val) {
	// спавн может вернуть nullptr (нет def / лимит энтитей) — не падаем
	if (!entity || !entity->methods || !entity->methods->fSetProp || !key || !val) return;
	entity->methods->fSetProp(entity, key, val);
}

EntityStruct* SpawnEntity(const char* defName, const char* mobName = nullptr) {
	Transform defaultTransform;
	defaultTransform.position = { 0, 0, 0 };
	defaultTransform.rotation = { 0, 0, 0, 1 };
	defaultTransform.scale = { 1, 1, 1 };

	return SpawnEntity(defName, mobName, defaultTransform);
}

bool TraceLine(const Vec3& start, const Vec3& end, bool onlyStatic, TraceLineResult& outResult) {
	void** worldContextPtr = (void**)xocore::vQwordForTraceLine;
	if (!worldContextPtr || !*worldContextPtr) {
		return false;
	}
	void* worldContext = *worldContextPtr;

	int mask = onlyStatic ? 14 : 6619407;

	memset(&outResult, 0, sizeof(TraceLineResult));

	Vec3_aligned start_align = { start.x, start.y, start.z };
	Vec3_aligned end_align = { end.x, end.y, end.z };


	xocore::fTraceLine(&outResult, worldContext, (Vec3_aligned*)&start_align, (Vec3_aligned*)&end_align, nullptr, mask, 1);

	return outResult.hitEntity != nullptr;
}

const char* GetEntityDefName(EntityStruct* entity) {
	if (!entity || !entity->pDef) {
		return nullptr;
	}

	uint32_t stringId = entity->pDef->nameId;

	uint32_t chunkIndex = (stringId >> 16) & 0xFFF;
	uint16_t offsetInChunk = static_cast<uint16_t>(stringId);

	uintptr_t chunkAddress = (*(uintptr_t**)xocore::vMagicXmm)[chunkIndex];
	if (!chunkAddress) {
		return nullptr;
	}

	const char* defName = reinterpret_cast<const char*>(chunkAddress + offsetInChunk + 12);

	return defName;
}
std::string GetEntityName(EntityStruct* entity) {
	return "";
}

// Имя entity в мире (та же логика, что CheckEntityPrefix, но возвращает строку).
// При любой невалидности возвращает "".
std::string GetEntityWorldName(EntityStruct* entity) {
	if (!entity || !xocore::vStringTableArray) return "";

	uint32_t name_info = 0;
	if (!SafeReadMem((uintptr_t)entity + 28, name_info)) return "";
	uint16_t name_offset = (uint16_t)name_info;
	uint16_t table_index = (name_info >> 16) & 0xFFF;

	uintptr_t string_table = 0;
	if (!SafeReadMem((uintptr_t)xocore::vStringTableArray + 8ull * table_index, string_table)) return "";
	if (!string_table) return "";

	uint32_t str_len = 0;
	if (!SafeReadMem(string_table + name_offset + 8, str_len)) return "";
	if (str_len == 0 || str_len > 255) return "";

	char buf[256] = {};
	SIZE_T n = 0;
	if (!ReadProcessMemory(GetCurrentProcess(), (LPCVOID)(string_table + name_offset + 12), buf, str_len, &n) || n != str_len)
		return "";
	return std::string(buf, str_len);
}

// Резолв интернированной строки по nameId. ТА ЖЕ индирекция, что в
// GetEntityDefName: pool_array = *vMagicXmm (доп. разыменование!); chunk =
// pool_array[(nameId>>16)&0xFFF]; строка = chunk + offset + 12 (null-terminated).
// БАГ 1-й версии: индексировал сам vMagicXmm без первого разыменования -> все
// имена пустые -> "0 defs".
static std::string ResolveInternedName(uint32_t nameId) {
	if (!xocore::vMagicXmm) return "";
	uint32_t chunkIndex = (nameId >> 16) & 0xFFF;
	uint16_t offset = (uint16_t)nameId;

	uintptr_t poolArray = 0;
	if (!SafeReadMem((uintptr_t)xocore::vMagicXmm, poolArray) || !poolArray) return "";
	uintptr_t chunkAddr = 0;
	if (!SafeReadMem(poolArray + 8ull * chunkIndex, chunkAddr) || !chunkAddr) return "";

	// читаем до 255 байт и берём по нуль-терминатору (как GetEntityDefName)
	char buf[256] = {};
	SIZE_T n = 0;
	if (!ReadProcessMemory(GetCurrentProcess(), (LPCVOID)(chunkAddr + offset + 12), buf, sizeof(buf) - 1, &n) || n == 0)
		return "";
	buf[sizeof(buf) - 1] = '\0';
	return std::string(buf); // до первого \0
}

// Перечисляет ВСЕ дефы из таблицы (*vSomeQwordForSearch). Таблица — открытая
// хэш-мапа (см. fSearchDefByHash sub_14077B290): table+0x00 = массив записей
// (по 72 байта: +0x00 указатель на класс-дескриптор, +0x08 nameId дефа),
// table+0x28 = массив голов бакетов (u32-индексы), table+0x30 = массив цепочки
// (next-индексы), table+0x3C = маска (кол-во бакетов - 1). Имя класса берём из
// classDesc+0x20 (nameId) — используем как группу.
void EnumerateDefs(std::vector<std::pair<std::string, std::string>>& out) {
	out.clear();
	if (!xocore::Entities::vSomeQwordForSearch) return;

	uintptr_t table = 0;
	if (!SafeReadMem((uintptr_t)xocore::Entities::vSomeQwordForSearch, table) || !table) return;

	uintptr_t entriesBase = 0, bucketsPtr = 0, chainPtr = 0;
	uint32_t mask = 0;
	if (!SafeReadMem(table + 0x00, entriesBase) || !entriesBase) return;
	if (!SafeReadMem(table + 0x28, bucketsPtr) || !bucketsPtr) return;
	if (!SafeReadMem(table + 0x30, chainPtr) || !chainPtr) return;
	if (!SafeReadMem(table + 0x3C, mask)) return;
	if (mask == 0 || mask > 0x00FFFFFF) return; // sanity: не гоним цикл на мусоре

	out.reserve(4096);
	uint32_t walked = 0; // диагностика: сколько записей обошли vs сколько имён достали
	for (uint32_t b = 0; b <= mask; ++b) {
		uint32_t idx = 0xFFFFFFFF;
		if (!SafeReadMem(bucketsPtr + 4ull * b, idx)) continue;
		int guard = 0;
		while (idx != 0xFFFFFFFF && guard++ < 2000000) {
			++walked;
			uintptr_t entry = entriesBase + 72ull * idx;
			uint32_t defNameId = 0;
			uintptr_t classDesc = 0;
			SafeReadMem(entry + 0x00, classDesc);
			SafeReadMem(entry + 0x08, defNameId);

			std::string defName = ResolveInternedName(defNameId);
			if (!defName.empty()) {
				std::string clsName;
				if (classDesc) {
					uint32_t clsNameId = 0;
					if (SafeReadMem(classDesc + 0x20, clsNameId))
						clsName = ResolveInternedName(clsNameId);
				}
				out.emplace_back(std::move(defName), std::move(clsName));
			}

			uint32_t next = 0xFFFFFFFF;
			if (!SafeReadMem(chainPtr + 4ull * idx, next)) break;
			idx = next;
		}
	}
	printf("[EnumerateDefs] table=%p entries=%p mask=%u walked=%u resolved=%zu\n",
		(void*)table, (void*)entriesBase, mask, walked, out.size());
}

EntityStruct* CarEditorGetGhostPart() {
	uintptr_t car_editor = *xocore::vCarEditor;

	if (!car_editor) return nullptr;

	uint32_t entity_id = *(uint32_t*)(car_editor + 21536);

	uint32_t index = entity_id & 0xFFFFFF;
	uint8_t salt = (entity_id >> 24) & 0xFF;

	uint32_t max_entities = *(uint32_t*)xocore::vCarEditorMaxEntities;
	printf("max ent: %d\n", max_entities);
	if (index >= max_entities) {
		return nullptr;
	}

	uint32_t chunk_index = index >> 11;
	uint32_t local_index = index & 0x7FF;

	uintptr_t chunk_array_base = *(uintptr_t*)xocore::vCarEditorEntityChunks;
	uintptr_t current_chunk = *(uintptr_t*)(chunk_array_base + (chunk_index * 8));
	printf("chnk ent: %d\n", current_chunk);

	if (!current_chunk) return nullptr;

	uintptr_t entity_entry = current_chunk + (16 * local_index);

	uint8_t is_alive = *(uint8_t*)(entity_entry + 1);
	uint8_t current_salt = *(uint8_t*)(entity_entry + 0);

	if (is_alive != 1) return nullptr;

	if (current_salt != salt) return nullptr;

	uintptr_t final_ptr = *(uintptr_t*)(entity_entry + 8);

	printf("[Debug] Ghost Part Address: %p\n", (void*)final_ptr);

	return (EntityStruct*)final_ptr;
}

EntityStruct* CarEditorGetHoveredPart() {
	uintptr_t car_editor = *xocore::vCarEditor;
	if (!car_editor) return nullptr;

	// Смещение для объекта под курсором: 21504 (0x5400)
	uint32_t entity_id = *(uint32_t*)(car_editor + 21504);

	// Дальше логика полностью идентична
	uint32_t index = entity_id & 0xFFFFFF;
	uint8_t salt = (entity_id >> 24) & 0xFF;

	uint32_t max_entities = *(uint32_t*)xocore::vCarEditorMaxEntities;
	if (index >= max_entities) return nullptr;

	uint32_t chunk_index = index >> 11;
	uint32_t local_index = index & 0x7FF;

	uintptr_t chunk_array_base = *(uintptr_t*)xocore::vCarEditorEntityChunks;
	uintptr_t current_chunk = *(uintptr_t*)(chunk_array_base + (chunk_index * 8));

	if (!current_chunk) return nullptr;

	uintptr_t entity_entry = current_chunk + (16 * local_index);

	// Проверка валидности
	if (*(uint8_t*)(entity_entry + 1) != 1) return nullptr;
	if (*(uint8_t*)(entity_entry + 0) != salt) return nullptr;

	return (EntityStruct*)*(uintptr_t*)(entity_entry + 8);
}

void ReplacePartAtCurrentPosition() {
	uintptr_t car_editor = *xocore::vCarEditor;
	if (!car_editor) return;

	xocore::fTakeCarPart(car_editor);

	//ставим деталь
	//похуй
	/*if (CarEditorGetGhostPart() != nullptr) {
		// 4. Сразу ставим её обратно
		bool prev = Editor::forceDisableErrors;
		Editor::forceDisableErrors = true;
		std::this_thread::sleep_for(std::chrono::milliseconds(50));
		xocore::fPlaceCarPart(car_editor, 0);
		Editor::forceDisableErrors = prev;
		printf("[Debug] Деталь успешно перевыбрана и поставлена\n");
	}*/
}

// Проверка одного float на finite (не NaN, не Inf)
static bool F(float v) { return std::isfinite(v); }

void SafeSetPos(EntityStruct* ent, Transform t) {
	if (!ent) return;
	try {
		constexpr float MAX_COORD = 100000.0f;
		if (std::abs(t.position.x) > MAX_COORD ||
			std::abs(t.position.y) > MAX_COORD ||
			std::abs(t.position.z) > MAX_COORD) return;

		constexpr float MIN_SCALE = -1.00f;
		constexpr float MAX_SCALE = 100.0f;
		t.scale.x = std::clamp(t.scale.x, MIN_SCALE, MAX_SCALE);
		t.scale.y = std::clamp(t.scale.y, MIN_SCALE, MAX_SCALE);
		t.scale.z = std::clamp(t.scale.z, MIN_SCALE, MAX_SCALE);

		// Проверка на NaN и Inf
		if (!F(t.position.x) || !F(t.position.y) || !F(t.position.z)) return;
		if (!F(t.rotation.x) || !F(t.rotation.y) || !F(t.rotation.z) || !F(t.rotation.w)) return;

		// Нормализация кватерниона на всякий случай
		float qLen = std::sqrt(t.rotation.x * t.rotation.x + t.rotation.y * t.rotation.y +
			t.rotation.z * t.rotation.z + t.rotation.w * t.rotation.w);
		if (qLen > 1e-6f) {
			t.rotation.x /= qLen; t.rotation.y /= qLen;
			t.rotation.z /= qLen; t.rotation.w /= qLen;
		}
		else {
			t.rotation = { 0.f, 0.f, 0.f, 1.f };
		}

		// 2. ФИЛЬТР СПАМА (Epsilon Check)
		// Получаем текущий трансформ объекта прямо из структуры
		Transform& current = ent->transformation;

		// Квадрат дистанции (быстрее, чем sqrt)
		float distSq = (t.position.x - current.position.x) * (t.position.x - current.position.x) +
			(t.position.y - current.position.y) * (t.position.y - current.position.y) +
			(t.position.z - current.position.z) * (t.position.z - current.position.z);

		float scaleDistSq = (t.scale.x - current.scale.x) * (t.scale.x - current.scale.x) +
			(t.scale.y - current.scale.y) * (t.scale.y - current.scale.y) +
			(t.scale.z - current.scale.z) * (t.scale.z - current.scale.z);

		// Разница в повороте через Dot Product кватернионов
		float quatDot = t.rotation.x * current.rotation.x +
			t.rotation.y * current.rotation.y +
			t.rotation.z * current.rotation.z +
			t.rotation.w * current.rotation.w;

		// Пропускаем ТОЛЬКО практически идентичный ретрансфер (мышь стоит на месте).
		// ВАЖНО: гизмо-путь одиночного объекта применяет поворот ПОКАДРОВО-ИНКРЕМЕНТНО
		// (матрица пересобирается из живого трансформа каждый кадр). Старый порог
		// quatDot > 0.9999 (~1.6°) выбрасывал почти каждый кадр вращения при плавном
		// драге — объект поворачивался в разы меньше, чем гизмо (баг "180°→45°").
		// Теперь порог ~0.02° по повороту и 0.1мм по позиции: реальные инкременты
		// проходят, а дубли (мышь неподвижна) по-прежнему гасятся.
		if (distSq < 1e-8f && scaleDistSq < 1e-8f && std::abs(quatDot) > 0.99999994f) {
			return;
		}
	}
	catch (...) {
		printf("UNHANDLED EXCEPTION IN MATH\n");
	}
	try {
		// 3. Отправка в движок
		//xocore::Entities::fSetPos(ent, t);
		GameLoopWork::AddTransformTask(ent, t);
	}
	catch (const std::exception& e) {
		printf("EXCEPTION HH: %s\n", e.what());
		//MessageBoxA(MB_OK,ex.what(),"AAAAAAAAA",NULL);
	}
	catch (...) {
		printf("UNHANDLED EXCEPTION\n");
		//MessageBoxA(MB_OK,"Suka blyat exception","BLYAT",NULL);
	}
}