
#pragma once
#include <JuceHeader.h>

// --- НАШ КЛАСС ДЛЯ ОТРИСОВКИ ВОЛНЫ ---
class WaveformComponent : public juce::Component
{
public:
    std::function<void(float)> onPositionChanged;

    void setBuffer(const juce::AudioBuffer<float>* bufferToDraw)
    {
        audioBuffer = bufferToDraw;
        clearSelection();
        repaint();
    }

    void setPlayheadPosition(float newPosition)
    {
        playheadPosition = newPosition;
        repaint();
    }

    float getSelectionStart() const { return std::min(selectionStart, selectionEnd); }
    float getSelectionEnd() const { return std::max(selectionStart, selectionEnd); }
    void clearSelection() { selectionStart = 0.0f; selectionEnd = 0.0f; isDragging = false; repaint(); }

    // --- ИЗМЕНЕННАЯ ЛОГИКА МЫШИ ---
    void mouseDown(const juce::MouseEvent& e) override
    {
        // При нажатии просто запоминаем координаты, но НЕ двигаем красную линию
        mouseClickStart = juce::jlimit(0.0f, 1.0f, (float)e.x / (float)getWidth());
        isDragging = false;
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        // Если мышь сдвинулась более чем на 3 пикселя — это перетаскивание (выделение)
        if (e.getDistanceFromDragStart() > 3)
        {
            isDragging = true;
            selectionStart = mouseClickStart;
            selectionEnd = juce::jlimit(0.0f, 1.0f, (float)e.x / (float)getWidth());
            repaint();
        }
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        // Если пользователь отпустил мышь и это НЕ было перетаскиванием (то есть был просто клик)
        if (!isDragging)
        {
            clearSelection(); // Убираем синее выделение
            if (onPositionChanged)
                onPositionChanged(mouseClickStart); // Двигаем красную линию
        }
        repaint();
    }
    // -----------------------------

    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colours::darkgrey.darker());

        if (audioBuffer == nullptr || audioBuffer->getNumSamples() == 0)
            return;

        // 1. Рисуем синее выделение
        if (selectionStart != selectionEnd)
        {
            float minPos = getSelectionStart();
            float maxPos = getSelectionEnd();
            g.setColour(juce::Colours::steelblue.withAlpha(0.5f));
            g.fillRect(getWidth() * minPos, 0.0f, getWidth() * (maxPos - minPos), (float)getHeight());
        }

        // 2. Рисуем зеленую волну
        g.setColour(juce::Colours::mediumspringgreen);
        auto* readPtr = audioBuffer->getReadPointer(0);
        int numSamples = audioBuffer->getNumSamples();
        int width = getWidth();
        float halfHeight = getHeight() / 2.0f;

        int samplesPerPixel = numSamples / width;
        if (samplesPerPixel < 1) samplesPerPixel = 1;

        for (int x = 0; x < width; ++x)
        {
            int startIndex = x * samplesPerPixel;
            int endIndex = juce::jmin(startIndex + samplesPerPixel, numSamples);
            float minVal = 0.0f;
            float maxVal = 0.0f;

            for (int i = startIndex; i < endIndex; ++i)
            {
                float sample = readPtr[i];
                if (sample < minVal) minVal = sample;
                if (sample > maxVal) maxVal = sample;
            }

            float y1 = halfHeight - (maxVal * halfHeight);
            float y2 = halfHeight - (minVal * halfHeight);
            g.drawLine((float)x, y1, (float)x, y2, 1.0f);
        }

        // 3. Рисуем КРАСНУЮ линию поверх всего остального
        if (playheadPosition >= 0.0f && playheadPosition <= 1.0f)
        {
            g.setColour(juce::Colours::red);
            float playheadX = getWidth() * playheadPosition;
            g.drawLine(playheadX, 0.0f, playheadX, (float)getHeight(), 2.0f);
        }
    }

private:
    const juce::AudioBuffer<float>* audioBuffer = nullptr;
    float playheadPosition = 0.0f;
    float selectionStart = 0.0f;
    float selectionEnd = 0.0f;

    // Новые переменные для трекинга мыши
    float mouseClickStart = 0.0f;
    bool isDragging = false;
};

// --- ПАТТЕРН КОМАНДА (Undo/Redo) ---
// Базовый интерфейс для любого эффекта или действия
class AudioCommand
{
public:
    virtual ~AudioCommand() = default;
    virtual void execute(juce::AudioBuffer<float>& bufferToEdit) = 0;
    virtual void undo(juce::AudioBuffer<float>& bufferToEdit) = 0;
};

// Конкретная команда обрезки массива
class CropCommand : public AudioCommand
{
public:
    CropCommand(int start, int keep) : startSample(start), numSamplesToKeep(keep) {}

