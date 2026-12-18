#include "HostedPlugin.h"
#include <cmath>
#include <iostream>

namespace {
int fail(int code, const char* message) {
  std::cerr << "FAIL " << code << " " << message << std::endl;
  return code;
}

bool nearValue(double value, double expected) {
  return std::abs(value - expected) < 1.0e-6;
}

bool hasGain(const juce::ValueTree& tree, double expected) {
  auto controls = tree.getChildWithName("LV2Controls");
  if (controls.getNumChildren() != 1) return false;
  auto port = controls.getChild(0);
  return port.hasType("Port") && port["id"].toString() == "des:urn:test:steps" &&
         port["value"].isDouble() && nearValue(static_cast<double>(port["value"]), expected);
}
} // namespace

int main() {
  juce::ScopedJuceInitialiser_GUI gui;
  const auto base = juce::File::getCurrentWorkingDirectory();
  if (juce::SystemStats::getEnvironmentVariable("LV2_PATH", {}) != base.getFullPathName())
    return fail(8, "Unexpected LV2 search path");
  juce::String error;
  auto slot = HostedPlugin::open(base.getChildFile("IntPatch.lv2"), nullptr, error);
  if (!slot) { std::cerr << error << std::endl; return fail(3, "Open"); }
  if (slot->formatName() != "LV2") return fail(4, "Expected LV2");
  juce::Component dock;
  dock.setSize(520, 200);
  auto* editor = slot->dockEditor(dock);
  if (!dynamic_cast<juce::GenericAudioProcessorEditor*>(editor)) return fail(10, "Expected a docked generic editor");
  auto* fx = dynamic_cast<juce::AudioPluginInstance*>(editor->getAudioProcessor());
  if (!fx || fx->getParameters().size() != 1) return fail(12, "Expected one parameter");
  auto* gain = fx->getHostedParameter(0);
  if (!gain || gain->getParameterID() != "des:urn:test:steps") return fail(13, "Expected integer patch property");

  // Save the edit while stopped. No audio block has been processed.
  gain->setValueNotifyingHost(13.0f/22.0f);
  if (!nearValue(gain->getValue(), (13.0f/22.0f))) return fail(14, "The edit did not update the parameter cache");
  if (gain->getText(gain->getValue(), 32) != "13") return fail(21, "Editor displays wrong step");
  if (!slot->capture()) return fail(15, "Capture while stopped");
  juce::ValueTree tree("ChainBlock");
  slot->write(tree);
  if (tree["pluginFormat"].toString() != "LV2" || tree.hasProperty("localBundle") ||
      tree.hasProperty("pluginHistory") || !tree["pluginState"].isBinaryData())
    return fail(5, "Expected portable LV2 state");
  if (!hasGain(tree, (13.0f/22.0f))) return fail(16, "Snapshot did not save normalized des:urn:test:steps = (13.0f/22.0f)");
  juce::MemoryOutputStream bytes;
  tree.writeToStream(bytes);
  slot->undockEditor(dock);
  slot.reset();
  std::cout << "Saved normalized des:urn:test:steps = (13.0f/22.0f) via the hosted parameter without processing audio" << std::endl;

  auto restored = juce::ValueTree::readFromData(bytes.getData(), bytes.getDataSize());
  if (!hasGain(restored, (13.0f/22.0f))) return fail(17, "Control did not survive binary serialization");
  auto loaded = HostedPlugin::read(restored)->recall();
  if (!loaded || !loaded->ready()) return fail(6, "Recall from local approval");
  juce::ValueTree reopened("ChainBlock");
  loaded->write(reopened);
  if (!hasGain(reopened, (13.0f/22.0f))) return fail(18, "Reopen did not restore the pending control");
  float samples[80];
  float* channels[] = {samples};
  for (int i = 0; i < 80; ++i) samples[i] = float(i + 1) / 200;
  if (loaded->process(channels, 1, 80) != HostedPlugin::Result::processed) return fail(7, "Process");
  for (int i = 0; i < 80; ++i) {
    if (!nearValue(samples[i], 13.0 * (i + 1) / 200)) {
      std::cerr << "Sample " << i << " got " << samples[i] << ", expected " << 13.0 * (i + 1) / 200 << std::endl;
      return fail(9, "Wrong restored gain");
    }
  }
  std::cout << "PASS LV2 Int patch, stopped snapshot, recall and all 80 samples at gain 13" << std::endl;

#if JUCE_PLUGINHOST_LADSPA
  const auto file = base.getParentDirectory().getChildFile("amp.so");
  auto amp = HostedPlugin::open(file, nullptr, error);
  if (!amp || !amp->ready() || amp->formatName() != "LADSPA") {
    std::cerr << error << std::endl;
    return fail(22, "Load LADSPA SDK mono amplifier");
  }
  auto* view = amp->dockEditor(dock);
  if (view == nullptr || view->getAudioProcessor()->getParameters().isEmpty())
    return fail(23, "Expected amplifier gain");
  auto* param = view->getAudioProcessor()->getParameters()[0];
  param->setValueNotifyingHost(0.65f);
  for (auto& sample : samples) sample = 0.1f;
  if (amp->process(channels, 1, 80) != HostedPlugin::Result::processed || !std::isfinite(samples[0]) ||
      samples[0] <= 0 || !amp->capture()) return fail(24, "LADSPA first pass");
  const auto before = samples[0];
  juce::ValueTree snapshot("ChainBlock");
  amp->write(snapshot);
  amp->undockEditor(dock);
  amp.reset();
  auto copy = HostedPlugin::read(snapshot)->recall();
  if (!copy || !copy->ready()) return fail(25, "LADSPA recall");
  for (auto& sample : samples) sample = 0.1f;
  if (copy->process(channels, 1, 80) != HostedPlugin::Result::processed || !nearValue(samples[0], before))
    return fail(26, "Restored LADSPA gain");
  std::cout << "PASS LADSPA SDK amp.so gain survived recall: " << before << std::endl;
#endif
}
