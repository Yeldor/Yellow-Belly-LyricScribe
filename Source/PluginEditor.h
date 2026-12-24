#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>

#include "PluginProcessor.h"
#include "BrandBar.h"

class LyricScribeAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                              public  juce::FileDragAndDropTarget,
                                              private juce::Timer
{
public:
    explicit LyricScribeAudioProcessorEditor (LyricScribeAudioProcessor&);
    ~LyricScribeAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    void timerCallback() override;

    void chooseModel();
    void chooseAudioFile();
    void pushTranscriptEdits();
    void refreshTranscript();
    void copyToClipboard();
    void showExportMenu();
    void exportAs (int formatIndex);

    static juce::File defaultModelDirectory();
    static juce::String formatTimecode (double seconds, bool srtStyle);
    static juce::String buildText (const std::vector<TranscriptSegment>&, int formatIndex);

    LyricScribeAudioProcessor& processor;

    juce::Label      titleLabel, modelLabel, statusLabel, capturedLabel;
    juce::TextButton modelButton  { "Model..." },
                     getModelsButton { "Get models" },
                     listenButton { "Listen" },
                     loadFileButton { "Load file..." },
                     transcribeButton { "Transcribe" },
                     clearButton  { "Clear" },
                     copyButton   { "Copy" },
                     exportButton { "Export..." };
    juce::ComboBox   modeBox, languageBox;
    juce::Slider     sensitivitySlider;
    juce::Label      sensitivityLabel;
    juce::ToggleButton translateToggle { "Translate to English" };
    juce::TextEditor hintEditor, transcriptEditor;

    double            progressValue = 0.0;
    juce::ProgressBar progressBar { progressValue };

    std::unique_ptr<juce::FileChooser> chooser;
    brandkit::BrandBar brand;

    juce::Rectangle<int> meterBoundsCache;
    int  lastTranscriptVersion = -1;
    bool transcriptDirty = false;
    bool fileDragActive = false;
    float meterLevel = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LyricScribeAudioProcessorEditor)
};
