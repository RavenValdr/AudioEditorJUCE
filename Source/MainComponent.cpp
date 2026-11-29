#include "MainComponent.h"

//==============================================================================
MainComponent::MainComponent()
{
    formatManager.registerBasicFormats();
    juce::addDefaultFormatsToManager(pluginFormatManager);

    // --- 1. ЗАГРУЗКА И СОХРАНЕНИЕ ФАЙЛОВ ---
    openButton.setButtonText("Load File");
    addAndMakeVisible(&openButton);
    openButton.onClick = [this]()
        {
            chooser = std::make_unique<juce::FileChooser>("Select an audio file...",
                                                          juce::File{},
                                                          "*.wav;*.mp3;*.flac;*.aiff");
            auto chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;

            chooser->launchAsync(chooserFlags, [this](const juce::FileChooser& fc)
                                 {
                                     auto file = fc.getResult();
                                     if (file != juce::File{})
                                     {
                                         std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
                                         if (reader != nullptr)
                                         {
                                             const juce::ScopedLock sl(audioLock);
                                             isPlaying = false;
                                             readPosition = 0;
                                             undoStack.clear();

                                             fileBuffer.setSize((int)reader->numChannels, (int)reader->lengthInSamples);
                                             reader->read(&fileBuffer, 0, (int)reader->lengthInSamples, 0, true, true);
                                             fileSampleRate = reader->sampleRate;

                                             waveformDisplay.setBuffer(&fileBuffer, fileSampleRate);
                                             statusLabel.setText("Loaded: " + file.getFileName() + " (" + juce::String((int)fileSampleRate) + " Hz)",
                                                                 juce::dontSendNotification);
                                         }
                                     }
                                 });
        };

    saveButton.setButtonText("Save WAV");
    addAndMakeVisible(&saveButton);
    saveButton.onClick = [this]()
        {
            if (fileBuffer.getNumSamples() == 0) return;

            chooser = std::make_unique<juce::FileChooser>("Save WAV file...", juce::File{}, "*.wav");
            auto chooserFlags = juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles;

            chooser->launchAsync(chooserFlags, [this](const juce::FileChooser& fc)
                                 {
                                     auto file = fc.getResult();
                                     if (file != juce::File{})
                                     {
                                         const juce::ScopedLock sl(audioLock);
                                         file.deleteFile();
                                         if (auto stream = std::unique_ptr<juce::FileOutputStream>(file.createOutputStream()))
                                         {
                                             juce::WavAudioFormat wavFormat;
                                             if (auto writer = std::unique_ptr<juce::AudioFormatWriter>(
                                                 wavFormat.createWriterFor(stream.get(), fileSampleRate, fileBuffer.getNumChannels(), 16, {}, 0)))
                                             {
                                                 stream.release();
                                                 writer->writeFromAudioSampleBuffer(fileBuffer, 0, fileBuffer.getNumSamples());
                                                 statusLabel.setText("Saved: " + file.getFileName(), juce::dontSendNotification);
                                             }
                                         }
                                     }
                                 });
        };

    // --- 2. ТРАНСПОРТ (PLAY / PAUSE / STOP / LOOP) ---
    playButton.setButtonText("Play");
    pauseButton.setButtonText("Pause");
    stopButton.setButtonText("Stop");
    loopButton.setButtonText("Loop");
    loopButton.setClickingTogglesState(true);
    loopButton.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff2b7a5c));

    addAndMakeVisible(&playButton);
    addAndMakeVisible(&pauseButton);
    addAndMakeVisible(&stopButton);
    addAndMakeVisible(&loopButton);

    playButton.onClick = [this]()
        {
            const int total = fileBuffer.getNumSamples();
            if (total == 0) return;

            if (loopEnabled.load())
            {
                float sNorm = selStartNorm.load();
                float eNorm = selEndNorm.load();
                if (eNorm > sNorm)
                {
                    int loopStart = (int)(sNorm * total);
                    int loopEnd = (int)(eNorm * total);
                    int pos = readPosition.load();
                    if (pos < loopStart || pos >= loopEnd)
                        readPosition.store(loopStart);
                }
                else if (readPosition.load() >= total)
                {
                    readPosition.store(0);
                }
            }
            else if (readPosition.load() >= total)
            {
                readPosition.store(0);
            }

            isPlaying = true;
        };

    pauseButton.onClick = [this]() { isPlaying = false; };
    stopButton.onClick = [this]() { isPlaying = false; readPosition = 0; };

    loopButton.onClick = [this]()
        {
            bool on = loopButton.getToggleState();
            loopEnabled.store(on);
            statusLabel.setText(on ? "Loop mode: ON (plays selection or full file)" : "Loop mode: OFF",
                                juce::dontSendNotification);
        };

    // --- 3. МОНТАЖ: CROP / TRIM SILENCE / SEAMLESS LOOP / UNDO ---
    cropButton.setButtonText("Crop");
    addAndMakeVisible(&cropButton);
    cropButton.onClick = [this]()
        {
            float startPosNormalized = waveformDisplay.getSelectionStart();
            float endPosNormalized = waveformDisplay.getSelectionEnd();
            if (startPosNormalized == endPosNormalized || fileBuffer.getNumSamples() == 0) return;

            int totalSamples = fileBuffer.getNumSamples();
            int startSample = (int)(startPosNormalized * totalSamples);
            int numSamplesToKeep = (int)((endPosNormalized - startPosNormalized) * totalSamples);
            if (numSamplesToKeep < 16) return;

            const juce::ScopedLock sl(audioLock);
            isPlaying = false;
            readPosition = 0;

            auto command = std::make_unique<CropCommand>(startSample, numSamplesToKeep);
            command->execute(fileBuffer);
            undoStack.push_back(std::move(command));

            waveformDisplay.setBuffer(&fileBuffer, fileSampleRate);
            statusLabel.setText("Cropped to selection", juce::dontSendNotification);
        };

    trimSilenceButton.setButtonText("Trim Silence");
    addAndMakeVisible(&trimSilenceButton);
    trimSilenceButton.onClick = [this]()
        {
            if (fileBuffer.getNumSamples() == 0) return;

            const juce::ScopedLock sl(audioLock);
            isPlaying = false;
            readPosition = 0;

            int oldSamples = fileBuffer.getNumSamples();
            auto command = std::make_unique<TrimSilenceCommand>(fileSampleRate, -45.0f);
            command->execute(fileBuffer);

            if (command->didTrim())
            {
                double removedSec = (double)(oldSamples - fileBuffer.getNumSamples()) / fileSampleRate;
                undoStack.push_back(std::move(command));
                waveformDisplay.setBuffer(&fileBuffer, fileSampleRate);
                statusLabel.setText("Trimmed " + juce::String(removedSec, 2) + "s of edge silence",
                                    juce::dontSendNotification);
            }
            else
            {
                statusLabel.setText("No edge silence below -45 dB found", juce::dontSendNotification);
            }
        };

    seamlessLoopButton.setButtonText("Seamless Loop");
    addAndMakeVisible(&seamlessLoopButton);
    seamlessLoopButton.onClick = [this]()
        {
            if (fileBuffer.getNumSamples() < 64) return;

            int totalSamples = fileBuffer.getNumSamples();
            int startSample = 0;
            int endSample = totalSamples;

            float startPosNormalized = waveformDisplay.getSelectionStart();
            float endPosNormalized = waveformDisplay.getSelectionEnd();
            if (endPosNormalized > startPosNormalized)
            {
                startSample = (int)(startPosNormalized * totalSamples);
                endSample = (int)(endPosNormalized * totalSamples);
            }

            const bool keepPlayingLoop = isPlaying.load() && loopEnabled.load();

            const juce::ScopedLock sl(audioLock);
            isPlaying = false;
            readPosition = 0;

            auto command = std::make_unique<SeamlessLoopCommand>(startSample, endSample, fileSampleRate, 80.0f);
            command->execute(fileBuffer);

            if (command->didSucceed())
            {
                int fadeMs = (int)std::round((double)command->getCrossfadeSamples() * 1000.0 / fileSampleRate);
                undoStack.push_back(std::move(command));
                waveformDisplay.setBuffer(&fileBuffer, fileSampleRate);

                if (keepPlayingLoop)
                    isPlaying = true;

                statusLabel.setText("Seamless Loop ready (Zero-Cross + " + juce::String(fadeMs) + "ms X-Fade)",
                                    juce::dontSendNotification);
            }
            else
            {
                statusLabel.setText("Selection too short for Seamless Loop", juce::dontSendNotification);
            }
        };

    undoButton.setButtonText("Undo");
    addAndMakeVisible(&undoButton);
    undoButton.onClick = [this]()
        {
            if (!undoStack.empty())
            {
                const juce::ScopedLock sl(audioLock);
                isPlaying = false;
                readPosition = 0;

                undoStack.back()->undo(fileBuffer);
                undoStack.pop_back();

                waveformDisplay.setBuffer(&fileBuffer, fileSampleRate);
                statusLabel.setText("Undo applied (" + juce::String(undoStack.size()) + " steps left)",
                                    juce::dontSendNotification);
            }
        };

    // --- 4. ГРОМКОСТЬ И СТАТУС-БАР ---
    volumeSlider.setRange(0.0, 1.0);
    volumeSlider.setValue(1.0);
    volumeSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    addAndMakeVisible(&volumeSlider);
    volumeSlider.onValueChange = [this]() { currentVolume.store((float)volumeSlider.getValue()); };

    statusLabel.setText("Ready", juce::dontSendNotification);
    statusLabel.setColour(juce::Label::textColourId, juce::Colours::lightgreen);
    addAndMakeVisible(&statusLabel);

    // --- 5. ВОЛНА: ПЕРЕМОТКА И СИНХРОНИЗАЦИЯ ВЫДЕЛЕНИЯ ---
    addAndMakeVisible(&waveformDisplay);
    waveformDisplay.onPositionChanged = [this](float newPosition)
        {
            if (fileBuffer.getNumSamples() > 0)
            {
                int newSampleIndex = (int)(newPosition * fileBuffer.getNumSamples());
                readPosition.store(newSampleIndex);
            }
        };
    waveformDisplay.onSelectionChanged = [this](float startNorm, float endNorm)
        {
            selStartNorm.store(startNorm);
            selEndNorm.store(endNorm);
        };

    // --- 6. FADE IN / FADE OUT ---
    fadeInButton.setButtonText("Fade In");
    fadeOutButton.setButtonText("Fade Out");
    addAndMakeVisible(&fadeInButton);
    addAndMakeVisible(&fadeOutButton);

    auto applyFade = [this](bool isFadeIn)
        {
            if (fileBuffer.getNumSamples() == 0) return;
            const juce::ScopedLock sl(audioLock);
            isPlaying = false;
            readPosition = 0;

            int totalSamples = fileBuffer.getNumSamples();
            int startSample = 0;
            int numSamplesToProcess = totalSamples;

            float startPosNormalized = waveformDisplay.getSelectionStart();
            float endPosNormalized = waveformDisplay.getSelectionEnd();
            if (startPosNormalized != endPosNormalized)
            {
                startSample = (int)(startPosNormalized * totalSamples);
                numSamplesToProcess = (int)((endPosNormalized - startPosNormalized) * totalSamples);
            }

            auto command = std::make_unique<FadeCommand>(startSample, numSamplesToProcess, isFadeIn);
            command->execute(fileBuffer);
            undoStack.push_back(std::move(command));

            waveformDisplay.setBuffer(&fileBuffer, fileSampleRate);
            statusLabel.setText(isFadeIn ? "Applied Fade In" : "Applied Fade Out", juce::dontSendNotification);
        };

    fadeInButton.onClick = [applyFade]() { applyFade(true); };
    fadeOutButton.onClick = [applyFade]() { applyFade(false); };

    // --- 7. ФИЛЬТРЫ И РЕВЕРБЕРАЦИЯ ---
    lowPassButton.setButtonText("Low-Pass");
    highPassButton.setButtonText("High-Pass");
    addAndMakeVisible(&lowPassButton);
    addAndMakeVisible(&highPassButton);

    auto applyFilter = [this](bool isLowPass)
        {
            if (fileBuffer.getNumSamples() == 0) return;
            const juce::ScopedLock sl(audioLock);
            isPlaying = false;
            readPosition = 0;

            auto command = std::make_unique<FilterCommand>(isLowPass, 1000.0f, fileSampleRate);
            command->execute(fileBuffer);
            undoStack.push_back(std::move(command));

            waveformDisplay.setBuffer(&fileBuffer, fileSampleRate);
            statusLabel.setText(isLowPass ? "Low-Pass (1 kHz) applied" : "High-Pass (1 kHz) applied",
                                juce::dontSendNotification);
        };

    lowPassButton.onClick = [applyFilter]() { applyFilter(true); };
    highPassButton.onClick = [applyFilter]() { applyFilter(false); };

    reverbButton.setButtonText("Reverb");
    addAndMakeVisible(&reverbButton);
    reverbButton.onClick = [this]()
        {
            if (fileBuffer.getNumSamples() == 0) return;
            const juce::ScopedLock sl(audioLock);
            isPlaying = false;
            readPosition = 0;

            auto command = std::make_unique<ReverbCommand>(fileSampleRate);
            command->execute(fileBuffer);
            undoStack.push_back(std::move(command));

            waveformDisplay.setBuffer(&fileBuffer, fileSampleRate);
            statusLabel.setText("Schroeder Reverb applied", juce::dontSendNotification);
        };

    // --- 8. VOCAL CUT (M/S) И ДЕТЕКТОР BPM / ТРАНЗИЕНТОВ ---
    vocalCutButton.setButtonText("Vocal Cut (M/S)");
    addAndMakeVisible(&vocalCutButton);
    vocalCutButton.onClick = [this]()
        {
            if (fileBuffer.getNumSamples() == 0) return;
            if (fileBuffer.getNumChannels() < 2)
            {
                statusLabel.setText("Vocal Cut requires a Stereo track!", juce::dontSendNotification);
                return;
            }

            const juce::ScopedLock sl(audioLock);
            isPlaying = false;
            readPosition = 0;

            auto command = std::make_unique<VocalRemoverCommand>(fileSampleRate);
            command->execute(fileBuffer);
            undoStack.push_back(std::move(command));

            waveformDisplay.setBuffer(&fileBuffer, fileSampleRate);
            statusLabel.setText("Mid/Side Vocal Cut applied (Bass preserved)", juce::dontSendNotification);
        };

    detectBpmButton.setButtonText("Detect BPM");
    addAndMakeVisible(&detectBpmButton);
    detectBpmButton.onClick = [this]() { analyzeTransientsAndBPM(); };

    // --- 9. ХОСТ ПЛАГИНОВ VST3 (LOAD / UI / BYPASS / BAKE) ---
    loadVstButton.setButtonText("Load VST3");
    addAndMakeVisible(&loadVstButton);
    loadVstButton.onClick = [this]()
        {
            chooser = std::make_unique<juce::FileChooser>("Select VST3 Plugin...",
                                                          juce::File("C:\\Program Files\\Common Files\\VST3"),
                                                          "*.vst3");
            auto chooserFlags = juce::FileBrowserComponent::openMode
                | juce::FileBrowserComponent::canSelectFiles
                | juce::FileBrowserComponent::canSelectDirectories;

            chooser->launchAsync(chooserFlags, [this](const juce::FileChooser& fc)
                                 {
                                     auto file = fc.getResult();
                                     if (file == juce::File{}) return;

                                     isPlaying = false;

                                     juce::AudioPluginFormat* vst3Format = nullptr;
                                     for (int i = 0; i < pluginFormatManager.getNumFormats(); ++i)
                                     {
                                         if (pluginFormatManager.getFormat(i)->getName() == "VST3")
                                         {
                                             vst3Format = pluginFormatManager.getFormat(i);
                                             break;
                                         }
                                     }

                                     if (vst3Format == nullptr)
                                     {
                                         statusLabel.setText("Error: Enable JUCE_PLUGINHOST_VST3 in Projucer!", juce::dontSendNotification);
                                         return;
                                     }

                                     juce::OwnedArray<juce::PluginDescription> foundPlugins;
                                     vst3Format->findAllTypesForFile(foundPlugins, file.getFullPathName());

                                     if (foundPlugins.isEmpty())
                                     {
                                         statusLabel.setText("Scan failed: No x64 VST3 found in " + file.getFileName(), juce::dontSendNotification);
                                         return;
                                     }

                                     juce::String err;
                                     double srToUse = (deviceSampleRate > 0.0) ? deviceSampleRate : fileSampleRate;
                                     auto newPlugin = pluginFormatManager.createPluginInstance(*foundPlugins[0], srToUse, deviceBlockSize, err);

                                     if (newPlugin != nullptr)
                                     {
                                         const juce::ScopedLock sl(audioLock);
                                         pluginWindow.reset();
                                         newPlugin->prepareToPlay(srToUse, deviceBlockSize);
                                         vstPlugin = std::move(newPlugin);
                                         pluginWindow = std::make_unique<PluginWindow>(vstPlugin.get());

                                         vstBypassed.store(false);
                                         vstBypassButton.setToggleState(false, juce::dontSendNotification);
                                         statusLabel.setText("VST3 Active: " + vstPlugin->getName(), juce::dontSendNotification);
                                     }
                                     else
                                     {
                                         statusLabel.setText("VST3 Load Error: " + err, juce::dontSendNotification);
                                     }
                                 });
        };

    showVstUiButton.setButtonText("VST UI");
    addAndMakeVisible(&showVstUiButton);
    showVstUiButton.onClick = [this]()
        {
            if (vstPlugin != nullptr)
            {
                if (pluginWindow == nullptr)
                    pluginWindow = std::make_unique<PluginWindow>(vstPlugin.get());
                else
                {
                    pluginWindow->setVisible(true);
                    pluginWindow->toFront(true);
                }
            }
            else
            {
                statusLabel.setText("No VST3 loaded yet", juce::dontSendNotification);
            }
        };

    vstBypassButton.setButtonText("Bypass");
    vstBypassButton.setClickingTogglesState(true);
    vstBypassButton.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xffa65e2e));
    addAndMakeVisible(&vstBypassButton);
    vstBypassButton.onClick = [this]()
        {
            bool bypassed = vstBypassButton.getToggleState();
            vstBypassed.store(bypassed);
            statusLabel.setText(bypassed ? "VST3 Bypassed (Dry A/B)" : "VST3 Active (Wet A/B)",
                                juce::dontSendNotification);
        };

    bakeVstButton.setButtonText("Bake VST3");
    addAndMakeVisible(&bakeVstButton);
    bakeVstButton.onClick = [this]()
        {
            if (vstPlugin == nullptr || fileBuffer.getNumSamples() == 0)
            {
                statusLabel.setText("Load audio and VST3 first!", juce::dontSendNotification);
                return;
            }

            const juce::ScopedLock sl(audioLock);
            isPlaying = false;
            readPosition = 0;

            auto command = std::make_unique<BakeVstCommand>(vstPlugin.get(), fileSampleRate);
            command->execute(fileBuffer);
            undoStack.push_back(std::move(command));

            // Возвращаем плагин на параметры звуковой карты и включаем Bypass, чтобы избежать двойной обработки
            double liveSr = (deviceSampleRate > 0.0) ? deviceSampleRate : fileSampleRate;
            vstPlugin->prepareToPlay(liveSr, deviceBlockSize);
            vstBypassed.store(true);
            vstBypassButton.setToggleState(true, juce::dontSendNotification);

            waveformDisplay.setBuffer(&fileBuffer, fileSampleRate);
            statusLabel.setText("Baked " + vstPlugin->getName() + " (VST Bypassed)", juce::dontSendNotification);
        };

    startTimerHz(30);

    if (juce::RuntimePermissions::isRequired(juce::RuntimePermissions::recordAudio)
        && !juce::RuntimePermissions::isGranted(juce::RuntimePermissions::recordAudio))
    {
        juce::RuntimePermissions::request(juce::RuntimePermissions::recordAudio,
                                          [&](bool granted) { setAudioChannels(granted ? 2 : 0, 2); });
    }
    else
    {
        setAudioChannels(2, 2);
    }

    // Подсказки с горячими клавишами при наведении мыши
    openButton.setTooltip("Load audio file (Ctrl+O)");
    saveButton.setTooltip("Export WAV file (Ctrl+S)");
    playButton.setTooltip("Play / Pause (Space)");
    pauseButton.setTooltip("Pause (Space)");
    stopButton.setTooltip("Stop & rewind (Home / Esc)");
    loopButton.setTooltip("Toggle Loop playback (L)");
    undoButton.setTooltip("Undo last edit (Ctrl+Z)");
    vstBypassButton.setTooltip("Toggle VST3 Bypass A/B (B)");

    // Отключаем захват фокуса у кнопок и слайдера, чтобы Space не нажимал последнюю кнопку
    for (auto* child : getChildren())
        child->setWantsKeyboardFocus(false);

    setWantsKeyboardFocus(true);
    juce::MessageManager::callAsync([safeThis = juce::Component::SafePointer<MainComponent>(this)]()
                                    {
                                        if (safeThis != nullptr)
                                            safeThis->grabKeyboardFocus();
                                    });

    setSize(1200, 420);
}

