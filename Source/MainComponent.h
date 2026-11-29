#pragma once
#include <JuceHeader.h>
#include <vector>
#include <cmath>
#include <algorithm>

// ==============================================================================
// 1. ВИЗУАЛИЗАЦИЯ ВОЛНЫ (Peak + RMS + Timeline + Transients + Snap)
// ==============================================================================
class WaveformComponent : public juce::Component
{
public:
    std::function<void(float)> onPositionChanged;
    std::function<void(float, float)> onSelectionChanged;

    void setBuffer(const juce::AudioBuffer<float>* bufferToDraw, double sampleRate = 44100.0)
    {
        audioBuffer = bufferToDraw;
        currentSampleRate = (sampleRate > 0.0) ? sampleRate : 44100.0;
        clearSelection();
        transientPositions.clear();
        repaint();
    }

    void setPlayheadPosition(float newPosition)
    {
        playheadPosition = newPosition;
        repaint();
    }

    void setTransients(const std::vector<float>& newTransients)
    {
        transientPositions = newTransients;
        repaint();
    }

    float getSelectionStart() const { return std::min(selectionStart, selectionEnd); }
    float getSelectionEnd() const { return std::max(selectionStart, selectionEnd); }

    void clearSelection()
    {
        selectionStart = 0.0f;
        selectionEnd = 0.0f;
        isDragging = false;
        if (onSelectionChanged)
            onSelectionChanged(0.0f, 0.0f);
        repaint();
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        float rawPos = juce::jlimit(0.0f, 1.0f, (float)e.x / (float)std::max(1, getWidth()));
        mouseClickStart = snapToTransient(rawPos);
        isDragging = false;
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (e.getDistanceFromDragStart() > 3)
        {
            isDragging = true;
            selectionStart = mouseClickStart;
            float rawPos = juce::jlimit(0.0f, 1.0f, (float)e.x / (float)std::max(1, getWidth()));
            selectionEnd = snapToTransient(rawPos);
            if (onSelectionChanged)
                onSelectionChanged(getSelectionStart(), getSelectionEnd());
            repaint();
        }
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        if (!isDragging)
        {
            clearSelection();
            if (onPositionChanged)
                onPositionChanged(mouseClickStart);
        }
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        const int width = getWidth();
        const int height = getHeight();
        const int rulerHeight = 22;
        const float waveTop = (float)rulerHeight;
        const float waveHeight = (float)(height - rulerHeight);
        const float halfHeight = waveTop + waveHeight / 2.0f;

        g.fillAll(juce::Colour(0xff1a1d21));

        // Панель шкалы времени
        g.setColour(juce::Colour(0xff111315));
        g.fillRect(0, 0, width, rulerHeight);
        g.setColour(juce::Colours::white.withAlpha(0.15f));
        g.drawHorizontalLine(rulerHeight, 0.0f, (float)width);

        // Центральная ось
        g.setColour(juce::Colours::white.withAlpha(0.08f));
        g.drawHorizontalLine((int)halfHeight, 0.0f, (float)width);

        if (audioBuffer == nullptr || audioBuffer->getNumSamples() == 0)
        {
            g.setColour(juce::Colours::grey);
            g.setFont(15.0f);
            g.drawText("Load an audio file (WAV / MP3 / FLAC / AIFF) to start editing",
                       getLocalBounds(), juce::Justification::centred);
            return;
        }

        const int numSamples = audioBuffer->getNumSamples();
        const double totalDurationSec = (double)numSamples / currentSampleRate;

        // 1. Синее выделение и длительность фрагмента
        if (selectionStart != selectionEnd)
        {
            float minPos = getSelectionStart();
            float maxPos = getSelectionEnd();
            float selX = width * minPos;
            float selW = width * (maxPos - minPos);

            g.setColour(juce::Colours::steelblue.withAlpha(0.4f));
            g.fillRect(selX, waveTop, selW, waveHeight);

            g.setColour(juce::Colours::lightskyblue.withAlpha(0.8f));
            g.drawVerticalLine((int)selX, waveTop, (float)height);
            g.drawVerticalLine((int)(selX + selW), waveTop, (float)height);

            double selSec = (maxPos - minPos) * totalDurationSec;
            g.setFont(12.0f);
            g.drawText("Sel: " + juce::String(selSec, 2) + "s",
                       (int)selX + 4, (int)waveTop + 4, 110, 16, juce::Justification::left);
        }

        // 2. Двухслойная волна (Peak + RMS)
        auto* readPtr = audioBuffer->getReadPointer(0);
        int samplesPerPixel = std::max(1, numSamples / std::max(1, width));

        for (int x = 0; x < width; ++x)
        {
            int startIndex = x * samplesPerPixel;
            int endIndex = juce::jmin(startIndex + samplesPerPixel, numSamples);

            float minVal = 0.0f;
            float maxVal = 0.0f;
            double sumSquares = 0.0;
            int count = endIndex - startIndex;

            for (int i = startIndex; i < endIndex; ++i)
            {
                float sample = readPtr[i];
                if (sample < minVal) minVal = sample;
                if (sample > maxVal) maxVal = sample;
                sumSquares += (double)sample * (double)sample;
            }

            float rmsVal = (count > 0) ? (float)std::sqrt(sumSquares / count) : 0.0f;

            float yPeakTop = halfHeight - (maxVal * (waveHeight * 0.48f));
            float yPeakBot = halfHeight - (minVal * (waveHeight * 0.48f));
            g.setColour(juce::Colour(0xff00b87c));
            g.drawLine((float)x, yPeakTop, (float)x, yPeakBot, 1.0f);

            float yRmsTop = halfHeight - (rmsVal * (waveHeight * 0.48f));
            float yRmsBot = halfHeight + (rmsVal * (waveHeight * 0.48f));
            g.setColour(juce::Colour(0xff52ffba));
            g.drawLine((float)x, yRmsTop, (float)x, yRmsBot, 1.0f);
        }

        // 3. Маркеры транзиентов (битов)
        if (!transientPositions.empty())
        {
            g.setColour(juce::Colours::orange.withAlpha(0.65f));
            for (float tPos : transientPositions)
            {
                float tx = tPos * width;
                g.drawLine(tx, waveTop, tx, (float)height, 1.0f);
            }
        }

        // 4. Шкала времени (Timeline Ruler)
        g.setColour(juce::Colours::lightgrey);
        g.setFont(11.0f);
        int numTicks = std::max(4, width / 90);
        for (int i = 0; i <= numTicks; ++i)
        {
            float ratio = (float)i / (float)numTicks;
            int tickX = (int)(ratio * width);
            double timeSec = ratio * totalDurationSec;

            int mins = (int)(timeSec / 60.0);
            double secs = std::fmod(timeSec, 60.0);
            juce::String timeStr = juce::String(mins) + ":" + (secs < 10.0 ? "0" : "") + juce::String(secs, 1);

            g.drawVerticalLine(tickX, (float)(rulerHeight - 5), (float)rulerHeight);
            g.drawText(timeStr, tickX + 3, 2, 55, rulerHeight - 4, juce::Justification::left);
        }

        // 5. Курсор воспроизведения (Playhead)
        if (playheadPosition >= 0.0f && playheadPosition <= 1.0f)
        {
            g.setColour(juce::Colours::red);
            float playheadX = width * playheadPosition;
            g.drawLine(playheadX, 0.0f, playheadX, (float)height, 2.0f);

            juce::Path triangle;
            triangle.addTriangle(playheadX - 5.0f, 0.0f, playheadX + 5.0f, 0.0f, playheadX, 8.0f);
            g.fillPath(triangle);
        }
    }

private:
    float snapToTransient(float rawPos) const
    {
        if (transientPositions.empty() || getWidth() <= 0)
            return rawPos;

        const float snapRadiusNormalized = 7.0f / (float)getWidth();
        float bestPos = rawPos;
        float minDiff = snapRadiusNormalized;

        for (float tPos : transientPositions)
        {
            float diff = std::abs(rawPos - tPos);
            if (diff < minDiff)
            {
                minDiff = diff;
                bestPos = tPos;
            }
        }
        return bestPos;
    }

