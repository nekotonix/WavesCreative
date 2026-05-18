import os
from pathlib import Path

EXTENSIONS = {'.cpp', '.h', '.cxx', '.hpp', '.c'}

def fix_mojibake_string(text):
    """
    Посимвольно переводит латинские символы-заменители обратно в кириллицу.
    Не трогает нормальный UTF-8 и ASCII.
    """
    fixed = []
    changed = False
    
    for char in text:
        code = ord(char)
        
        # Основной блок кириллицы А-я (который превратился в латиницу À-ÿ)
        if 192 <= code <= 255:
            fixed.append(chr(code + 848))  # Сдвиг напрямую в таблицу UTF-8 кириллицы
            changed = True
        # Отдельные спецсимволы, ломающиеся при таком сбое:
        elif code == 168:  # ¨ -> Ё
            fixed.append(chr(1025))
            changed = True
        elif code == 184:  # ¸ -> ё
            fixed.append(chr(1105))
            changed = True
        elif code == 185:  # ¹ -> №
            fixed.append(chr(8470))
            changed = True
        else:
            fixed.append(char)  # Оставляем символ как есть (ASCII или нормальный UTF-8)
            
    return "".join(fixed), changed

def process_file(filepath):
    # Читаем файл как UTF-8 (utf-8-sig автоматически отсечет BOM если он есть)
    try:
        with open(filepath, 'r', encoding='utf-8-sig', errors='ignore') as f:
            content = f.read()
    except Exception as e:
        return False, f"Ошибка чтения: {e}"

    # Лечим текст от кракозябр
    fixed_content, changed = fix_mojibake_string(content)

    if changed:
        # Создаем резервную копию исходного (битого) файла
        backup_path = filepath.with_suffix(filepath.suffix + '.bak')
        with open(backup_path, 'w', encoding='utf-8') as f:
            f.write(content)
            
        # Записываем исправленный текст обратно в UTF-8 с BOM (идеально для MSVC/Visual Studio)
        with open(filepath, 'w', encoding='utf-8-sig') as f:
            f.write(fixed_content)
            
        return True, "Кракозябры успешно вылечены"
        
    return False, "Файл чист, исправлений не требуется"

def main():
    directory = '.'
    print(f"Сканируем файлы {EXTENSIONS} на наличие скрытых кракозябр...\n")
    
    modified_count = 0
    for path in Path(directory).rglob('*'):
        if path.is_file() and path.suffix.lower() in EXTENSIONS:
            try:
                changed, reason = process_file(path)
                if changed:
                    print(f"[ИСПРАВЛЕН] {path.name} -> {reason}")
                    modified_count += 1
            except Exception as e:
                print(f"[ОШИБКА] {path.name}: {e}")

    print(f"\nГотово! Успешно восстановлено файлов: {modified_count}")

if __name__ == "__main__":
    main()