MainComponent::~MainComponent()
{
    pluginWindow.reset();
    shutdownAudio();
}

//==============================================================================
void MainComponent::analyzeTransientsAndBPM()
{
    if (fileBuffer.getNumSamples() == 0) return;

    const float* data = fileBuffer.getReadPointer(0);
    const int numSamples = fileBuffer.getNumSamples();
    const int hopSize = 1024;
    const int numFrames = numSamples / hopSize;
    if (numFrames < 10) return;

    std::vector<float> flux(numFrames, 0.0f);
    float prevEnergy = 0.0f;

    for (int f = 0; f < numFrames; ++f)
    {
        float energy = 0.0f;
        int start = f * hopSize;
        for (int i = 0; i < hopSize; ++i)
        {
            float s = data[start + i];
            energy += s * s;
        }
        energy /= (float)hopSize;

        flux[f] = std::max(0.0f, energy - prevEnergy);
        prevEnergy = energy;
    }

    std::vector<float> transients;
    std::vector<double> onsetTimesSec;
    const int windowRadius = 12;
    const double minIntervalSec = 0.25;
    double lastOnsetSec = -1.0;

    for (int f = windowRadius; f < numFrames - windowRadius; ++f)
    {
        float localMean = 0.0f;
        for (int k = -windowRadius; k <= windowRadius; ++k)
            localMean += flux[f + k];
        localMean /= (float)(2 * windowRadius + 1);

        float threshold = localMean * 2.4f + 1e-5f;

        if (flux[f] > threshold && flux[f] >= flux[f - 1] && flux[f] >= flux[f + 1])
        {
            double timeSec = (double)(f * hopSize) / fileSampleRate;
            if (lastOnsetSec < 0.0 || (timeSec - lastOnsetSec) >= minIntervalSec)
            {
                transients.push_back((float)(f * hopSize) / (float)numSamples);
                onsetTimesSec.push_back(timeSec);
                lastOnsetSec = timeSec;
            }
        }
    }

    waveformDisplay.setTransients(transients);

    if (onsetTimesSec.size() >= 4)
    {
        std::vector<double> validBpms;
        for (size_t i = 1; i < onsetTimesSec.size(); ++i)
        {
            double dt = onsetTimesSec[i] - onsetTimesSec[i - 1];
            if (dt > 0.0)
            {
                double bpm = 60.0 / dt;
                while (bpm < 70.0)  bpm *= 2.0;
                while (bpm > 180.0) bpm *= 0.5;
                validBpms.push_back(bpm);
            }
        }

        if (!validBpms.empty())
        {
            std::sort(validBpms.begin(), validBpms.end());
            double medianBpm = validBpms[validBpms.size() / 2];
            statusLabel.setText("Detected: " + juce::String(medianBpm, 1) + " BPM | "
                                + juce::String(transients.size()) + " beats (Snap ON)",
                                juce::dontSendNotification);
            return;
        }
    }

    statusLabel.setText("Found " + juce::String(transients.size()) + " transients (Snap ON)",
                        juce::dontSendNotification);
}

