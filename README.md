# AudioEditor (JUCE / C++)

Desktop audio editor and real-time VST3 plugin host built with **C++17** and the **JUCE** framework. Developed as a university coursework project demonstrating digital signal processing (DSP), multithreaded audio playback, and object-oriented design patterns.

*[Читать на русском языке](#audioeditor-juce--c-1)*

## Key Features

* **Audio I/O & Transport:** Load WAV, MP3, FLAC, and AIFF files; export edited audio to 16-bit WAV; Play, Pause, Stop, master volume control, and interactive timeline scrubbing.
* **Peak + RMS Waveform Display:** Custom dual-layer waveform renderer (`WaveformComponent`) displaying both peak amplitude and RMS energy density, time ruler, selection duration readout, and visual beat markers.
* **Non-Destructive Editing (Command Pattern):** Full Undo history stack (`AudioCommand`) supporting region cropping (`CropCommand`) and linear Fade In / Fade Out (`FadeCommand`) applied either to a selection or the entire track.
* **Custom DSP Algorithms (Implemented from Scratch):**
  * **Biquad Filters:** 2nd-order Butterworth Low-Pass and High-Pass filters (1 kHz cutoff, $Q = 0.707$).
  * **Schroeder Reverb:** Comb-filter reverberator with a 50 ms circular delay line and wet/dry mixing.
  * **Mid/Side Vocal Remover:** Stereo channel subtraction ($M/S$) combined with a 200 Hz low-pass crossover filter to remove center-panned vocals while preserving bass frequencies.
  * **Transient & BPM Detector:** Onset detection based on positive energy flux with an adaptive moving-average threshold, median BPM estimation, and magnetic **Snap-to-Beat** cursor selection.
* **VST3 Plugin Hosting & Baking:** Scan and load external 64-bit `.vst3` plugins for real-time audio processing, view native plugin GUIs, or destructively render ("bake") the plugin effect directly into the audio buffer (`BakeVstCommand`).
* **Thread-Safe Architecture:** Lock-free atomic playback state (`std::atomic`) paired with `juce::CriticalSection` (`ScopedTryLock` on the audio thread) to prevent UI/audio race conditions.

## Tech Stack & Build Instructions

* **Language:** C++17
* **Framework:** JUCE (modules: `juce_audio_basics`, `juce_audio_devices`, `juce_audio_formats`, `juce_audio_processors`, `juce_audio_utils`, `juce_gui_basics`)
* **Open-Source Toolchain:** Projucer, GCC / MinGW-w64 (`Linux Makefile`), Visual Studio Code

### How to Build
1. Open `AudioEditor.jucer` in **Projucer**.
2. Ensure `JUCE_PLUGINHOST_VST3` is enabled in the `juce_audio_processors` module settings.
3. Save the project (`Ctrl+S`) to generate the build files in `Builds/`.
4. Compile using **GCC** (`make CONFIG=Release` inside `Builds/LinuxMakefile`) or your preferred C++17 compiler toolchain.

## License

This project is licensed under the **GNU Affero General Public License v3.0 (AGPL-3.0)** in compliance with the open-source JUCE framework license. See the [LICENSE](LICENSE) file for details.

---

# AudioEditor (JUCE / C++)

Десктопный аудиоредактор и хост VST3-плагинов реального времени, написанный на **C++17** с использованием фреймворка **JUCE**. Проект выполнен в рамках курсовой работы и демонстрирует алгоритмы цифровой обработки сигналов (DSP), многопоточную работу со звуком и применение паттернов проектирования.

## Основные возможности

* **Работа с аудиофайлами и транспорт:** загрузка форматов WAV, MP3, FLAC и AIFF; экспорт результата в 16-битный WAV; управление воспроизведением (Play, Pause, Stop), громкостью и навигация по таймлайну.
* **Двухслойная визуализация волны (Peak + RMS):** кастомный компонент `WaveformComponent`, отображающий одновременно пиковую амплитуду и среднеквадратичную плотность сигнала (RMS), шкалу времени, длительность выделения и метки транзиентов.
* **История изменений (паттерн «Команда»):** стек отмены действий (`AudioCommand`) с поддержкой обрезки фрагментов (`CropCommand`) и плавного нарастания/затухания громкости (`FadeCommand`) для выделенной области или всего трека.
* **Собственные DSP-алгоритмы (без готовых DSP-обёрток):**
  * **Биквадратные фильтры:** фильтры Баттерворта 2-го порядка (Low-Pass и High-Pass, частота среза 1 кГц, добротность $Q = 0.707$).
  * **Ревербератор Шредера:** гребенчатый фильтр (Comb Filter) на базе кольцевого буфера задержки (50 мс) с регулировкой баланса Dry/Wet.
  * **Mid/Side Vocal Cut:** удаление центрального вокала методом вычитания каналов ($M/S$) с кроссовером ФНЧ на 200 Гц для сохранения низких частот и бас-партии.
  * **Детектор транзиентов и BPM:** поиск атак по положительной производной энергии сигнала (Energy Flux) с адаптивным порогом, расчёт медианного темпа (BPM) и магнитная привязка выделения к долям (**Snap-to-Beat**).
* **Хостинг и «запекание» VST3-плагинов:** загрузка сторонних 64-битных `.vst3` плагинов для обработки звука в реальном времени, отображение их графического интерфейса, а также рендеринг обработки плагина прямо в аудиобуфер (`BakeVstCommand`).
* **Потокобезопасность:** синхронизация GUI-потока и аудиопотока с помощью `std::atomic` и `juce::CriticalSection` (`ScopedTryLock` в `getNextAudioBlock`).

## Стек технологий и сборка

* **Язык:** C++17
* **Фреймворк:** JUCE
* **Инструменты с открытым исходным кодом:** Projucer, компилятор GCC / MinGW-w64 (`Linux Makefile`), редактор кода Visual Studio Code

### Инструкция по сборке
1. Откройте файл `AudioEditor.jucer` в программе **Projucer**.
2. Убедитесь, что флаг `JUCE_PLUGINHOST_VST3` включён в настройках модуля `juce_audio_processors`.
3. Сохраните проект (`Ctrl+S`) для генерации сборочных файлов в папке `Builds/`.
4. Соберите проект с помощью **GCC** (команда `make CONFIG=Release` в директории `Builds/LinuxMakefile`) или любого совместимого компилятора C++17.

## Лицензия

Проект распространяется под открытой лицензией **GNU Affero General Public License v3.0 (AGPL-3.0)** в соответствии с условиями использования бесплатной версии JUCE. Подробности приведены в файле [LICENSE](LICENSE).
```[cite: 12]