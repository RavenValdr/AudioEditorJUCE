#include "MainComponent.h"

//==============================================================================
MainComponent::MainComponent()
{
    formatManager.registerBasicFormats();

    juce::addDefaultFormatsToManager(pluginFormatManager);


    // 1. Кнопка загрузки
    openButton.setButtonText("Load File");
    addAndMakeVisible(&openButton);
    openButton.onClick = [this]()
        {
            chooser = std::make_unique<juce::FileChooser>("Select an audio file...", juce::File{}, "*.wav;*.mp3");
            auto chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;

            chooser->launchAsync(chooserFlags, [this](const juce::FileChooser& fc)
                                 {
                                     auto file = fc.getResult();
                                     if (file != juce::File{})
                                     {
                                         std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
                                         if (reader != nullptr)
                                         {
                                             fileBuffer.setSize((int)reader->numChannels, (int)reader->lengthInSamples);
                                             reader->read(&fileBuffer, 0, (int)reader->lengthInSamples, 0, true, true);

                                             fileSampleRate = reader->sampleRate;

                                             waveformDisplay.setBuffer(&fileBuffer);
                                             readPosition = 0;
                                             isPlaying = true;
                                         }
                                     }
                                 });
        };

    // 2. Кнопки управления плеером
    playButton.setButtonText("Play");
    pauseButton.setButtonText("Pause");
    stopButton.setButtonText("Stop");

    addAndMakeVisible(&playButton);
    addAndMakeVisible(&pauseButton);
    addAndMakeVisible(&stopButton);

    playButton.onClick = [this]() { isPlaying = true; };
    pauseButton.onClick = [this]() { isPlaying = false; };
    stopButton.onClick = [this]() { isPlaying = false; readPosition = 0; };

    // 3. НОВАЯ ЛОГИКА КНОПКИ CROP (работает с выделением)
    // --- ИЗМЕНЕННАЯ ЛОГИКА CROP (через паттерн Команда) ---
    cropButton.setButtonText("Crop");
    addAndMakeVisible(&cropButton);
    cropButton.onClick = [this]()
        {
            float startPosNormalized = waveformDisplay.getSelectionStart();
            float endPosNormalized = waveformDisplay.getSelectionEnd();

            if (startPosNormalized == endPosNormalized || fileBuffer.getNumSamples() == 0)
                return;

            int totalSamples = fileBuffer.getNumSamples();
            int startSample = (int)(startPosNormalized * totalSamples);
            int numSamplesToKeep = (int)((endPosNormalized - startPosNormalized) * totalSamples);

            isPlaying = false;
            readPosition = 0;

            // Создаем объект команды обрезки
            auto command = std::make_unique<CropCommand>(startSample, numSamplesToKeep);

            // Выполняем её (она сама сделает бэкап и обрежет массив)
            command->execute(fileBuffer);

            // Сохраняем команду в стек истории
            undoStack.push_back(std::move(command));

            // Обновляем графику
            waveformDisplay.clearSelection();
            waveformDisplay.setBuffer(&fileBuffer);
        };

    // --- НОВАЯ КНОПКА UNDO ---
    undoButton.setButtonText("Undo");
    addAndMakeVisible(&undoButton);
    undoButton.onClick = [this]()
        {
            // Если история не пуста
            if (!undoStack.empty())
            {
                isPlaying = false;
                readPosition = 0;

                // Берем последнюю команду из стека и вызываем её метод отмены
                undoStack.back()->undo(fileBuffer);

                // Удаляем эту команду из истории
                undoStack.pop_back();

                // Обновляем графику
                waveformDisplay.clearSelection();
                waveformDisplay.setBuffer(&fileBuffer);
            }
        };

    // --- НАСТРОЙКА КНОПОК FADE ---
    fadeInButton.setButtonText("Fade In");
    fadeOutButton.setButtonText("Fade Out");
    addAndMakeVisible(&fadeInButton);
    addAndMakeVisible(&fadeOutButton);

    // Универсальная функция применения фейда
    auto applyFade = [this](bool isFadeIn)
        {
            if (fileBuffer.getNumSamples() == 0) return;

            int totalSamples = fileBuffer.getNumSamples();
            int startSample = 0;
            int numSamplesToProcess = totalSamples;

            float startPosNormalized = waveformDisplay.getSelectionStart();
            float endPosNormalized = waveformDisplay.getSelectionEnd();

            // Если есть выделение мышью - применяем эффект только к нему
            if (startPosNormalized != endPosNormalized)
            {
                startSample = (int)(startPosNormalized * totalSamples);
                numSamplesToProcess = (int)((endPosNormalized - startPosNormalized) * totalSamples);
            }

            isPlaying = false;
            readPosition = 0;

            // Создаем команду и выполняем
            auto command = std::make_unique<FadeCommand>(startSample, numSamplesToProcess, isFadeIn);
            command->execute(fileBuffer);
            undoStack.push_back(std::move(command)); // Сохраняем в историю Undo

            // Обновляем волну
            waveformDisplay.setBuffer(&fileBuffer);
        };

    // Привязываем лямбду к кнопкам
    fadeInButton.onClick = [applyFade]() { applyFade(true); };
    fadeOutButton.onClick = [applyFade]() { applyFade(false); };

    // 4. Настройка ползунка громкости
    volumeSlider.setRange(0.0, 1.0);
    volumeSlider.setValue(1.0);
    volumeSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    addAndMakeVisible(&volumeSlider);
    volumeSlider.onValueChange = [this]() { currentVolume.store((float)volumeSlider.getValue()); };

    // 5. Связываем клик мыши по волне с перемоткой звука
    addAndMakeVisible(&waveformDisplay);
    waveformDisplay.onPositionChanged = [this](float newPosition)
        {
            if (fileBuffer.getNumSamples() > 0)
            {
                int newSampleIndex = (int)(newPosition * fileBuffer.getNumSamples());
                readPosition.store(newSampleIndex);
            }
        };


    // --- КНОПКА SAVE WAV ---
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
                                         file.deleteFile(); // Удаляем старый файл, если перезаписываем

                                         // Создаем поток для записи на диск
                                         if (auto stream = std::unique_ptr<juce::FileOutputStream>(file.createOutputStream()))
                                         {
                                             juce::WavAudioFormat wavFormat;
                                             // Создаем writer с частотой и количеством каналов нашего буфера
                                             if (auto writer = std::unique_ptr<juce::AudioFormatWriter>(
                                                 wavFormat.createWriterFor(stream.get(), fileSampleRate, fileBuffer.getNumChannels(), 16, {}, 0)))
                                             {
                                                 stream.release(); // Writer теперь сам управляет потоком
                                                 writer->writeFromAudioSampleBuffer(fileBuffer, 0, fileBuffer.getNumSamples());
                                             }
                                         }
                                     }
                                 });
        };


    // --- КНОПКА REVERB ---
    reverbButton.setButtonText("Reverb");
    addAndMakeVisible(&reverbButton);
    reverbButton.onClick = [this]()
        {
            if (fileBuffer.getNumSamples() == 0) return;
            isPlaying = false; readPosition = 0;

            auto command = std::make_unique<ReverbCommand>(fileSampleRate);
            command->execute(fileBuffer);
            undoStack.push_back(std::move(command));
            waveformDisplay.setBuffer(&fileBuffer);
        };

    // --- КНОПКА LOAD VST3 ---
    loadVstButton.setButtonText("Load VST3");
    addAndMakeVisible(&loadVstButton);
    loadVstButton.onClick = [this]()
        {
            chooser = std::make_unique<juce::FileChooser>("Select VST3...", juce::File{}, "*.vst3");
            auto chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;

            chooser->launchAsync(chooserFlags, [this](const juce::FileChooser& fc) {
                auto file = fc.getResult();
                if (file != juce::File{})
                {
                    isPlaying = false;

                    juce::AudioPluginFormat* vst3Format = nullptr;
                    for (int i = 0; i < pluginFormatManager.getNumFormats(); ++i) {
                        if (pluginFormatManager.getFormat(i)->getName() == "VST3") {
                            vst3Format = pluginFormatManager.getFormat(i);
                            break;
                        }
                    }

                    if (vst3Format != nullptr)
                    {
                        juce::OwnedArray<juce::PluginDescription> foundPlugins;
                        vst3Format->findAllTypesForFile(foundPlugins, file.getFullPathName());

                        if (foundPlugins.size() > 0)
                        {
                            juce::String err;
                            std::unique_ptr<juce::AudioPluginInstance> newPlugin =
                                pluginFormatManager.createPluginInstance(*foundPlugins[0], fileSampleRate, 512, err);

                            if (newPlugin != nullptr)
                            {
                                newPlugin->enableAllBuses();
                                newPlugin->prepareToPlay(fileSampleRate, 512);
                                pluginWindow.deleteAndZero();
                                vstPlugin = std::move(newPlugin);
                                pluginWindow = new PluginWindow(vstPlugin.get());
                            }
                            else
                            {
                                juce::AlertWindow::showMessageBoxAsync(
                                    juce::AlertWindow::WarningIcon,
                                    "VST3 Load Error",
                                    err.isEmpty() ? "Unknown error" : err);
                            }
                        }
                        else
                        {
                            juce::Logger::writeToLog("SCAN ERROR: No plugins found. Check x64 vs x86.");
                        }
                    }
                    else
                    {
                        juce::Logger::writeToLog("CRITICAL ERROR: VST3 format missing! Save Projucer again.");
                    }
                }
                                 });
        };

    // --- НАСТРОЙКА КНОПОК ФИЛЬТРОВ ---
    lowPassButton.setButtonText("Low-Pass");
    highPassButton.setButtonText("High-Pass");
    addAndMakeVisible(&lowPassButton);
    addAndMakeVisible(&highPassButton);

    auto applyFilter = [this](bool isLowPass)
        {
            if (fileBuffer.getNumSamples() == 0) return;

            isPlaying = false;
            readPosition = 0;

            // Создаем команду: передаем тип фильтра, частоту среза 1000 Гц и частоту дискретизации
            auto command = std::make_unique<FilterCommand>(isLowPass, 1000.0f, fileSampleRate);
            command->execute(fileBuffer);
            undoStack.push_back(std::move(command));

            waveformDisplay.setBuffer(&fileBuffer);
        };

    lowPassButton.onClick = [applyFilter]() { applyFilter(true); };
    highPassButton.onClick = [applyFilter]() { applyFilter(false); };

    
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

    setSize(1350, 300);
}

