# Dronewall

Плагин для дроуна и дума. Windows: VST3, работает в FL Studio 21. macOS: VST3 и Audio Unit. Прототип, версия 0.3.3.

- **Стена**: до четырёх стеков, у каждого свои захват NAM, кабинет (IR), громкость, панорама, расстройка и задержка. Пустой стек повторяет первый.
- **Feedback**: слышит ноту и уводит её в выбранную гармонику. **Howl**: настоящая петля «динамик > вход».
- **Freeze**: бесконечно держит то, что звучит, до или после усилителя.
- **Sub**: октава вниз до усилителей.
- **TONE3000**: вход и выбор звука в браузере, файлы скачиваются в слот.

## Сборка на Windows

Нужны Visual Studio 2022 (C++), CMake 3.22+ и Git. JUCE и остальные библиотеки скачаются сами в нужных версиях.

```
cmake -B build
cmake --build build --config Release
```

Готовый плагин: `build/Dronewall_artefacts/Release/VST3/Dronewall.vst3`. Скопируйте эту папку в `C:\Program Files\Common Files\VST3`.

До сих пор плагин собирался кросс-компилятором MinGW на Linux (`-DCMAKE_TOOLCHAIN_FILE=mingw.cmake`), сборка в Visual Studio ещё не проверена.

## Сборка для macOS

Собирает GitHub: вкладка **Actions**, workflow **macOS**, файл `Dronewall-macOS` внизу страницы запуска. На своём Mac нужны Xcode и CMake, команды те же, что для Windows. Установка описана в `docs/README-macOS.txt`.

## Устройство

| Путь | Что там |
|---|---|
| `Source/Engine` | звук: слежение за нотой, фидбэк, freeze, октава, стена |
| `Source/Processor` | параметры, файлы, сохранение проекта |
| `Source/Tones` | работа с TONE3000 |
| `Source/Editor` | окно |
| `Tests` | офлайн-тесты, мини-хост для готового VST3 и имитация TONE3000 (`-DDW_TESTS=ON`) |
| `Tools` | скрипты сборки и проверки Windows-версии на Linux, рендер примеров |
| `ThirdParty/T3K` | клиент TONE3000 на основе t3k-api, правки в `CHANGES.txt` |

Ключ в `ThirdParty/T3K/T3KConfig.h` публичный (publishable), секретного ключа в коде нет.

## Лицензия

GPLv3, см. `LICENSE`. У библиотек (JUCE, NeuralAmpModelerCore, AudioDSPTools, Eigen, nlohmann/json, t3k-api) и шрифта в `Fonts` свои лицензии. Логотип TONE3000 принадлежит TONE3000. Захваты и IR в репозиторий не входят.