//==============================================================================
void MainComponent::prepareToPlay(int samplesPerBlockExpected, double sampleRate)
{
    deviceSampleRate = sampleRate;
    deviceBlockSize = samplesPerBlockExpected;

    const juce::ScopedLock sl(audioLock);
    if (vstPlugin != nullptr)
        vstPlugin->prepareToPlay(sampleRate, samplesPerBlockExpected);
}

void MainComponent::getNextAudioBlock(const juce::AudioSourceChannelInfo& bufferToFill)
{
    bufferToFill.clearActiveBufferRegion();

    const juce::ScopedTryLock stl(audioLock);
    if (!stl.isLocked() || !isPlaying.load() || fileBuffer.getNumSamples() == 0)
        return;

    const int totalSamples = fileBuffer.getNumSamples();
    const bool looping = loopEnabled.load();

    int regionStart = 0;
    int regionEnd = totalSamples;

    if (looping)
    {
        float sNorm = selStartNorm.load();
        float eNorm = selEndNorm.load();
        if (eNorm > sNorm)
        {
            int s = juce::jlimit(0, totalSamples - 1, (int)(sNorm * totalSamples));
            int e = juce::jlimit(s + 1, totalSamples, (int)(eNorm * totalSamples));
            if (e - s >= 16)
            {
                regionStart = s;
                regionEnd = e;
            }
        }
    }

    auto numInputChannels = fileBuffer.getNumChannels();
    auto numOutputChannels = bufferToFill.buffer->getNumChannels();
    auto outputSamplesRemaining = bufferToFill.numSamples;
    auto outputSamplesOffset = bufferToFill.startSample;
    float currentVol = currentVolume.load();

    while (outputSamplesRemaining > 0)
    {
        int pos = readPosition.load();

        if (looping)
        {
            if (pos < regionStart || pos >= regionEnd)
            {
                pos = regionStart;
                readPosition.store(pos);
            }
        }
        else if (pos >= totalSamples)
        {
            isPlaying = false;
            break;
        }

        int bufferSamplesRemaining = regionEnd - pos;
        int samplesThisTime = juce::jmin(outputSamplesRemaining, bufferSamplesRemaining);

        if (samplesThisTime <= 0)
        {
            if (looping)
            {
                readPosition.store(regionStart);
                continue;
            }
            isPlaying = false;
            break;
        }

        for (auto channel = 0; channel < numOutputChannels; ++channel)
        {
            auto inputChannel = juce::jmin(channel, numInputChannels - 1);

            bufferToFill.buffer->copyFrom(channel,
                                          outputSamplesOffset,
                                          fileBuffer,
                                          inputChannel,
                                          pos,
                                          samplesThisTime);

            auto* outData = bufferToFill.buffer->getWritePointer(channel, outputSamplesOffset);
            for (int i = 0; i < samplesThisTime; ++i)
                outData[i] *= currentVol;
        }

        outputSamplesRemaining -= samplesThisTime;
        outputSamplesOffset += samplesThisTime;

        int nextPos = pos + samplesThisTime;
        if (looping && nextPos >= regionEnd)
            nextPos = regionStart;

        readPosition.store(nextPos);
    }

    // Онлайн-обработка VST3 на весь блок сразу (если не включен Bypass)
    if (vstPlugin != nullptr && !vstBypassed.load())
    {
        juce::AudioBuffer<float> aliasBuffer(bufferToFill.buffer->getArrayOfWritePointers(),
                                             numOutputChannels,
                                             bufferToFill.startSample,
                                             bufferToFill.numSamples);
        juce::MidiBuffer emptyMidi;
        vstPlugin->processBlock(aliasBuffer, emptyMidi);
    }
}

