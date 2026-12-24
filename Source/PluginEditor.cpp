#include "PluginEditor.h"

#include <cmath>

#ifndef LS_VERSION_STRING
 #define LS_VERSION_STRING "dev"
#endif

namespace
{
    const juce::Colour bg       { 0xff1b1d21 };
    const juce::Colour panel    { 0xff24272d };
    const juce::Colour accent   { 0xff5ecfa0 };
    const juce::Colour text     { 0xffe6e8ea };
    const juce::Colour dim      { 0xff8b9098 };

    constexpr const char* modelDownloadUrl =
        "https://huggingface.co/ggerganov/whisper.cpp/tree/main";

    enum ExportFormat { exportTxt = 1, exportSrt, exportLrc };
}

//==============================================================================
LyricScribeAudioProcessorEditor::LyricScribeAudioProcessorEditor (LyricScribeAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    auto styleButton = [this] (juce::TextButton& b, juce::Colour c)
    {
        b.setColour (juce::TextButton::buttonColourId, c);
        b.setColour (juce::TextButton::textColourOffId, text);
        addAndMakeVisible (b);
    };

    titleLabel.setText ("LyricScribe  " LS_VERSION_STRING, juce::dontSendNotification);
    titleLabel.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    titleLabel.setColour (juce::Label::textColourId, text);
    addAndMakeVisible (titleLabel);

    modelLabel.setColour (juce::Label::textColourId, dim);
    modelLabel.setFont (juce::FontOptions (13.0f));
    addAndMakeVisible (modelLabel);

    statusLabel.setColour (juce::Label::textColourId, dim);
    statusLabel.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (statusLabel);

    capturedLabel.setColour (juce::Label::textColourId, dim);
    capturedLabel.setFont (juce::FontOptions (12.0f));
    capturedLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (capturedLabel);

    styleButton (modelButton, panel);
    styleButton (getModelsButton, panel);
    styleButton (listenButton, panel);
    styleButton (loadFileButton, panel);
    styleButton (transcribeButton, accent.darker (0.5f));
    styleButton (clearButton, panel);
    styleButton (copyButton, panel);
    styleButton (exportButton, panel);

    modelButton.onClick     = [this] { chooseModel(); };
    getModelsButton.onClick = [] { juce::URL (modelDownloadUrl).launchInDefaultBrowser(); };
    clearButton.onClick     = [this] { processor.requestClear(); };
    loadFileButton.onClick  = [this] { chooseAudioFile(); };
    copyButton.onClick      = [this] { copyToClipboard(); };
    exportButton.onClick    = [this] { showExportMenu(); };

    listenButton.setClickingTogglesState (true);
    listenButton.onClick = [this]
    {
        processor.setArmed (listenButton.getToggleState());
        listenButton.setButtonText (listenButton.getToggleState() ? "Stop" : "Listen");
    };

    transcribeButton.onClick = [this]
    {
        if (processor.isBusy())
            processor.requestCancel();
        else
            processor.requestTranscribe();
    };

    modeBox.addItem ("Capture, then transcribe", 1);
    modeBox.addItem ("Live (rolling chunks)", 2);
    modeBox.setSelectedId (processor.mode.load() + 1, juce::dontSendNotification);
    modeBox.onChange = [this] { processor.mode.store (modeBox.getSelectedId() - 1); };
    addAndMakeVisible (modeBox);

    languageBox.addItem ("Auto-detect", 1);
    const juce::StringArray codes { "auto", "en", "es", "fr", "de", "it", "pt", "ja", "ko", "zh" };
    const juce::StringArray names { "Auto-detect", "English", "Spanish", "French", "German",
                                    "Italian", "Portuguese", "Japanese", "Korean", "Chinese" };

    for (int i = 1; i < codes.size(); ++i)
        languageBox.addItem (names[i], i + 1);

    languageBox.setSelectedId (juce::jmax (1, codes.indexOf (processor.options.language) + 1),
                               juce::dontSendNotification);
    languageBox.onChange = [this, codes]
    {
        processor.options.language = codes[juce::jlimit (0, codes.size() - 1,
                                                         languageBox.getSelectedId() - 1)];
    };
    addAndMakeVisible (languageBox);

    translateToggle.setColour (juce::ToggleButton::textColourId, dim);
    translateToggle.setToggleState (processor.options.translateToEnglish, juce::dontSendNotification);
    translateToggle.onClick = [this]
    {
        processor.options.translateToEnglish = translateToggle.getToggleState();
    };
    addAndMakeVisible (translateToggle);

    sensitivityLabel.setText ("Sensitivity", juce::dontSendNotification);
    sensitivityLabel.setColour (juce::Label::textColourId, dim);
    sensitivityLabel.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (sensitivityLabel);

    sensitivitySlider.setSliderStyle (juce::Slider::LinearHorizontal);
    sensitivitySlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    sensitivitySlider.setRange (0.0, 100.0, 1.0);
    sensitivitySlider.setColour (juce::Slider::thumbColourId, accent);
    sensitivitySlider.setColour (juce::Slider::trackColourId, accent.withAlpha (0.4f));
    sensitivitySlider.setTooltip ("Higher keeps more sung and quiet material. Singing usually "
                                  "needs more sensitivity than speech.");
    sensitivitySlider.setValue (juce::jmap ((double) processor.options.speechThreshold,
                                            0.9, 0.05, 0.0, 100.0),
                                juce::dontSendNotification);
    sensitivitySlider.onValueChange = [this]
    {
        processor.options.speechThreshold =
            (float) juce::jmap (sensitivitySlider.getValue(), 0.0, 100.0, 0.9, 0.05);
    };
    addAndMakeVisible (sensitivitySlider);

    auto styleEditor = [this] (juce::TextEditor& e)
    {
        e.setColour (juce::TextEditor::backgroundColourId, panel);
        e.setColour (juce::TextEditor::textColourId, text);
        e.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        e.setColour (juce::TextEditor::highlightColourId, accent.withAlpha (0.3f));
        addAndMakeVisible (e);
    };

    styleEditor (hintEditor);
    hintEditor.setTextToShowWhenEmpty ("Hint words - artist, song title, names, known phrases",
                                       dim);
    hintEditor.setText (processor.options.initialPrompt, juce::dontSendNotification);
    hintEditor.onTextChange = [this] { processor.options.initialPrompt = hintEditor.getText(); };

    styleEditor (transcriptEditor);
    transcriptEditor.setMultiLine (true, true);
    transcriptEditor.setReturnKeyStartsNewLine (true);
    transcriptEditor.setFont (juce::FontOptions (15.0f));
    transcriptEditor.setTextToShowWhenEmpty ("Transcript appears here. You can edit it.", dim);
    transcriptEditor.onTextChange = [this] { transcriptDirty = true; };
    transcriptEditor.onFocusLost  = [this] { pushTranscriptEdits(); };

    progressBar.setColour (juce::ProgressBar::backgroundColourId, panel);
    progressBar.setColour (juce::ProgressBar::foregroundColourId, accent);
    addChildComponent (progressBar);

    // If there is exactly one model sitting in the default folder, just use it.
    if (! processor.isModelLoaded())
    {
        auto found = defaultModelDirectory().findChildFiles (juce::File::findFiles, false, "*.bin");

        if (found.size() == 1)
            processor.requestModelLoad (found.getFirst());
    }

    addAndMakeVisible (brand);

    setSize (640, 580 + brandkit::BrandBar::height);
    setResizable (true, true);
    setResizeLimits (520, 420 + brandkit::BrandBar::height, 1400, 1200);
    startTimerHz (12);
}

