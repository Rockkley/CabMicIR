# Задача: залить новую версию CabMicIR в GitHub

Репозиторий: https://github.com/Rockkley/CabMicIR

1. Создай ветку `audit/fixes-and-features` от коммита `d43a41e7b7dbc925fcad1620f3e85790407531e4`
   (это вершина `fix/state-restore-lock-free-audio`). Другие ветки не трогай.
2. Залей файлы из папки `files/` этого архива по тем же путям, **байт в байт**.
   Не перепечатывай, не форматируй, не сокращай и не «улучшай» код, не меняй концы строк (LF).
   Папка `.github` скрытая, она тоже нужна.
3. Удали файлы из списка ниже.
4. Желательно сделать это одним коммитом. Сообщение:
   `Audit fixes and new features (processor-owned IRs, prepared-voice engine, UI)`
5. **Проверка обязательна.** SHA дерева (tree) последнего коммита должен быть ровно
   `951bbe018dfa8a885e72ae2671e8ffbef6b2254e`
   Если не совпадает, сравни SHA каждого файла (blob) с таблицей и перезалей отличающиеся.
   Если залить байт в байт не получается, остановись и скажи об этом.
6. Открой Actions, дождись запуска **последнего** коммита, задача `Windows x64`.
   Если она упала, ничего не исправляй, а пришли лог ошибки.
   Если прошла, дай ссылку на запуск с артефактом `CabMicIR-Spatial-windows-2022`.

## Файлы (29)

| Действие | Путь | SHA файла (git blob) |
|---|---|---|
| заменить | `.github/workflows/build.yml` | `3e39b515ed1ac026630a623a5f52d87267b34cf8` |
| заменить | `CMakeLists.txt` | `da99c0a892a4add62b7ca9ab396de7e3d60ce12b` |
| заменить | `README.md` | `f3305cef1debf96d46bf306911191c7f43b2aaec` |
| новый | `Source/Analysis/AnalysisWorker.h` | `5472b337503ddcca2742db99310edfd16ce23478` |
| новый | `Source/Analysis/Response.h` | `dc45036c7f435d5db1c7cf73d91ad167b53cd19c` |
| новый | `Source/BlendModel.h` | `05858c0f6688e2493535e7febbd6a640a90c632a` |
| заменить | `Source/ConvolutionEngine.cpp` | `573350fe3c19ae4d78cf7f659e58bdecddb57f2a` |
| заменить | `Source/ConvolutionEngine.h` | `a2b21c94bebc452056f43a3e4b739160ee93caa4` |
| заменить | `Source/FractionalDelay.h` | `b5d12962dc98642ba653f2c485e166a541aa9f11` |
| заменить | `Source/GUI/CabinetView.cpp` | `df5c27cc0b066788d4da591a7a37e77a63c91dcb` |
| новый | `Source/GUI/LookAndFeel.h` | `f0aabfec9ce7b9107209e83319ffae9d87f29b0c` |
| новый | `Source/GUI/PhasePanel.cpp` | `30ea35fdd8cd7680cc65b0d209993af6cb650386` |
| новый | `Source/GUI/PhasePanel.h` | `2e9d66ac461baf0ad38d22761db524ad0858f956` |
| новый | `Source/GUI/ResponseGraph.h` | `d9de6f6fe1334fd8e6cae3f8273711f24543f445` |
| новый | `Source/GUI/SlotRow.cpp` | `692d2aef6c74c0818e4c89ddf8e3731f51e47adb` |
| новый | `Source/GUI/SlotRow.h` | `e70dd5b90e26912a4b65368f09cf0166a4c915b2` |
| новый | `Source/IrData.cpp` | `19c1a695ca91a35c9342951fb2b97f930d2b3789` |
| новый | `Source/IrData.h` | `2ca4c753d9a2b111f0c86a98036d7b37e11d0270` |
| новый | `Source/Parameters.cpp` | `2e5a57836475fb57eda51566c5a474b0b64577f6` |
| новый | `Source/Parameters.h` | `e44e884ee459fdd6b636ed6438c6350730882a06` |
| заменить | `Source/PhaseAlignmentAnalyzer.cpp` | `40e68706d65e3fc5da4ccca22f99feb05513524e` |
| заменить | `Source/PhaseAlignmentAnalyzer.h` | `13c907318652782042f50a9fad5bf8a7602b499c` |
| заменить | `Source/PluginEditor.cpp` | `b6dac4b7db86324d200baaba54ce730edd06d40f` |
| заменить | `Source/PluginEditor.h` | `8df9dc78111bc202afb0509befa7ee9d51c52468` |
| заменить | `Source/PluginProcessor.cpp` | `20098be14ba1302b05533769a1255eeab33f3c83` |
| заменить | `Source/PluginProcessor.h` | `1716de91547d398cb67f91a9c1e9bb3b37b9d230` |
| новый | `Source/SlotFilter.h` | `d4dd748fbe15b598e77e12ebf241d22ad47beccc` |
| заменить | `Tests/PhaseAlignmentTests.cpp` | `0f9461cc2a48616ed1bc957edd193e2e114f16c3` |
| заменить | `Tests/ProcessorSmokeTests.cpp` | `a2e75480fcffb47d23b0de512e60b8a483447a89` |

## Удалить (5)

- `Source/IRLibrary.cpp`
- `Source/IRLibrary.h`
- `Source/PositionInterpolator.cpp`
- `Source/PositionInterpolator.h`
- `Tests/PositioningTests.cpp`