    const juce::AudioBuffer<float>* audioBuffer = nullptr;
    double currentSampleRate = 44100.0;
    float playheadPosition = 0.0f;
    float selectionStart = 0.0f;
    float selectionEnd = 0.0f;
    float mouseClickStart = 0.0f;
    bool isDragging = false;
    std::vector<float> transientPositions;
};

// ==============================================================================
// 2. ПАТТЕРН КОМАНДА (Undo) И КЛАССЫ ОБРАБОТКИ АУДИО
// ==============================================================================
class AudioCommand
{
public:
    virtual ~AudioCommand() = default;
    virtual void execute(juce::AudioBuffer<float>& bufferToEdit) = 0;
    virtual void undo(juce::AudioBuffer<float>& bufferToEdit) = 0;
};

// --- Команда 1: Обрезка (Crop) ---
class CropCommand : public AudioCommand
{
public:
    CropCommand(int start, int keep) : startSample(start), numSamplesToKeep(keep) {}

    void execute(juce::AudioBuffer<float>& bufferToEdit) override
    {
        previousBuffer.makeCopyOf(bufferToEdit);

        int numChannels = bufferToEdit.getNumChannels();
        juce::AudioBuffer<float> tempBuffer(numChannels, numSamplesToKeep);

        for (int channel = 0; channel < numChannels; ++channel)
        {
            const float* inData = bufferToEdit.getReadPointer(channel);
            float* outData = tempBuffer.getWritePointer(channel);
            for (int i = 0; i < numSamplesToKeep; ++i)
                outData[i] = inData[startSample + i];
        }
        bufferToEdit.makeCopyOf(tempBuffer);
    }