    void execute(juce::AudioBuffer<float>& bufferToEdit) override
    {
        // 1. Делаем бэкап текущего массива ПЕРЕД изменением
        previousBuffer.makeCopyOf(bufferToEdit);

        // 2. Выполняем математическую обрезку
        int numChannels = bufferToEdit.getNumChannels();
        juce::AudioBuffer<float> tempBuffer(numChannels, numSamplesToKeep);

        for (int channel = 0; channel < numChannels; ++channel)
        {
            const float* inData = bufferToEdit.getReadPointer(channel);
            float* outData = tempBuffer.getWritePointer(channel);
            for (int i = 0; i < numSamplesToKeep; ++i)
            {
                outData[i] = inData[startSample + i];
            }
        }

        // 3. Заменяем оригинальный массив на обрезанный
        bufferToEdit.makeCopyOf(tempBuffer);
    }

    void undo(juce::AudioBuffer<float>& bufferToEdit) override
    {
        // При отмене просто возвращаем сохраненную старую копию массива
        bufferToEdit.makeCopyOf(previousBuffer);
    }

private:
    int startSample;
    int numSamplesToKeep;
    juce::AudioBuffer<float> previousBuffer; // Хранит состояние массива до обрезки
};

// Конкретная команда применения Fade In / Fade Out
class FadeCommand : public AudioCommand
{
public:
    FadeCommand(int start, int num, bool in)
        : startSample(start), numSamplesToProcess(num), isFadeIn(in) {
    }

    void execute(juce::AudioBuffer<float>& bufferToEdit) override
    {
        // 1. Делаем бэкап массива для системы Undo
        previousBuffer.makeCopyOf(bufferToEdit);

        if (numSamplesToProcess <= 1) return;

        // 2. МАТЕМАТИЧЕСКАЯ ОБРАБОТКА МАССИВА
        int numChannels = bufferToEdit.getNumChannels();
        for (int channel = 0; channel < numChannels; ++channel)
        {
            // Получаем сырой указатель на массив (для изменения на месте)
            float* data = bufferToEdit.getWritePointer(channel);

            for (int i = 0; i < numSamplesToProcess; ++i)
            {
                // Вычисляем коэффициент от 0.0 до 1.0
                float multiplier = (float)i / (float)(numSamplesToProcess - 1);

                // Если это Fade Out, инвертируем коэффициент
                if (!isFadeIn)
                    multiplier = 1.0f - multiplier;

                // Умножаем сэмпл на коэффициент
                data[startSample + i] *= multiplier;
            }
        }
    }

    void undo(juce::AudioBuffer<float>& bufferToEdit) override
    {
        // Возвращаем бэкап
        bufferToEdit.makeCopyOf(previousBuffer);
    }

private:
    int startSample;
    int numSamplesToProcess;
    bool isFadeIn;
    juce::AudioBuffer<float> previousBuffer;
};

// Конкретная команда применения эквалайзера (Биквадратный фильтр)
class FilterCommand : public AudioCommand
{
public:
    FilterCommand(bool isLowPass, float cutoffFreq, double sampleRate)
        : lowPass(isLowPass), cutoff(cutoffFreq), sr(sampleRate) {
    }

    void execute(juce::AudioBuffer<float>& bufferToEdit) override
    {
        previousBuffer.makeCopyOf(bufferToEdit); // Бэкап для Undo

        // 1. МАТЕМАТИКА: Расчет коэффициентов фильтра Баттерворта
        float w0 = juce::MathConstants<float>::twoPi * cutoff / (float)sr;
        float cosW0 = std::cos(w0);
        float sinW0 = std::sin(w0);
        float alpha = sinW0 / (2.0f * 0.707f); // Q = 0.707

        float b0, b1, b2, a0, a1, a2;
        if (lowPass) {
            b0 = (1.0f - cosW0) / 2.0f;
            b1 = 1.0f - cosW0;
            b2 = (1.0f - cosW0) / 2.0f;
            a0 = 1.0f + alpha;
            a1 = -2.0f * cosW0;
            a2 = 1.0f - alpha;
        }
        else {
            b0 = (1.0f + cosW0) / 2.0f;
            b1 = -(1.0f + cosW0);
            b2 = (1.0f + cosW0) / 2.0f;
            a0 = 1.0f + alpha;
            a1 = -2.0f * cosW0;
            a2 = 1.0f - alpha;
        }

        // Нормализуем коэффициенты
        b0 /= a0; b1 /= a0; b2 /= a0; a1 /= a0; a2 /= a0;

        // 2. ПРИМЕНЕНИЕ РАЗНОСТНОГО УРАВНЕНИЯ К МАССИВУ
        int numChannels = bufferToEdit.getNumChannels();
        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* data = bufferToEdit.getWritePointer(ch);

            // История предыдущих сэмплов для каждого канала
            float x1 = 0.0f, x2 = 0.0f, y1 = 0.0f, y2 = 0.0f;

            for (int i = 0; i < bufferToEdit.getNumSamples(); ++i)
            {
                float x0 = data[i]; // Текущий сэмпл

                // Главная формула цифрового фильтра
                float y0 = b0 * x0 + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;

                // Сдвигаем историю
                x2 = x1; x1 = x0;
                y2 = y1; y1 = y0;

                data[i] = y0; // Перезаписываем массив
            }
        }
    }

    void undo(juce::AudioBuffer<float>& bufferToEdit) override {
        bufferToEdit.makeCopyOf(previousBuffer);
    }

