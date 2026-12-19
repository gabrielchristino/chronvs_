"""Refresh PlatformIO's CMake model when ESP-IDF prunes inactive C3 dependencies."""

from pathlib import Path

Import("env")

project = Path(env.subst("$PROJECT_DIR"))
components = project / "managed_components"
inputs = (project / "src" / "idf_component.yml", project / "dependencies.c3.lock")
cache = Path(env.subst("$BUILD_DIR")) / "CMakeCache.txt"

if cache.is_file():
    missing = any(
        not (components / component / "CMakeLists.txt").is_file()
        for component in ("lvgl__lvgl", "espressif__esp_lcd_gc9a01", "espressif__cmake_utilities")
    )
    stale = any(path.stat().st_mtime > cache.stat().st_mtime for path in inputs if path.is_file())
    if missing or stale:
        cache.unlink()
