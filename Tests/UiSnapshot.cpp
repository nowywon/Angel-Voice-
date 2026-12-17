#include <juce_gui_basics/juce_gui_basics.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    AngelVoiceProcessor proc;
    proc.setRateAndBufferSizeDetails (48000.0, 512); proc.prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    ed->setSize (1280, 880);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::File out ("/home/claude/ui.png");
    out.deleteFile();
    juce::FileOutputStream fo (out);
    juce::PNGImageFormat().writeImageToStream (img, fo);
    return 0;
}
