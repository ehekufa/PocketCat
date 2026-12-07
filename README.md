# PocketCat

Визуальный блочный конструктор игр (клон Pocket-Up / Pocket Code), полностью
переписанный на [Ran](https://github.com/ehekufa/ranlang) — язык с встроенной
2D-графикой и GUI: сцена, редактор и запуск проекта живут в одном .rn-скрипте,
Slint и Rust-движок больше не нужны.

Блочный каталог основан на [upsouls/Pocket-Up](https://github.com/upsouls/Pocket-Up)
(ревизия `5b2ff2fd6c41f28196c277729cf5d15ca8323998`); идентификаторы блоков
сохранены в данных проекта.

## Структура

| Файл | Назначение |
| --- | --- |
| `main.rn` | сборка экранов, кнопки, цикл `main()` |
| `include/state.rh` | все глобальные массивы и состояние (параллельные `[i64]`) |
| `include/util.rh` | `itoa`, словари имён, тексты статусов |
| `include/catalog.rh` | **генерируется** из `ui/block-catalog.json` (14 категорий, 243 блока) |
| `include/engine.rh` | блоки, события, управляющие конструкции, физика (порт `src/scene.rs`) |
| `include/project.rh` | сохранение/загрузка проекта в плоский JSON |
| `include/ui.rh` | отрисовка редактора на `pixel_rect` (кадр 320×180) |
| `test/capsule_shooter.rn` | точная копия `main.rn` — Android-хост запускает именно этот путь |
| `tools/gen_catalog.py` | генератор `include/catalog.rh` (`--check` для CI) |
| `tools/lint_rn.py` | статические проверки до запуска компилятора |
| `tests/harness` | интеграционные тесты через C ABI рангана (`cargo test`) |

## Запуск и тесты

Нужен компилятор Ran (ветка `arena/a70b9628-ranlang`):

```sh
git clone --depth 1 --branch arena/a70b9628-ranlang \
  https://github.com/ehekufa/ranlang.git /tmp/ranlang
cargo build --release --manifest-path /tmp/ranlang/Cargo.toml

/tmp/ranlang/target/release/rn check main.rn   # компиляция
/tmp/ranlang/target/release/rn run main.rn     # одиночный запуск с выводом

python3 tools/gen_catalog.py --check           # каталог не устарел
python3 tools/lint_rn.py                       # баланс/аргументы/литералы
cd tests/harness && cargo test -- --test-threads=1
```

CI (`.github/workflows/ci.yml`) делает всё это на каждом push.

## Android APK

Workflow **Actions → Android APK** собирает debug APK через Gradle-проект
ranlang (`:app:assembleDebug` с `-PranEntry=main.rn`) и публикует артефакт
`pocketcat-debug-apk`. Локально то же самое: Android SDK + NDK 27.2.12479018,
Rust-таргеты `aarch64-linux-android`/`x86_64-linux-android`, затем в клоне
ranlang:

```sh
gradle :app:assembleDebug \
  -PranEntry="$PWD/../main.rn" \
  -PranProjectDir="$PWD/.."
```

Особенности хоста: Android не шлёт периодические тики для 2D-сцены, поэтому в
режиме игры есть кнопка **Шаг**; на десктопе (raylib) игра идёт сама.

## Формат проекта

Сохранение — плоский JSON `PocketCat-project.json` (только целые числа под
верхнеуровневыми ключами): в Ran нет парсинга вложенных структур, поэтому
старый вложенный формат Rust-версии не читается. Имя файла, сцены, объекты,
переменные и блоки — числовые слоты; тексты (названия сцен/объектов) идут из
позиционных словарей `include/util.rh`.

## Ограничения (наследие модели хоста Ran)

- подписи кнопок и статусная строка — единственные текстовые каналы;
  холст `pixel_rect` текста не рисует;
- имена создаются из фиксированного словаря (ввода текста в хосте нет);
- не более 6 кнопок на экран (лимит хоста — 12 строк, учитывая переизлучение
  при навигации);
- полного паритета с Pocket-Up пока нет: рисование костюмов, формулы и часть
  блоков не перенесены.