MainComponent::~MainComponent()
{
    // Безопасно закрываем окно плагина перед выходом из программы
    if (pluginWindow != nullptr)
    {
        delete pluginWindow.getComponent();
    }
    // This shuts down the audio device and clears the audio source.
    shutdownAudio();
}

//==============================================================================
void MainComponent::prepareToPlay (int samplesPerBlockExpected, double sampleRate)
{
    // This function will be called when the audio device is started, or when
    // its settings (i.e. sample rate, block size, etc) are changed.

    // You can use this function to initialise any resources you might need,
    // but be careful - it will be called on the audio thread, not the GUI thread.

    // For more details, see the help for AudioProcessor::prepareToPlay()
}

void MainComponent::getNextAudioBlock(const juce::AudioSourceChannelInfo& bufferToFill)
{
    bufferToFill.clearActiveBufferRegion();

    if (!isPlaying || fileBuffer.getNumSamples() == 0)
        return;

    auto numInputChannels = fileBuffer.getNumChannels();
    auto numOutputChannels = bufferToFill.buffer->getNumChannels();
    auto outputSamplesRemaining = bufferToFill.numSamples;
    auto outputSamplesOffset = bufferToFill.startSample;
    float currentVol = currentVolume.load();

    while (outputSamplesRemaining > 0)
    {
        auto bufferSamplesRemaining = fileBuffer.getNumSamples() - readPosition;
        auto samplesThisTime = juce::jmin(outputSamplesRemaining, bufferSamplesRemaining);

        if (samplesThisTime == 0)
        {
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
                                          readPosition,
                                          samplesThisTime);

            auto* outData = bufferToFill.buffer->getWritePointer(channel, outputSamplesOffset);

            for (int i = 0; i < samplesThisTime; ++i)
            {
                outData[i] *= currentVol;
            }
        }

        // --- НОВЫЙ БЛОК: ОБРАБОТКА VST3 В РЕАЛЬНОМ ВРЕМЕНИ ---
        if (vstPlugin != nullptr)
        {
            // Создаем временную "ссылку" (alias) только на тот кусок буфера звуковой карты, который сейчас играет
            juce::AudioBuffer<float> aliasBuffer(bufferToFill.buffer->getArrayOfWritePointers(),
                                                 numOutputChannels,
                                                 outputSamplesOffset,
                                                 samplesThisTime);
            juce::MidiBuffer emptyMidi; // MIDI не используем

            // Пропускаем звук через FabFilter!
            vstPlugin->processBlock(aliasBuffer, emptyMidi);
        }
        // -----------------------------------------------------

        outputSamplesRemaining -= samplesThisTime;
        outputSamplesOffset += samplesThisTime;
        readPosition += samplesThisTime;
    }
}

