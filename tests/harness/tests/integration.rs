//! Click-sequence integration tests against the Ran C ABI.
//!
//! Each test starts from a fresh interpreter session (`event = NULL` clears
//! persisted state) and drives PocketCat the way a host would: by feeding
//! button ids into `ran_run_source_with_event`.

use std::ffi::{CStr, CString};
use std::os::raw::c_char;

fn load_source() -> String {
    let path = CString::new("../../main.rn").expect("path");
    unsafe {
        let ptr = ran::ran_load_project_source(path.as_ptr());
        assert!(!ptr.is_null(), "ran_load_project_source returned null");
        let text = CStr::from_ptr(ptr).to_string_lossy().into_owned();
        ran::ran_free_string(ptr);
        text
    }
}

fn run(src: &str, event: Option<&str>) -> String {
    let csrc = CString::new(src).expect("source");
    unsafe {
        let ptr = match event {
            Some(ev) => {
                let cev = CString::new(ev).expect("event");
                ran::ran_run_source_with_event(csrc.as_ptr(), cev.as_ptr())
            }
            None => ran::ran_run_source(csrc.as_ptr()),
        };
        assert!(!ptr.is_null(), "run returned null");
        let text = CStr::from_ptr(ptr).to_string_lossy().into_owned();
        ran::ran_free_string(ptr);
        text
    }
}

fn fresh() -> String {
    let out = run(&load_source(), None);
    assert!(!out.contains("Ошибка:"), "startup failed: {out}");
    out
}

fn click(src: &str, id: &str) -> String {
    let out = run(src, Some(id));
    assert!(!out.contains("Ошибка:"), "click {id} failed: {out}");
    out
}

#[test]
fn startup_shows_catalog_and_demo_scene() {
    let out = fresh();
    assert!(out.contains("Сцен: 3"), "{out}");
    assert!(out.contains("Каталог: 243"), "{out}");
    assert!(out.contains("категориях"), "{out}");
    // scene 0 start script runs at init and says its line
    assert!(out.contains("Нажми Играть!"), "{out}");
    assert!(out.contains("Сцена 1: Меню · объектов 1"), "{out}");
}

#[test]
fn open_scene_and_navigate_pages() {
    let src = load_source();
    let _ = run(&src, None);
    let out = run(&src, Some("p0s1"));
    assert!(!out.contains("Ошибка:"), "{out}");
    assert!(out.contains("Сцена: Режимы"), "{out}");
    let out = run(&src, Some("p1blocks"));
    assert!(out.contains("Категории 1/5"), "{out}");
    let out = run(&src, Some("p3next"));
    assert!(out.contains("Категории 2/5"), "{out}");
    let out = run(&src, Some("p3cat3"));
    assert!(out.contains("Категория: Движение и физика"), "{out}");
    assert!(out.contains("Аргументы: 10 , 20"), "{out}");
}

#[test]
fn add_block_appears_in_script_listing() {
    let src = load_source();
    let _ = run(&src, None);
    let _ = run(&src, Some("p0s0"));
    let _ = run(&src, Some("p1blocks"));
    let _ = run(&src, Some("p3cat3"));
    let out = run(&src, Some("p4b49"));
    assert!(out.contains("Блок добавлен"), "{out}");
    assert!(out.contains("Сценарий"), "{out}");
    // the editor listing must show the new motion block plus the demo Say
    assert!(out.contains("Скажи"), "{out}");
}

#[test]
fn save_and_load_roundtrip() {
    let src = load_source();
    let _ = run(&src, None);
    let _ = run(&src, Some("p0more"));
    let out = run(&src, Some("p0save"));
    assert!(out.contains("Проект сохранён"), "{out}");
    let out = run(&src, Some("p0load"));
    assert!(out.contains("Проект загружен"), "{out}");
    // loaded demo keeps its three scenes
    assert!(out.contains("Сцен: 3") || out.contains("Файл проекта"), "{out}");
}

#[test]
fn play_tick_reset_stop() {
    let src = load_source();
    let _ = run(&src, None);
    let _ = run(&src, Some("p0s0"));
    let out = run(&src, Some("p1play"));
    assert!(out.contains("Игра · Меню · идёт"), "{out}");
    let out = run(&src, Some("__ran_tick"));
    assert!(out.contains("идёт"), "{out}");
    let out = run(&src, Some("p6step"));
    assert!(out.contains("Игра · Меню"), "{out}");
    let out = run(&src, Some("p6reset"));
    assert!(out.contains("Сцена сброшена"), "{out}");
    let out = run(&src, Some("p6stop"));
    assert!(out.contains("Игра остановлена"), "{out}");
    assert!(out.contains("Сценарий"), "{out}");
}

#[test]
fn add_scene_and_object() {
    let src = load_source();
    let _ = run(&src, None);
    let out = run(&src, Some("p0add"));
    assert!(out.contains("Сцена создана"), "{out}");
    assert!(out.contains("Сцен: 4"), "{out}");
    let _ = run(&src, Some("p0s0"));
    let out = run(&src, Some("p1objs"));
    assert!(out.contains("Объекты сцены"), "{out}");
    let out = run(&src, Some("p2add"));
    assert!(out.contains("Объект создан"), "{out}");
    assert!(out.contains("Игрок"), "{out}");
    let out = run(&src, Some("p2cost"));
    assert!(out.contains("костюм 1"), "{out}");
}

#[test]
fn variables_page_editing() {
    let src = load_source();
    let _ = run(&src, None);
    let _ = run(&src, Some("p0s1"));
    let out = run(&src, Some("p1vars"));
    assert!(out.contains("Переменные сцены Режимы"), "{out}");
    // scene 1 start script created Очки at init
    assert!(out.contains("Очки = 0"), "{out}");
    let out = run(&src, Some("p5more"));
    assert!(out.contains("Переменные сцены Режимы"), "{out}");
    let out = run(&src, Some("p5vp"));
    assert!(out.contains("Аргументы заданы"), "{out}");
}

#[test]
fn android_shim_is_identical_to_main() {
    let main = std::fs::read_to_string("../../main.rn").expect("main.rn");
    let shim = std::fs::read_to_string("../../test/capsule_shooter.rn").expect("shim");
    assert_eq!(main, shim, "test/capsule_shooter.rn must mirror main.rn");
}