    void undo(juce::AudioBuffer<float>& bufferToEdit) override
    {
        bufferToEdit.makeCopyOf(previousBuffer);
    }

private:
    int startSample;
    int numSamplesToKeep;
    juce::AudioBuffer<float> previousBuffer;
};

// --- Команда 2: Авто-обрезка тишины по краям (Trim Silence) ---
class TrimSilenceCommand : public AudioCommand
{
public:
    TrimSilenceCommand(double sampleRate, float thresholdDb = -45.0f)
        : sr(sampleRate), thresholdGain(juce::Decibels::decibelsToGain(thresholdDb)) {
    }

    bool didTrim() const { return trimmed; }

    void execute(juce::AudioBuffer<float>& bufferToEdit) override
    {
        previousBuffer.makeCopyOf(bufferToEdit);
        trimmed = false;

        const int numChannels = bufferToEdit.getNumChannels();
        const int numSamples = bufferToEdit.getNumSamples();
        if (numChannels == 0 || numSamples < 32) return;

        int firstLoud = -1;
        for (int i = 0; i < numSamples; ++i)
        {
            for (int ch = 0; ch < numChannels; ++ch)
            {
                if (std::abs(bufferToEdit.getReadPointer(ch)[i]) > thresholdGain)
                {
                    firstLoud = i;
                    break;
                }
            }
            if (firstLoud >= 0) break;
        }

        if (firstLoud < 0) return; // Весь файл тихий

        int lastLoud = firstLoud;
        for (int i = numSamples - 1; i >= firstLoud; --i)
        {
            bool found = false;
            for (int ch = 0; ch < numChannels; ++ch)
            {
                if (std::abs(bufferToEdit.getReadPointer(ch)[i]) > thresholdGain)
                {
                    lastLoud = i;
                    found = true;
                    break;
                }
            }
            if (found) break;
        }

        // Оставляем защитный отступ 5 мс, чтобы не срезать атаку
        const int padSamples = (int)(sr * 0.005);
        int trimStart = std::max(0, firstLoud - padSamples);
        int trimEnd = std::min(numSamples - 1, lastLoud + padSamples);
        int newLen = trimEnd - trimStart + 1;

        if (newLen >= numSamples || newLen < 16) return;

        juce::AudioBuffer<float> tempBuffer(numChannels, newLen);
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float* inData = bufferToEdit.getReadPointer(ch);
            float* outData = tempBuffer.getWritePointer(ch);
            for (int i = 0; i < newLen; ++i)
                outData[i] = inData[trimStart + i];
        }

        bufferToEdit.makeCopyOf(tempBuffer);
        trimmed = true;
    }

    void undo(juce::AudioBuffer<float>& bufferToEdit) override
    {
        bufferToEdit.makeCopyOf(previousBuffer);
    }