void MainComponent::releaseResources()
{
    const juce::ScopedLock sl(audioLock);
    if (vstPlugin != nullptr)
        vstPlugin->releaseResources();
}

//==============================================================================
void MainComponent::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff22262a));
}

void MainComponent::resized()
{
    waveformDisplay.setBounds(10, 10, getWidth() - 20, getHeight() - 105);

    // Ряд 1: Файл, Плеер + Loop, Монтаж, Громкость и Статус-бар
    juce::Rectangle<int> row1(10, getHeight() - 85, getWidth() - 20, 32);

    openButton.setBounds(row1.removeFromLeft(78));
    row1.removeFromLeft(5);
    saveButton.setBounds(row1.removeFromLeft(78));
    row1.removeFromLeft(12);

    playButton.setBounds(row1.removeFromLeft(55));
    row1.removeFromLeft(4);
    pauseButton.setBounds(row1.removeFromLeft(58));
    row1.removeFromLeft(4);
    stopButton.setBounds(row1.removeFromLeft(55));
    row1.removeFromLeft(4);
    loopButton.setBounds(row1.removeFromLeft(58));
    row1.removeFromLeft(12);

    cropButton.setBounds(row1.removeFromLeft(55));
    row1.removeFromLeft(4);
    trimSilenceButton.setBounds(row1.removeFromLeft(92));
    row1.removeFromLeft(4);
    seamlessLoopButton.setBounds(row1.removeFromLeft(105));
    row1.removeFromLeft(4);
    undoButton.setBounds(row1.removeFromLeft(55));
    row1.removeFromLeft(12);

    volumeSlider.setBounds(row1.removeFromLeft(115));
    row1.removeFromLeft(12);
    statusLabel.setBounds(row1);

    // Ряд 2: DSP Эффекты, Анализ и Хост VST3
    juce::Rectangle<int> row2(10, getHeight() - 45, getWidth() - 20, 32);

    fadeInButton.setBounds(row2.removeFromLeft(70));
    row2.removeFromLeft(5);
    fadeOutButton.setBounds(row2.removeFromLeft(72));
    row2.removeFromLeft(14);

    lowPassButton.setBounds(row2.removeFromLeft(78));
    row2.removeFromLeft(5);
    highPassButton.setBounds(row2.removeFromLeft(80));
    row2.removeFromLeft(5);
    reverbButton.setBounds(row2.removeFromLeft(68));
    row2.removeFromLeft(14);

    vocalCutButton.setBounds(row2.removeFromLeft(112));
    row2.removeFromLeft(5);
    detectBpmButton.setBounds(row2.removeFromLeft(92));
    row2.removeFromLeft(14);

    loadVstButton.setBounds(row2.removeFromLeft(84));
    row2.removeFromLeft(5);
    showVstUiButton.setBounds(row2.removeFromLeft(66));
    row2.removeFromLeft(5);
    vstBypassButton.setBounds(row2.removeFromLeft(82));
    row2.removeFromLeft(5);
    bakeVstButton.setBounds(row2.removeFromLeft(82));
}