private:
    bool lowPass;
    float cutoff;
    double sr;
    juce::AudioBuffer<float> previousBuffer;
};

// --- Команда Реверберации (Гребенчатый фильтр Шредера с нуля) ---
class ReverbCommand : public AudioCommand
{
public:
    ReverbCommand(double sampleRate) : sr(sampleRate) {}

    void execute(juce::AudioBuffer<float>& bufferToEdit) override
    {
        previousBuffer.makeCopyOf(bufferToEdit);

        // Настройки алгоритма (задержка 50мс и затухание)
        int delaySamples = (int)(sr * 0.05);
        float feedback = 0.6f;
        float mix = 0.4f;

        int numChannels = bufferToEdit.getNumChannels();
        int numSamples = bufferToEdit.getNumSamples();

        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* data = bufferToEdit.getWritePointer(ch);

            // Массив для хранения истории (линия задержки)
            std::vector<float> delayLine(delaySamples, 0.0f);
            int delayIndex = 0;

            for (int i = 0; i < numSamples; ++i)
            {
                float inSample = data[i];
                float delayedSample = delayLine[delayIndex];

                // Математика гребенчатого фильтра (Comb Filter)
                float outSample = inSample + (delayedSample * feedback);

                // Записываем звук обратно в кольцевой буфер задержки
                delayLine[delayIndex] = outSample;

                delayIndex++;
                if (delayIndex >= delaySamples) delayIndex = 0; // Зацикливаем

                // Смешиваем чистый сигнал (Dry) и обработанный (Wet)
                data[i] = (inSample * (1.0f - mix)) + (outSample * mix);
            }
        }
    }

    void undo(juce::AudioBuffer<float>& bufferToEdit) override {
        bufferToEdit.makeCopyOf(previousBuffer);
    }
private:
    double sr;
    juce::AudioBuffer<float> previousBuffer;
};

// --- Окно для отображения интерфейса FabFilter (VST3) ---
// --- Окно для отображения интерфейса VST3 ---
class PluginWindow : public juce::DocumentWindow
{
public:
    PluginWindow(juce::AudioProcessor* plugin)
        : DocumentWindow(plugin->getName(), juce::Colours::darkgrey, juce::DocumentWindow::closeButton)
    {
        // 1. Критически важно для Windows: говорим ОС нарисовать стандартную рамку с крестиком
        setUsingNativeTitleBar(true);

        if (plugin != nullptr && plugin->hasEditor())
        {
            if (auto* editor = plugin->createEditorIfNeeded())
            {
                // 2. На всякий случай задаем базовый размер, если плагин возвращает 0
                int w = editor->getWidth() == 0 ? 800 : editor->getWidth();
                int h = editor->getHeight() == 0 ? 600 : editor->getHeight();
                setSize(w, h);

                // Передаем интерфейс в наше окно
                setContentOwned(editor, true);
                setResizable(editor->isResizable(), false);
            }
        }
        else
        {
            setSize(400, 300); // Резервный размер
        }

        setTopLeftPosition(100, 100);
        setVisible(true);

        // 3. Принудительно выносим окно плагина поверх вашего аудиоредактора!
        toFront(true);
    }

    void closeButtonPressed() override {
        delete this;
    }
};

// --- ГЛАВНЫЙ КЛАСС ПРИЛОЖЕНИЯ ---
class MainComponent : public juce::AudioAppComponent, public juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;

    void prepareToPlay(int samplesPerBlockExpected, double sampleRate) override;
    void getNextAudioBlock(const juce::AudioSourceChannelInfo& bufferToFill) override;
    void releaseResources() override;
    void timerCallback() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:

    juce::TextButton openButton;
    juce::TextButton saveButton;
    juce::TextButton playButton;
    juce::TextButton pauseButton;
    juce::TextButton stopButton;
    juce::TextButton cropButton;
    juce::TextButton undoButton;

    juce::TextButton fadeInButton;
    juce::TextButton fadeOutButton;

    juce::TextButton lowPassButton;
    juce::TextButton highPassButton;

    juce::Slider volumeSlider;
    juce::Label volumeLabel;

    juce::TextButton reverbButton;
    juce::TextButton loadVstButton;

    // --- Переменные для работы с VST3 ---
    juce::AudioPluginFormatManager pluginFormatManager;
    std::unique_ptr<juce::AudioPluginInstance> vstPlugin;
    juce::Component::SafePointer<PluginWindow> pluginWindow;

    std::unique_ptr<juce::FileChooser> chooser;
    juce::AudioFormatManager formatManager;
    juce::AudioBuffer<float> fileBuffer;

    double fileSampleRate = 44100.0; // Запоминаем частоту дискретизации файла

    std::atomic<int> readPosition{ 0 };
    bool isPlaying = false;
    std::atomic<float> currentVolume{ 1.0f };

    WaveformComponent waveformDisplay;

    // Стек для хранения истории выполненных команд
    std::vector<std::unique_ptr<AudioCommand>> undoStack;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};
