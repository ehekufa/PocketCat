# PocketCat

Визуальный блочный конструктор игр (клон Pocket-Up / Pocket Code) на
[Ran 1.0.1](https://github.com/ehekufa/ranlang) (singularity AOT, без VM) с
**общим интерфейсом на raylib для ПК и Android**: один и тот же
`tools/ui_host.c` рендерит все экраны на обеих платформах (стиль Cloudline,
кириллица, шрифт DejaVu Sans вшит в бинарник).

Блочный каталог основан на [upsouls/Pocket-Up](https://github.com/upsouls/Pocket-Up)
(ревизия `5b2ff2fd6c41f28196c277729cf5d15ca8323998`); идентификаторы блоков
сохранены в данных проекта.

## Структура

| Файл | Назначение |
| --- | --- |
| `main.rn` | ядро: сцены, объекты, блоки, события, сейв v3, диспетчер действий |
| `include/state.rh` | все глобальные слоты и состояние |
| `include/util.rh` | `itoa`, словари имён, тексты статусов |
| `include/catalog.rh` | **генерируется**: данные каталога для движка (.rn) |
| `include/catalog.h` | **генерируется**: тот же каталог для C-интерфейса |
| `include/engine.rh` | блоки, события, управляющие конструкции, физика |
| `include/project.rh` | сохранение/загрузка проекта (плоский бинарный сейв v3) |
| `include/bridge.rh` | FFI-протокол ядро ↔ хост (слоты, действия, ui_pump) |
| `tools/bridge.h`, `tools/bridge.c` | C-хост: таблица слотов, очередь действий |
| `tools/ui_host.c` | **общий UI**: 7 экранов, палитра Cloudline, raylib |
| `tools/bridge_stub.c` | текстовый хост для smoke-тестов в CI |
| `tools/gen_catalog.py` | генератор `catalog.rh` + `catalog.h` (`--check` для CI) |
| `tools/embed_font.py` | `assets/font.ttf` → `tools/font_data.c` (LoadFontFromMemory) |
| `tools/lint_rn.py` | статические проверки до запуска компилятора |
| `tools/package-pocketcat-android.sh` | полный пайплайн сборки APK |
| `pocketcat-aot/` | Gradle-модуль NativeActivity + CMake `libpocketcat.so` |

## Запуск и тесты

Нужен Ran 1.0.1 (singularity):

```sh
git clone --depth 1 --branch 1.0.1 https://github.com/ehekufa/ranlang.git /tmp/ranlang
cd /tmp/ranlang && ./singularity bootstrap

python3 tools/gen_catalog.py --check   # каталоги не устарели
python3 tools/lint_rn.py               # баланс/аргументы/вызовы
singularity check main.rn              # компиляция
singularity run main.rn --c-source tools/bridge_stub.c   # smoke без GUI
```

Десктоп с GUI (raylib, нужен cmake и X11-зависимости):

```sh
cmake -S /tmp/ranlang/third_party/raylib -B build/raylib \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_EXAMPLES=OFF -DBUILD_SHARED_LIBS=ON
cmake --build build/raylib --parallel
python3 tools/embed_font.py assets/font.ttf tools/font_data.c
singularity build main.rn -o pocketcat \
  --c-source tools/bridge.c --c-source tools/ui_host.c --c-source tools/font_data.c \
  --c-include tools --c-include include \
  --c-include /tmp/ranlang/third_party/raylib/src \
  --link-search build/raylib/raylib --link-lib raylib \
  --link-arg -lX11 --link-arg -lXrandr --link-arg -lXinerama \
  --link-arg -lXcursor --link-arg -lGL --link-arg -lpthread --link-arg -ldl --link-arg -lm
PC_SMOKE=1 ./pocketcat    # автозакрытие через ~30 кадров
```

CI (`.github/workflows/ci.yml`) — check/lint/smoke + desktop GUI-сборка под xvfb.

## Android APK

`.github/workflows/android.yml` на каждом push и по тегу `apk-v*`:

1. `package-pocketcat-android.sh`: embed шрифта → `singularity emit-c` →
   кросс-сборка `libpocketcat.so` (arm64-v8a + x86_64, NDK 27.2, minSdk 23)
   через CMake + raylib (PLATFORM=Android, native-activity glue) →
   Gradle `:pocketcat-aot:assembleDebug` → apksigner/zipalign.
2. Артефакт `pocketcat-debug-apk`.
3. На тег `apk-v*` — GitHub Release с прямой ссылкой на `.apk`.

Локально: Android SDK + NDK, `GRADLE=gradle8.9` и
`bash tools/package-pocketcat-android.sh <sdk-dir> ./pocketcat-debug.apk`.

## Формат проекта

Сохранение — `PocketCat-project.sav` (сейв v3): `<keyid> <count> <values>`,
ключ1 = версия 3, далее состояние сцен/объектов/переменных/блоков. Тексты
(названия сцен/объектов) — числовые слоты из позиционных словарей
`include/util.rh`.

## Ограничения

- имена создаются из фиксированного словаря (текстового ввода нет);
- полного паритета с Pocket-Up пока нет: рисование костюмов, формулы и часть
  блоков не перенесены.