LyricScribeAudioProcessorEditor::~LyricScribeAudioProcessorEditor()
{
    pushTranscriptEdits();
}

//==============================================================================
void LyricScribeAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);

    // input level strip, sitting in the gap on the transport row
    g.setColour (panel);
    g.fillRoundedRectangle (meterBoundsCache.toFloat(), 3.0f);

    if (meterLevel > 0.0001f)
    {
        const float norm = juce::jlimit (0.0f, 1.0f,
                                         juce::Decibels::gainToDecibels (meterLevel, -60.0f) / 60.0f + 1.0f);
        auto filled = meterBoundsCache.toFloat().withWidth (meterBoundsCache.getWidth() * norm);
        g.setColour (meterLevel > 0.98f ? juce::Colours::orangered : accent);
        g.fillRoundedRectangle (filled, 3.0f);
    }
}

void LyricScribeAudioProcessorEditor::paintOverChildren (juce::Graphics& g)
{
    if (! fileDragActive)
        return;

    auto r = getLocalBounds().toFloat().reduced (6.0f);

    g.setColour (bg.withAlpha (0.85f));
    g.fillRoundedRectangle (r, 8.0f);

    g.setColour (accent);
    g.drawRoundedRectangle (r, 8.0f, 2.0f);
    g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    g.drawText ("Drop an audio file to transcribe it", getLocalBounds(),
                juce::Justification::centred);
}