private:
    double sr;
    float thresholdGain;
    bool trimmed = false;
    juce::AudioBuffer<float> previousBuffer;
};

// --- Команда 3: Бесшовный луп (Zero-Crossing + равномощностный кроссфейд sin/cos) ---
class SeamlessLoopCommand : public AudioCommand
{
public:
    SeamlessLoopCommand(int start, int end, double sampleRate, float crossfadeMs = 80.0f)
        : startSample(start), endSample(end), sr(sampleRate), fadeMs(crossfadeMs) {
    }

    bool didSucceed() const { return succeeded; }
    int getCrossfadeSamples() const { return appliedFadeSamples; }

    void execute(juce::AudioBuffer<float>& bufferToEdit) override
    {
        previousBuffer.makeCopyOf(bufferToEdit);
        succeeded = false;
        appliedFadeSamples = 0;

        const int numChannels = bufferToEdit.getNumChannels();
        const int totalSamples = bufferToEdit.getNumSamples();
        if (numChannels == 0 || totalSamples < 64) return;

        int s = juce::jlimit(0, totalSamples - 1, startSample);
        int e = juce::jlimit(s + 1, totalSamples, endSample);
        int len = e - s;
        if (len < 64) return;

        int fadeLen = (int)(sr * (fadeMs * 0.001));
        fadeLen = juce::jlimit(16, std::max(16, len / 4), fadeLen);

        // Ветка 1: после выделения есть хвост — сохраняем ТОЧНУЮ длину лупа (ритм не сбивается)
        if (e + fadeLen <= totalSamples)
        {
            juce::AudioBuffer<float> loopBuffer(numChannels, len);
            for (int ch = 0; ch < numChannels; ++ch)
            {
                const float* inData = bufferToEdit.getReadPointer(ch);
                float* outData = loopBuffer.getWritePointer(ch);

                for (int i = 0; i < fadeLen; ++i)
                {
                    float t = (float)i / (float)(fadeLen - 1);
                    float fadeIn = std::sin(t * juce::MathConstants<float>::halfPi);
                    float fadeOut = std::cos(t * juce::MathConstants<float>::halfPi);

                    outData[i] = juce::jlimit(-1.0f, 1.0f, inData[s + i] * fadeIn + inData[e + i] * fadeOut);
                }

                for (int i = fadeLen; i < len; ++i)
                    outData[i] = inData[s + i];
            }

            bufferToEdit.makeCopyOf(loopBuffer);
            appliedFadeSamples = fadeLen;
            succeeded = true;
            return;
        }

        // Ветка 2: выделен край файла (например, готовый SFX/эмбиент) — делаем внутренний нахлёст
        const float* ch0 = bufferToEdit.getReadPointer(0);
        int searchRadius = std::min((int)(sr * 0.01), len / 8);
        s = findNearestRisingZeroCrossing(ch0, totalSamples, s, searchRadius);
        e = findNearestRisingZeroCrossing(ch0, totalSamples, e, searchRadius);
        len = e - s;
        if (len < 64) return;

        fadeLen = juce::jlimit(16, std::max(16, len / 4), fadeLen);
        int newLen = len - fadeLen;
        if (newLen < 32) return;

        juce::AudioBuffer<float> loopBuffer(numChannels, newLen);
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float* inData = bufferToEdit.getReadPointer(ch);
            float* outData = loopBuffer.getWritePointer(ch);

            for (int i = 0; i < fadeLen; ++i)
            {
                float t = (float)i / (float)(fadeLen - 1);
                float fadeIn = std::sin(t * juce::MathConstants<float>::halfPi);
                float fadeOut = std::cos(t * juce::MathConstants<float>::halfPi);

                outData[i] = juce::jlimit(-1.0f, 1.0f, inData[s + i] * fadeIn + inData[s + newLen + i] * fadeOut);
            }

            for (int i = fadeLen; i < newLen; ++i)
                outData[i] = inData[s + i];
        }

