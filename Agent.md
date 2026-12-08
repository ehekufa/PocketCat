# Статус

Проект на **Ran 1.0.1** (singularity AOT, без VM и без UI-встроенностей
рангана): ядро — `main.rn` + `include/*.rh`, интерфейс — **один общий
C/raylib-слой** `tools/ui_host.c` (+ `tools/bridge.c`), который одинаково
выглядит на ПК и Android. Десктоп собирает CI (raylib, xvfb-смоук), Android —
`.github/workflows/android.yml` → APK (NativeActivity, arm64+x86_64) и
GitHub Release по тегу `apk-v*`. Каталог блоков генерируется в `catalog.rh`
и `catalog.h` из `ui/block-catalog.json`.

Требование «сделай yml для билда в .apk» выполняется: `android.yml`.

---

Пиши на c,c++,rust.
Используй java (и другие языки с gc) только для малейших случаев.
Интерфейс с помощью rust библиотеки.
Интерфейс как java и как pocket code.
без gc и vm.
сделай yml для билда в .apk.