void LyricScribeAudioProcessorEditor::resized()
{
    auto area = getLocalBounds();
    brand.setBounds (area.removeFromBottom (brandkit::BrandBar::height));
    area = area.reduced (16);

    titleLabel.setBounds (area.removeFromTop (26));
    area.removeFromTop (6);

    auto modelRow = area.removeFromTop (28);
    modelButton.setBounds (modelRow.removeFromLeft (90));
    modelRow.removeFromLeft (8);
    getModelsButton.setBounds (modelRow.removeFromRight (100));
    modelRow.removeFromRight (8);
    modelLabel.setBounds (modelRow);
    area.removeFromTop (8);

    auto optionsRow = area.removeFromTop (28);
    modeBox.setBounds (optionsRow.removeFromLeft (200));
    optionsRow.removeFromLeft (8);
    languageBox.setBounds (optionsRow.removeFromLeft (140));
    optionsRow.removeFromLeft (12);
    translateToggle.setBounds (optionsRow);
    area.removeFromTop (8);

    auto sensRow = area.removeFromTop (24);
    sensitivityLabel.setBounds (sensRow.removeFromLeft (76));
    sensitivitySlider.setBounds (sensRow);
    area.removeFromTop (8);

    hintEditor.setBounds (area.removeFromTop (28));
    area.removeFromTop (10);

    auto transport = area.removeFromTop (32);
    listenButton.setBounds (transport.removeFromLeft (80));
    transport.removeFromLeft (8);
    loadFileButton.setBounds (transport.removeFromLeft (96));
    transport.removeFromLeft (8);
    transcribeButton.setBounds (transport.removeFromLeft (110));
    transport.removeFromLeft (8);
    clearButton.setBounds (transport.removeFromLeft (70));
    transport.removeFromLeft (12);
    capturedLabel.setBounds (transport.removeFromRight (110));
    transport.removeFromRight (8);
    meterBoundsCache = transport.withSizeKeepingCentre (transport.getWidth(), 8);
    area.removeFromTop (8);

    progressBar.setBounds (area.removeFromTop (12));
    area.removeFromTop (8);

    auto bottom = area.removeFromBottom (28);
    copyButton.setBounds (bottom.removeFromLeft (70));
    bottom.removeFromLeft (8);
    exportButton.setBounds (bottom.removeFromLeft (90));
    bottom.removeFromLeft (12);
    statusLabel.setBounds (bottom);
    area.removeFromBottom (8);

    transcriptEditor.setBounds (area);
}

//==============================================================================
void LyricScribeAudioProcessorEditor::timerCallback()
{
    const bool busy = processor.isBusy();

    statusLabel.setText (processor.getStatus(), juce::dontSendNotification);

    auto model = processor.getModelFile();
    modelLabel.setText (model == juce::File() ? "No model loaded" : model.getFileName(),
                        juce::dontSendNotification);

    const double secs = processor.getCapturedSeconds();
    capturedLabel.setText (juce::String ((int) (secs / 60.0)).paddedLeft ('0', 2)
                               + ":"
                               + juce::String ((int) std::fmod (secs, 60.0)).paddedLeft ('0', 2)
                               + " captured",
                           juce::dontSendNotification);

    progressBar.setVisible (busy);
    progressValue = processor.getProgressPercent() / 100.0;
    transcribeButton.setButtonText (busy ? "Cancel" : "Transcribe");
    transcribeButton.setEnabled (processor.isModelLoaded());
    // Not gated on `busy`: a new load supersedes the running one, and drag-drop
    // was never gated, so disabling only the button was an inconsistent affordance.
    loadFileButton.setEnabled (processor.isModelLoaded());

    if (processor.isArmed() != listenButton.getToggleState())
    {
        listenButton.setToggleState (processor.isArmed(), juce::dontSendNotification);
        listenButton.setButtonText (processor.isArmed() ? "Stop" : "Listen");
    }

    const float level = processor.getInputLevel();

    if (std::abs (level - meterLevel) > 0.005f)
    {
        meterLevel = level;
        repaint (meterBoundsCache);
    }

    if (processor.getTranscriptVersion() != lastTranscriptVersion)
        refreshTranscript();
}