        bufferToEdit.makeCopyOf(loopBuffer);
        appliedFadeSamples = fadeLen;
        succeeded = true;
    }

    void undo(juce::AudioBuffer<float>& bufferToEdit) override
    {
        bufferToEdit.makeCopyOf(previousBuffer);
    }

private:
    static int findNearestRisingZeroCrossing(const float* data, int totalSamples, int targetIdx, int radius)
    {
        int bestIdx = targetIdx;
        int bestDist = radius + 1;

        int minIdx = std::max(1, targetIdx - radius);
        int maxIdx = std::min(totalSamples - 1, targetIdx + radius);

        for (int i = minIdx; i <= maxIdx; ++i)
        {
            if (data[i - 1] <= 0.0f && data[i] >= 0.0f)
            {
                int dist = std::abs(i - targetIdx);
                if (dist < bestDist)
                {
                    bestDist = dist;
                    bestIdx = i;
                }
            }
        }
        return bestIdx;
    }

    int startSample;
    int endSample;
    double sr;
    float fadeMs;
    bool succeeded = false;
    int appliedFadeSamples = 0;
    juce::AudioBuffer<float> previousBuffer;
};

// --- Команда 4: Плавное нарастание / затухание (Fade In / Out) ---
class FadeCommand : public AudioCommand
{
public:
    FadeCommand(int start, int num, bool in)
        : startSample(start), numSamplesToProcess(num), isFadeIn(in) {
    }

    void execute(juce::AudioBuffer<float>& bufferToEdit) override
    {
        previousBuffer.makeCopyOf(bufferToEdit);
        if (numSamplesToProcess <= 1) return;

        int numChannels = bufferToEdit.getNumChannels();
        for (int channel = 0; channel < numChannels; ++channel)
        {
            float* data = bufferToEdit.getWritePointer(channel);
            for (int i = 0; i < numSamplesToProcess; ++i)
            {
                float multiplier = (float)i / (float)(numSamplesToProcess - 1);
                if (!isFadeIn) multiplier = 1.0f - multiplier;
                data[startSample + i] *= multiplier;
            }
        }
    }

    void undo(juce::AudioBuffer<float>& bufferToEdit) override
    {
        bufferToEdit.makeCopyOf(previousBuffer);
    }

private:
    int startSample;
    int numSamplesToProcess;
    bool isFadeIn;
    juce::AudioBuffer<float> previousBuffer;
};

// --- Команда 5: Биквадратный фильтр Баттерворта (Low-Pass / High-Pass) ---
class FilterCommand : public AudioCommand
{
public:
    FilterCommand(bool isLowPass, float cutoffFreq, double sampleRate)
        : lowPass(isLowPass), cutoff(cutoffFreq), sr(sampleRate) {
    }

    void execute(juce::AudioBuffer<float>& bufferToEdit) override
    {
        previousBuffer.makeCopyOf(bufferToEdit);

        float w0 = juce::MathConstants<float>::twoPi * cutoff / (float)sr;
        float cosW0 = std::cos(w0);
        float sinW0 = std::sin(w0);
        float alpha = sinW0 / (2.0f * 0.707f);

        float b0, b1, b2, a0, a1, a2;
        if (lowPass)
        {
            b0 = (1.0f - cosW0) / 2.0f;
            b1 = 1.0f - cosW0;
            b2 = (1.0f - cosW0) / 2.0f;
            a0 = 1.0f + alpha;
            a1 = -2.0f * cosW0;
            a2 = 1.0f - alpha;
        }
        else
        {
            b0 = (1.0f + cosW0) / 2.0f;
            b1 = -(1.0f + cosW0);
            b2 = (1.0f + cosW0) / 2.0f;
            a0 = 1.0f + alpha;
            a1 = -2.0f * cosW0;
            a2 = 1.0f - alpha;
        }

        b0 /= a0; b1 /= a0; b2 /= a0; a1 /= a0; a2 /= a0;

        for (int ch = 0; ch < bufferToEdit.getNumChannels(); ++ch)
        {
            float* data = bufferToEdit.getWritePointer(ch);
            float x1 = 0.0f, x2 = 0.0f, y1 = 0.0f, y2 = 0.0f;

            for (int i = 0; i < bufferToEdit.getNumSamples(); ++i)
            {
                float x0 = data[i];
                float y0 = b0 * x0 + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
                x2 = x1; x1 = x0;
                y2 = y1; y1 = y0;
                data[i] = y0;
            }
        }
    }