void MainComponent::timerCallback()
{
    if (fileBuffer.getNumSamples() > 0)
    {
        float currentPosition = (float)readPosition.load() / (float)fileBuffer.getNumSamples();
        waveformDisplay.setPlayheadPosition(currentPosition);
    }
}


bool MainComponent::keyPressed(const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    const bool noMods = !mods.isAnyModifierKeyDown();
    const bool isCmd = mods.isCommandDown() && !mods.isShiftDown() && !mods.isAltDown();

    if (noMods && key == juce::KeyPress::spaceKey)
    {
        if (isPlaying.load())
            pauseButton.triggerClick();
        else
            playButton.triggerClick();
        return true;
    }

    if (noMods && key == juce::KeyPress::homeKey)
    {
        stopButton.triggerClick();
        return true;
    }

    if (noMods && key == juce::KeyPress::escapeKey)
    {
        if (waveformDisplay.getSelectionEnd() > waveformDisplay.getSelectionStart())
            waveformDisplay.clearSelection();
        else
            stopButton.triggerClick();
        return true;
    }

    if (noMods && key.isKeyCode('L'))
    {
        loopButton.triggerClick();
        return true;
    }

    if (noMods && key.isKeyCode('B'))
    {
        vstBypassButton.triggerClick();
        return true;
    }

    if (isCmd && key.isKeyCode('Z'))
    {
        undoButton.triggerClick();
        return true;
    }

    if (isCmd && key.isKeyCode('O'))
    {
        openButton.triggerClick();
        return true;
    }

    if (isCmd && key.isKeyCode('S'))
    {
        saveButton.triggerClick();
        return true;
    }

    return false;
}