void LyricScribeAudioProcessorEditor::refreshTranscript()
{
    lastTranscriptVersion = processor.getTranscriptVersion();

    juce::StringArray lines;

    for (const auto& seg : processor.getTranscript())
        lines.add (seg.text);

    const auto joined = lines.joinIntoString ("\n");

    if (joined != transcriptEditor.getText())
    {
        const bool atEnd = transcriptEditor.getCaretPosition() >= transcriptEditor.getText().length();
        transcriptEditor.setText (joined, juce::dontSendNotification);

        if (atEnd)
            transcriptEditor.moveCaretToEnd();
    }

    transcriptDirty = false;
}

void LyricScribeAudioProcessorEditor::pushTranscriptEdits()
{
    if (! transcriptDirty)
        return;

    transcriptDirty = false;

    // If the worker replaced the transcript since we last displayed it, what is
    // in the box is stale - pushing it would clobber a fresh result with the
    // previous file's text. Drop the edit and let the timer redraw instead.
    if (processor.getTranscriptVersion() != lastTranscriptVersion)
        return;

    processor.setTranscriptText (transcriptEditor.getText());
    lastTranscriptVersion = processor.getTranscriptVersion();
}

//==============================================================================
bool LyricScribeAudioProcessorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (LyricScribeAudioProcessor::isSupportedAudioFile (juce::File (f)))
            return true;

    return false;
}

void LyricScribeAudioProcessorEditor::fileDragEnter (const juce::StringArray&, int, int)
{
    fileDragActive = true;
    repaint();
}

void LyricScribeAudioProcessorEditor::fileDragExit (const juce::StringArray&)
{
    fileDragActive = false;
    repaint();
}

void LyricScribeAudioProcessorEditor::filesDropped (const juce::StringArray& files, int, int)
{
    fileDragActive = false;
    repaint();

    for (const auto& f : files)
    {
        const juce::File file (f);

        if (LyricScribeAudioProcessor::isSupportedAudioFile (file))
        {
            // Discard any half-finished edit so it cannot be pushed over the
            // incoming transcript, then hand off. Only the first file is used.
            transcriptDirty = false;
            processor.requestAudioFileLoad (file);
            return;
        }
    }
}

//==============================================================================
void LyricScribeAudioProcessorEditor::chooseAudioFile()
{
    chooser = std::make_unique<juce::FileChooser> (
        "Choose an audio file to transcribe",
        juce::File::getSpecialLocation (juce::File::userMusicDirectory),
        LyricScribeAudioProcessor::audioWildcard());

    chooser->launchAsync (juce::FileBrowserComponent::openMode
                              | juce::FileBrowserComponent::canSelectFiles,
                          [safe = juce::Component::SafePointer<LyricScribeAudioProcessorEditor> (this)]
                          (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr)
                                  return;

                              const auto file = fc.getResult();

                              if (file.existsAsFile())
                              {
                                  safe->transcriptDirty = false;
                                  safe->processor.requestAudioFileLoad (file);
                              }
                          });
}

void LyricScribeAudioProcessorEditor::chooseModel()
{
    auto startIn = defaultModelDirectory();

    if (auto current = processor.getModelFile(); current.existsAsFile())
        startIn = current.getParentDirectory();

    chooser = std::make_unique<juce::FileChooser> ("Choose a whisper ggml model (.bin)",
                                                   startIn, "*.bin");

    chooser->launchAsync (juce::FileBrowserComponent::openMode
                              | juce::FileBrowserComponent::canSelectFiles,
                          [safe = juce::Component::SafePointer<LyricScribeAudioProcessorEditor> (this)]
                          (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr)
                                  return;

                              const auto file = fc.getResult();

                              if (file.existsAsFile())
                                  safe->processor.requestModelLoad (file);
                          });
}

