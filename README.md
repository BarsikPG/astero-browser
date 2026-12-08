# ASTERO Browser (Native C++ Chromium 159 Fork)

**«ASTERO — твои данные так же недосягаемы, как звёзды»**

Настоящий нативный C++ форк **Chromium 159** для Windows x64 — без сторонних расширений для стартовой страницы, без «Настроить Chromium», без всплывающих окон «Вернуться к Google?» и без телеметрии Google.

## Что вшито напрямую в C++ ядро ASTERO
- **100% нативный брендинг ASTERO:** протокол `astero://`, название окна и приложения **ASTERO**, собственные монохромные векторные и растровые иконки, уникальные Windows GUID / ProgID (`AsteroHTM`, `AsteroPDF`), собственный установщик `astero_*_x64-installer.exe` (автоматическая регистрация в меню «Пуск», поиске Windows и «Приложениях по умолчанию»).
- **Нативная стартовая страница (`astero://newtab`):** скомпилирована прямо внутрь WebUI Chromium — космический фон (0 мс, работает офлайн), крупные жирные часы в стиле Safari, чистая строка поиска и быстрые плитки, 0 расширений.
- **Плавная история (`astero://history`, `Ctrl + H`):** скруглённые карточки и плавные переходы в стиле Safari/Brave.
- **Приватность и блокировка рекламы из коробки:** встроенный компонент **uBlock Origin**, защита от фингерпринтинга (Canvas/Audio Noise), вырезанная телеметрия Google.
- **Гиперсон ОЗУ:** агрессивное усыпление фоновых вкладок и ленивое восстановление сессии встроены в C++.
- **Полная совместимость с вебом:** нативный вход в Google и YouTube, H.264/HEVC/AAC кодеки и Widevine DRM.

## Облачная сборка (бесплатно в GitHub Actions, 0 ГБ на ПК)
1. Запушь этот репозиторий в публичный репозиторий на GitHub.
2. Дождись зелёного чека **Validate ASTERO C++ patch series** (~30 секунд).
3. Открой вкладку **Actions → Build ASTERO Browser (Windows x64) → Run workflow**.
4. GitHub Actions автоматически скачает исходники Chromium 159, наложит патчи ASTERO, скомпилирует браузер в несколько этапов и опубликует готовые `astero_*_x64-installer.exe` и `astero_*_x64-windows.zip` в разделе **Releases** и **Artifacts**.

## Лицензия и благодарности
Распространяется под лицензией **GPL-3.0** (см. [LICENSE](LICENSE)).
Сборочная инфраструктура и базовые патчи приватности основаны на проектах с открытым исходным кодом: [Chromium](https://chromium.googlesource.com/chromium/src), [ungoogled-chromium](https://github.com/ungoogled-software/ungoogled-chromium), [Helium](https://github.com/imputnet/helium-windows) и [uBlock Origin](https://github.com/gorhill/uBlock).