    void undo(juce::AudioBuffer<float>& bufferToEdit) override
    {
        bufferToEdit.makeCopyOf(previousBuffer);
    }

private:
    bool lowPass;
    float cutoff;
    double sr;
    juce::AudioBuffer<float> previousBuffer;
};

// --- Команда 6: Реверберация (Гребенчатый фильтр Шредера) ---
class ReverbCommand : public AudioCommand
{
public:
    ReverbCommand(double sampleRate) : sr(sampleRate) {}

    void execute(juce::AudioBuffer<float>& bufferToEdit) override
    {
        previousBuffer.makeCopyOf(bufferToEdit);

        int delaySamples = std::max(1, (int)(sr * 0.05));
        float feedback = 0.6f;
        float mix = 0.4f;

        for (int ch = 0; ch < bufferToEdit.getNumChannels(); ++ch)
        {
            float* data = bufferToEdit.getWritePointer(ch);
            std::vector<float> delayLine(delaySamples, 0.0f);
            int delayIndex = 0;

            for (int i = 0; i < bufferToEdit.getNumSamples(); ++i)
            {
                float inSample = data[i];
                float delayedSample = delayLine[delayIndex];
                float outSample = inSample + (delayedSample * feedback);
                delayLine[delayIndex] = outSample;

                if (++delayIndex >= delaySamples) delayIndex = 0;
                data[i] = (inSample * (1.0f - mix)) + (outSample * mix);
            }
        }
    }

    void undo(juce::AudioBuffer<float>& bufferToEdit) override
    {
        bufferToEdit.makeCopyOf(previousBuffer);
    }

private:
    double sr;
    juce::AudioBuffer<float> previousBuffer;
};

// --- Команда 7: Mid/Side Удаление вокала с сохранением баса (< 200 Гц) ---
class VocalRemoverCommand : public AudioCommand
{
public:
    VocalRemoverCommand(double sampleRate) : sr(sampleRate) {}

    void execute(juce::AudioBuffer<float>& bufferToEdit) override
    {
        previousBuffer.makeCopyOf(bufferToEdit);
        if (bufferToEdit.getNumChannels() < 2) return;

        float* left = bufferToEdit.getWritePointer(0);
        float* right = bufferToEdit.getWritePointer(1);
        int numSamples = bufferToEdit.getNumSamples();

        float rc = 1.0f / (juce::MathConstants<float>::twoPi * 200.0f);
        float dt = 1.0f / (float)sr;
        float alpha = dt / (rc + dt);
        float lowPassMidState = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            float L = left[i];
            float R = right[i];

            float mid = 0.5f * (L + R);
            float side = 0.5f * (L - R);

            lowPassMidState += alpha * (mid - lowPassMidState);

            left[i] = juce::jlimit(-1.0f, 1.0f, side + lowPassMidState);
            right[i] = juce::jlimit(-1.0f, 1.0f, -side + lowPassMidState);
        }
    }

    void undo(juce::AudioBuffer<float>& bufferToEdit) override
    {
        bufferToEdit.makeCopyOf(previousBuffer);
    }

private:
    double sr;
    juce::AudioBuffer<float> previousBuffer;
};

// --- Команда 8: Запекание онлайн VST3 плагина в дорожку ---
class BakeVstCommand : public AudioCommand
{
public:
    BakeVstCommand(juce::AudioPluginInstance* pluginToUse, double sampleRate)
        : plugin(pluginToUse), sr(sampleRate) {
    }

    void execute(juce::AudioBuffer<float>& bufferToEdit) override
    {
        previousBuffer.makeCopyOf(bufferToEdit);
        if (plugin == nullptr || bufferToEdit.getNumSamples() == 0) return;

        const int blockSize = 512;
        plugin->prepareToPlay(sr, blockSize);
        juce::MidiBuffer emptyMidi;

        int totalSamples = bufferToEdit.getNumSamples();
        int numChannels = bufferToEdit.getNumChannels();

        for (int offset = 0; offset < totalSamples; offset += blockSize)
        {
            int numThisTime = std::min(blockSize, totalSamples - offset);
            juce::AudioBuffer<float> blockAlias(bufferToEdit.getArrayOfWritePointers(),
                                                numChannels,
                                                offset,
                                                numThisTime);
            plugin->processBlock(blockAlias, emptyMidi);
        }
    }