void LyricScribeAudioProcessorEditor::copyToClipboard()
{
    pushTranscriptEdits();
    juce::SystemClipboard::copyTextToClipboard (transcriptEditor.getText());
    statusLabel.setText ("Copied to clipboard.", juce::dontSendNotification);
}

void LyricScribeAudioProcessorEditor::showExportMenu()
{
    pushTranscriptEdits();

    juce::PopupMenu menu;
    menu.addItem (exportTxt, "Plain text (.txt)");
    menu.addItem (exportSrt, "Subtitles (.srt)");
    menu.addItem (exportLrc, "Timed lyrics (.lrc)");

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (exportButton),
                        [safe = juce::Component::SafePointer<LyricScribeAudioProcessorEditor> (this)]
                        (int result)
                        {
                            if (safe != nullptr && result != 0)
                                safe->exportAs (result);
                        });
}

void LyricScribeAudioProcessorEditor::exportAs (int formatIndex)
{
    const auto segments = processor.getTranscript();

    if (segments.empty())
    {
        statusLabel.setText ("Nothing to export yet.", juce::dontSendNotification);
        return;
    }

    const juce::String extension = formatIndex == exportSrt ? ".srt"
                                 : formatIndex == exportLrc ? ".lrc"
                                                            : ".txt";

    chooser = std::make_unique<juce::FileChooser> (
        "Save transcript",
        juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
            .getChildFile ("lyrics" + extension),
        "*" + extension);

    chooser->launchAsync (juce::FileBrowserComponent::saveMode
                              | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe = juce::Component::SafePointer<LyricScribeAudioProcessorEditor> (this),
                           segments, formatIndex, extension] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr)
                                  return;

                              auto file = fc.getResult();

                              if (file == juce::File())
                                  return;

                              if (! file.hasFileExtension (extension))
                                  file = file.withFileExtension (extension);

                              const auto ok = file.replaceWithText (buildText (segments, formatIndex));

                              safe->statusLabel.setText (ok ? "Saved " + file.getFileName()
                                                            : "Could not write " + file.getFullPathName(),
                                                         juce::dontSendNotification);
                          });
}

//==============================================================================
juce::File LyricScribeAudioProcessorEditor::defaultModelDirectory()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                  #if JUCE_MAC
                   .getChildFile ("Application Support")    // JUCE stops at ~/Library
                  #endif
                   .getChildFile ("LyricScribe")
                   .getChildFile ("models");

    if (! dir.isDirectory())
        dir.createDirectory();

    return dir;
}

juce::String LyricScribeAudioProcessorEditor::formatTimecode (double seconds, bool srtStyle)
{
    seconds = juce::jmax (0.0, seconds);

    const int totalMs = juce::roundToInt (seconds * 1000.0);
    const int ms      = totalMs % 1000;
    const int totalS  = totalMs / 1000;
    const int s       = totalS % 60;
    const int m       = (totalS / 60) % 60;
    const int h       = totalS / 3600;

    if (srtStyle)
        return juce::String (h).paddedLeft ('0', 2) + ":"
             + juce::String (m).paddedLeft ('0', 2) + ":"
             + juce::String (s).paddedLeft ('0', 2) + ","
             + juce::String (ms).paddedLeft ('0', 3);

    // .lrc uses [mm:ss.cc], with minutes running past 60 rather than rolling over
    return "[" + juce::String (h * 60 + m).paddedLeft ('0', 2) + ":"
         + juce::String (s).paddedLeft ('0', 2) + "."
         + juce::String (ms / 10).paddedLeft ('0', 2) + "]";
}

juce::String LyricScribeAudioProcessorEditor::buildText (const std::vector<TranscriptSegment>& segs,
                                                         int formatIndex)
{
    juce::String out;

    if (formatIndex == exportSrt)
    {
        int index = 1;

        for (const auto& s : segs)
            out << index++ << juce::newLine
                << formatTimecode (s.t0, true) << " --> " << formatTimecode (s.t1, true) << juce::newLine
                << s.text << juce::newLine << juce::newLine;
    }
    else if (formatIndex == exportLrc)
    {
        for (const auto& s : segs)
            out << formatTimecode (s.t0, false) << s.text << juce::newLine;
    }
    else
    {
        for (const auto& s : segs)
            out << s.text << juce::newLine;
    }

    return out;
}
