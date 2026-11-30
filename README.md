# AudioEditor (JUCE / C++)

Lightweight desktop audio editor and real-time VST3 plugin host built with **C++17** and **JUCE 9.0.2**. Designed for fast preparation of standalone audio samples, game sound effects (SFX), and seamless loops without complex multi-step menus.

*[Читать на русском языке](#audioeditor-juce--c-1)*

## Key Features

* **Audio I/O & Transport:** Load WAV, MP3, FLAC, and AIFF files; export to 16-bit PCM WAV; Play, Pause, Stop, **Loop** playback (selection region or full track), volume slider, and click-to-seek navigation.
* **Peak + RMS Waveform Display:** Custom dual-layer waveform renderer (`WaveformComponent`) showing peak amplitude and RMS energy density, timeline ruler, selection duration readout, and beat markers.
* **Express Sample & Loop Preparation:**
  * **Detect BPM & Snap-to-Beat:** Onset detection based on positive energy flux with an adaptive moving-average threshold, median BPM estimation, and magnetic cursor snapping to beats.
  * **Seamless Loop (`SeamlessLoopCommand`):** One-click seamless looping using an 80 ms equal-power ($\sin / \cos$) crossfade that preserves exact musical bar length when trailing audio is available, with automatic rising zero-crossing overlap at file boundaries.
  * **Trim Silence (`TrimSilenceCommand`):** One-click removal of leading and trailing silence below $-45\text{ dB}$ with 5 ms protective edge padding.
* **Non-Destructive Undo History (Command Pattern):** Full `AudioCommand` undo stack covering `Crop`, `Trim Silence`, `Seamless Loop`, `Fade In/Out`, DSP filters, `Vocal Cut`, and `Bake VST3`.
* **Built-In DSP Algorithms (From Scratch):**
  * **Biquad Filters:** 2nd-order Butterworth Low-Pass and High-Pass filters (1 kHz cutoff, $Q = 0.707$).
  * **Schroeder Reverb:** Comb-filter reverberator with a 50 ms circular delay line and Dry/Wet mixing.
  * **Mid/Side Vocal Cut:** Stereo $M/S$ vocal attenuation with a 200 Hz low-pass crossover to preserve center-panned bass and kick frequencies.
* **VST3 Plugin Host (Real-Time + Baking):** Scan and load external 64-bit `.vst3` plugins, open native plugin GUIs (`VST UI`), perform instant A/B comparisons (`Bypass`), and render plugin processing directly into the audio buffer (`Bake VST3`) with automatic bypass to prevent double processing.
* **Layout-Independent Hotkeys & Tooltips:** `Space` (Play/Pause), `Home` (Stop), `Esc` (Clear selection / Stop), `L` (Loop), `B` (VST3 Bypass), `Ctrl+Z` (Undo), `Ctrl+O` (Load), `Ctrl+S` (Save).
* **Thread-Safe Audio Engine:** Synchronization via `std::atomic` flags and `juce::CriticalSection` (`ScopedTryLock` in the real-time audio callback).

## Tech Stack & Build Instructions

* **Language:** C++17
* **Framework:** JUCE 9.0.2 (Projucer; modules: `juce_audio_basics`, `juce_audio_devices`, `juce_audio_formats`, `juce_audio_processors`, `juce_audio_utils`, `juce_gui_basics`)
* **Plugin SDK:** Built-in Steinberg VST 3 SDK (MIT)
* **IDE & Compiler:** Visual Studio 2022 Community (MSVC x64, Windows)
* **Version Control:** Git

### How to Build (Windows x64)
1. Install **JUCE 9.0.2** and **Visual Studio 2022** (with the *Desktop development with C++* workload).
2. Open `AudioEditor.jucer` in **Projucer**.
3. In `Modules → juce_audio_processors`, verify that `JUCE_PLUGINHOST_VST3` is **Enabled** and `JUCE_CUSTOM_VST3_SDK` is **Default (Disabled)**.
4. Save the project (`Ctrl+S`) and click **Save and Open in IDE** to generate and open `Builds/VisualStudio2022/AudioEditor.sln`.
5. In Visual Studio 2022, select the **`x64`** platform (required for loading 64-bit VST3 plugins), then build and run (`F5`).

## License

This project is licensed under the **GNU Affero General Public License v3.0 (AGPL-3.0)** in compliance with the open-source JUCE framework license. See the [LICENSE](LICENSE) file for details.

---

# AudioEditor (JUCE / C++)

Лёгкий настольный аудиоредактор и хост VST3-плагинов реального времени на **C++17** и **JUCE 9.0.2**. Предназначен для быстрой подготовки одиночных аудиосэмплов, игровых звуковых эффектов (SFX) и бесшовных зацикленных фрагментов (лупов).

## Основные возможности

* **Работа с аудиофайлами и транспорт:** загрузка WAV, MP3, FLAC и AIFF; экспорт в 16-битный PCM WAV; управление воспроизведением (Play, Pause, Stop), режим зацикливания **Loop** (по выделению или всему файлу), громкость и перемотка кликом по волне.
* **Двухслойная визуализация волны (Peak + RMS):** кастомный компонент `WaveformComponent`, отображающий пиковую амплитуду и среднеквадратичную плотность сигнала (RMS), шкалу времени, длительность выделения и метки транзиентов.
* **Инструменты экспресс-подготовки сэмплов и лупов:**
  * **Detect BPM и Snap-to-Beat:** поиск транзиентов по положительной производной энергии (Energy Flux) с адаптивным порогом, расчёт медианного темпа (BPM) и магнитная привязка выделения к ударам.
  * **Seamless Loop (`SeamlessLoopCommand`):** создание бесшовного лупа в один клик с равномощностным кроссфейдом ($\sin / \cos$, 80 мс) — сохраняет точную длину такта при наличии хвоста за выделением и использует выравнивание по восходящим переходам через ноль (Zero-Crossing) на краю файла.
  * **Trim Silence (`TrimSilenceCommand`):** автоматическая обрезка тишины в начале и конце файла ниже $-45\text{ дБ}$ с защитным отступом 5 мс.
* **История отмены действий (паттерн «Команда»):** стек `AudioCommand` (`Undo`) для всех деструктивных операций (`Crop`, `Trim Silence`, `Seamless Loop`, `Fade In/Out`, DSP-эффекты, `Vocal Cut`, `Bake VST3`).
* **Встроенные DSP-алгоритмы (реализованы вручную):**
  * **Биквадратные фильтры:** фильтры Баттерворта 2-го порядка (`Low-Pass` и `High-Pass`, срез 1 кГц, $Q = 0.707$).
  * **Ревербератор Шредера:** гребенчатый фильтр (Comb Filter) на кольцевой линии задержки (50 мс) с балансом Dry/Wet.
  * **Mid/Side Vocal Cut:** фазовое подавление центрального вокала с кроссовером ФНЧ 200 Гц для сохранения баса и бочки.
* **Хост плагинов VST3 (онлайн + запекание):** сканирование и загрузка 64-битных `.vst3` плагинов, отображение их нативного интерфейса (`VST UI`), A/B-сравнение (`Bypass`) и фиксация эффекта прямо в дорожку (`Bake VST3`) с автоматическим переходом в Bypass.
* **Горячие клавиши (независимо от раскладки) и подсказки:** `Space` (Play/Pause), `Home` (Stop), `Esc` (снять выделение / Stop), `L` (Loop), `B` (VST3 Bypass), `Ctrl+Z` (Undo), `Ctrl+O` (загрузить), `Ctrl+S` (сохранить WAV).
* **Потокобезопасность:** синхронизация GUI и аудиопотока через `std::atomic` и неблокирующий захват `juce::ScopedTryLock` в `getNextAudioBlock`.

## Стек технологий и сборка

* **Язык:** C++17
* **Фреймворк:** JUCE 9.0.2 (Projucer; модули `juce_audio_basics`, `juce_audio_devices`, `juce_audio_formats`, `juce_audio_processors`, `juce_audio_utils`, `juce_gui_basics`)
* **SDK плагинов:** встроенный Steinberg VST 3 SDK (лицензия MIT)
* **Среда разработки и компилятор:** Visual Studio 2022 Community (MSVC x64, Windows)
* **Контроль версий:** Git

### Инструкция по сборке (Windows x64)
1. Установите **JUCE 9.0.2** и **Visual Studio 2022** (с компонентом *Разработка классических приложений на C++*).
2. Откройте файл `AudioEditor.jucer` в программе **Projucer**.
3. В разделе `Modules → juce_audio_processors` убедитесь, что `JUCE_PLUGINHOST_VST3` установлен в **Enabled**, а `JUCE_CUSTOM_VST3_SDK` — в **Default (Disabled)**.
4. Сохраните проект (`Ctrl+S`) и нажмите **Save and Open in IDE**, чтобы сгенерировать и открыть решение `Builds/VisualStudio2022/AudioEditor.sln`.
5. В Visual Studio 2022 выберите платформу **`x64`** (обязательно для загрузки 64-битных VST3-плагинов), соберите и запустите проект (`F5`).

## Лицензия

Проект распространяется под открытой лицензией **GNU Affero General Public License v3.0 (AGPL-3.0)** в соответствии с условиями использования открытой версии JUCE. Подробности приведены в файле [LICENSE](LICENSE).