void MainComponent::releaseResources()
{
    // This will be called when the audio device stops, or when it is being
    // restarted due to a setting change.

    // For more details, see the help for AudioProcessor::releaseResources()
}

//==============================================================================
void MainComponent::paint (juce::Graphics& g)
{
    // (Our component is opaque, so we must completely fill the background with a solid colour)
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));

    // You can add your drawing code here!
}

void MainComponent::resized()
{
    waveformDisplay.setBounds(10, 10, getWidth() - 20, getHeight() - 70);
    juce::Rectangle<int> buttonArea(10, getHeight() - 45, getWidth() - 20, 30);

    // Блок Файл
    openButton.setBounds(buttonArea.removeFromLeft(80));
    buttonArea.removeFromLeft(5);
    saveButton.setBounds(buttonArea.removeFromLeft(80));
    buttonArea.removeFromLeft(15);

    // Блок Плеер
    playButton.setBounds(buttonArea.removeFromLeft(60));
    buttonArea.removeFromLeft(5);
    pauseButton.setBounds(buttonArea.removeFromLeft(60));
    buttonArea.removeFromLeft(5);
    stopButton.setBounds(buttonArea.removeFromLeft(60));
    buttonArea.removeFromLeft(15);

    // Блок Редактирование
    cropButton.setBounds(buttonArea.removeFromLeft(60));
    buttonArea.removeFromLeft(5);
    undoButton.setBounds(buttonArea.removeFromLeft(60));
    buttonArea.removeFromLeft(15);

    // Блок Громкость/Фейды
    fadeInButton.setBounds(buttonArea.removeFromLeft(65));
    buttonArea.removeFromLeft(5);
    fadeOutButton.setBounds(buttonArea.removeFromLeft(65));
    buttonArea.removeFromLeft(15);

    // Блок DSP
    lowPassButton.setBounds(buttonArea.removeFromLeft(75));
    buttonArea.removeFromLeft(5);
    highPassButton.setBounds(buttonArea.removeFromLeft(75));
    buttonArea.removeFromLeft(5);
    reverbButton.setBounds(buttonArea.removeFromLeft(70));
    buttonArea.removeFromLeft(15);

    // Блок Плагинов
    loadVstButton.setBounds(buttonArea.removeFromLeft(80));
    buttonArea.removeFromLeft(15);

    // Ползунок громкости занимает остаток
    volumeSlider.setBounds(buttonArea.removeFromLeft(120));
}



void MainComponent::timerCallback()
{
    // Если файл загружен и у нас есть сэмплы
    if (fileBuffer.getNumSamples() > 0)
    {
        // Вычисляем позицию от 0.0 до 1.0
        float currentPosition = (float)readPosition.load() / (float)fileBuffer.getNumSamples();

        // Отправляем в класс отрисовки
        waveformDisplay.setPlayheadPosition(currentPosition);
    }
}