    void undo(juce::AudioBuffer<float>& bufferToEdit) override
    {
        bufferToEdit.makeCopyOf(previousBuffer);
    }

private:
    juce::AudioPluginInstance* plugin = nullptr;
    double sr;
    juce::AudioBuffer<float> previousBuffer;
};

// ==============================================================================
// 3. ОКНО VST3 ПЛАГИНА
// ==============================================================================
class PluginWindow : public juce::DocumentWindow
{
public:
    PluginWindow(juce::AudioProcessor* plugin)
        : DocumentWindow(plugin != nullptr ? plugin->getName() : "VST3 Effect",
                         juce::Colours::darkgrey,
                         juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton)
    {
        setUsingNativeTitleBar(true);

        if (plugin != nullptr)
        {
            juce::AudioProcessorEditor* editor = plugin->createEditorIfNeeded();
            if (editor == nullptr)
                editor = new juce::GenericAudioProcessorEditor(*plugin);

            int w = editor->getWidth() > 0 ? editor->getWidth() : 600;
            int h = editor->getHeight() > 0 ? editor->getHeight() : 400;
            editor->setSize(w, h);

            setContentOwned(editor, true);
            setResizable(editor->isResizable(), false);
            centreWithSize(getWidth(), getHeight());
        }

        setVisible(true);
        toFront(true);
    }

    void closeButtonPressed() override
    {
        setVisible(false);
    }
};

// ==============================================================================
// 4. ГЛАВНЫЙ КОМПОНЕНТ АУДИОРЕДАКТОРА
// ==============================================================================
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

    bool keyPressed(const juce::KeyPress& key) override;

private:
    void analyzeTransientsAndBPM();

    // Ряд 1: Файл, Транспорт + Loop, Экспресс-монтаж, Громкость, Статус
    juce::TextButton openButton;
    juce::TextButton saveButton;
    juce::TextButton playButton;
    juce::TextButton pauseButton;
    juce::TextButton stopButton;
    juce::TextButton loopButton;
    juce::TextButton cropButton;
    juce::TextButton trimSilenceButton;
    juce::TextButton seamlessLoopButton;
    juce::TextButton undoButton;
    juce::Slider volumeSlider;
    juce::Label statusLabel;

    // Ряд 2: DSP Эффекты, Анализ, VST3 Хост
    juce::TextButton fadeInButton;
    juce::TextButton fadeOutButton;
    juce::TextButton lowPassButton;
    juce::TextButton highPassButton;
    juce::TextButton reverbButton;
    juce::TextButton vocalCutButton;
    juce::TextButton detectBpmButton;
    juce::TextButton loadVstButton;
    juce::TextButton showVstUiButton;
    juce::TextButton vstBypassButton;
    juce::TextButton bakeVstButton;

    // Хост VST3
    juce::AudioPluginFormatManager pluginFormatManager;
    std::unique_ptr<juce::AudioPluginInstance> vstPlugin;
    std::unique_ptr<PluginWindow> pluginWindow;

    // Аудио-данные и потокобезопасность
    juce::CriticalSection audioLock;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::AudioFormatManager formatManager;
    juce::AudioBuffer<float> fileBuffer;

    double fileSampleRate = 44100.0;
    double deviceSampleRate = 44100.0;
    int deviceBlockSize = 512;

    std::atomic<int> readPosition{ 0 };
    std::atomic<bool> isPlaying{ false };
    std::atomic<bool> loopEnabled{ false };
    std::atomic<bool> vstBypassed{ false };
    std::atomic<float> currentVolume{ 1.0f };
    std::atomic<float> selStartNorm{ 0.0f };
    std::atomic<float> selEndNorm{ 0.0f };

    WaveformComponent waveformDisplay;
    std::vector<std::unique_ptr<AudioCommand>> undoStack;

    juce::TooltipWindow tooltipWindow{ this, 500 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};