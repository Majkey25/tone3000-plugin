// An isolated desktop smoke test. Link against the Release shared-code library.
// No standalone device manager, hardware input or microphone is used.
#include "NativeEditor.h"
#include "views/modals/ConnectionModal.h"
#include "widgets/form/SelectField.h"
#include "Processor.h"
#include "views/gallery/AddTile.h"
#include "views/gallery/ToneTile.h"
#include "testbed/Drive.h"
#include <iostream>
#include <stdexcept>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
namespace t3k::ui::testbed::drive {
void wait(int ms) {
  const auto end = GetTickCount64() + ms;
  do {
    MSG msg{};
    while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
      TranslateMessage(&msg);
      DispatchMessage(&msg);
    }
    Sleep(1);
  } while (GetTickCount64() < end);
}
}
namespace {
using namespace t3k::ui;
namespace d = t3k::ui::testbed::drive;

void check(bool pass, const juce::String& name) {
  if (!pass) throw std::runtime_error(name.toStdString());
  std::cout << "PASS " << name << std::endl;
}
template<class T>
T& get(juce::Component& parent, const juce::String& id = {}) {
  for (int i = 0; i < 80; ++i) {
    auto* c = d::find(parent,[&](auto& child) {
      return child.isShowing() && (id.isEmpty() || child.getComponentID() == id) &&
             dynamic_cast<T*>(&child);
    });
    if (c) return *dynamic_cast<T*>(c);
    d::wait(15);
  }
  throw std::runtime_error("No component " + id.toStdString() + " " + typeid(T).name());
}
void snap(juce::Component& view, juce::String name) {
  juce::FileOutputStream stream(juce::File::getCurrentWorkingDirectory().getChildFile(name + ".png"));
  check(stream.openedOk() && juce::PNGImageFormat().writeImageToStream(
        view.createComponentSnapshot(view.getLocalBounds()), stream), "capture " + name);
}
void run() {
  check(juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getFileName() == "AppData" &&
        juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getParentDirectory().getFileName() == "sandbox",
        "isolated app data");
  auto make = []{
    juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_VST3);
    auto proc = std::make_unique<TONE3000Processor>();
    proc->setPlayConfigDetails(2, 2, 48000, 64);
    proc->prepareToPlay(48000, 64);
    return proc;
  };
  auto attach = [](TONE3000Processor& proc){
    auto editor = std::unique_ptr<juce::AudioProcessorEditor>(proc.createEditor());
    editor->setTopLeftPosition(-15000,-15000);
    editor->addToDesktop(juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
    editor->setVisible(true);
    d::wait(360);
    return editor;
  };
  juce::MemoryBlock state;
  {
    auto proc = make();
    auto editor = attach(*proc);
    auto& root = get<PluginRoot>(*editor);
    auto& prefs = root.services().prefs;
    const auto previous = prefs.getBool(UiPrefs::kShowChainEffects, false);
    prefs.setBool(UiPrefs::kShowChainEffects, false);
    root.openSettings(SettingsScreen::Tab::plugin);
    d::wait(190);
    auto* toggle = d::buttonNamed(root, "Show T3K FX");
    check(toggle != nullptr, "Display setting");
    d::click(root, *toggle);
    for (int n=0; n<50 && !prefs.getBool(UiPrefs::kShowChainEffects,false); ++n) d::wait(20);
    check(prefs.getBool(UiPrefs::kShowChainEffects,false), "preference after posted click");
    root.closeSettings();
    d::wait(470);
    auto checkOffline = [&] {
      if (auto* b = d::buttonNamed(root,"Dismiss")) {
        check(b->findParentComponentOfClass<ConnectionModal>() != nullptr, "offline connection prompt");
        d::click(root,*b);
        d::wait(260);
      }
    };
    for (auto kind : allEffects) {
      checkOffline();
      const auto name = juce::String::fromUTF8(effectTitle(kind));
      d::click(root, get<AddTile>(root));
      checkOffline();
      d::click(root, get<juce::Component>(root, "t3kFx"));
      auto& row = get<juce::Component>(root, "add" + name.removeCharacters(" "));
      if (kind == ChainEffect::delay) snap(*editor, "picker");
      d::click(root, row);
      d::wait(220);
      auto& tile = get<ToneTile>(root);
      check(tile.block().effect == kind, "editor loaded " + name);
      auto blockId = tile.blockId();
      checkOffline();
      d::click(root, tile);
      auto& advanced = get<juce::Component>(root, "fxAdvanced");
      const auto target = [](const EffectControl& c) {
        return c.initial == c.max ? c.min : c.max;
      };
      for (bool page : {false,true}) {
        checkOffline();
        if (page) d::click(root, advanced);
        d::wait(160);
        if (kind == ChainEffect::delay)
          snap(*editor, page ? "advanced" : "basic");
        for (const auto& c : effectControls(kind)) {
          if (c.advanced != page) continue;
          checkOffline();
          auto& widget = get<juce::Component>(root, c.key);
          const auto centre = root.getLocalPoint(&widget, widget.getLocalBounds().getCentre());
          auto ready = [&] {return widget.isEnabled() && root.getComponentAt(centre) == &widget;};
          if (!ready()) {
            snap(*editor, "transition-" + name + "-" + c.key);
            const auto* under = root.getComponentAt(centre);
            std::cout << "transition " << name << " " << c.key << " enabled " << widget.isEnabled()
                      << " top " << (under ? typeid(*under).name() : "none") << std::endl;
            for (int n=0; n<50 && !ready(); ++n) d::wait(20);
            if (!ready()) snap(*editor, "stuck-" + name + "-" + c.key);
          }
          check(ready(), name + " reachable " + c.key);
          if (auto* field = dynamic_cast<SelectField*>(&widget)) {
            d::click(root, *field);
            juce::Button* option = nullptr;
            for (const auto& o : field->options())
              if (o.value == juce::String(int(target(c))))
                option = d::buttonNamed(root.overlayLayer(),o.label);
            check(option != nullptr, name + " option " + c.key);
            d::click(root, *option);
          } else {
            using Key = juce::KeyPress;
            check(widget.keyPressed(Key(target(c)==c.max ? Key::endKey : Key::homeKey)),
                  name + " keyboard " + c.key);
          }
          d::wait(36);
        }
      }
      auto verify = [&](TONE3000Processor& p, juce::String pass) {
        auto slot = p.getChainState(-1)["chain"][0];
        check(slot["kind"].toString()=="effect" && slot["effect"].toString()==effectToString(kind)
              && slot["blockId"].toString()==juce::String(blockId), name+" "+pass);
        for (const auto& c : effectControls(kind)) {
          auto value = slot["params"][c.key];
          check(!value.isVoid() && std::abs(float(value) - target(c)) < 0.001f,
                name + " " + pass + " " + c.key + " " + value.toString());
        }
      };
      verify(*proc,"set");
      proc->getStateInformation(state);
      auto next = make();
      next->setStateInformation(state.getData(),int(state.getSize()));
      verify(*next,"restored");
      if (kind == ChainEffect::delay) {
        auto after = attach(*next);
        auto& nextRoot = get<PluginRoot>(*after);
        check(get<ToneTile>(nextRoot).block().effect == kind, "second editor sees delay tile");
        snap(*after, "reopen");
      }
      next->releaseResources();
      root.services().chain.removeBlock(blockId);
      d::wait(360);
    }
    prefs.setBool(UiPrefs::kShowChainEffects, previous);
    editor.reset();
    proc->releaseResources();
  }
}
}
int main() {
  juce::ScopedJuceInitialiser_GUI gui;
  try { run(); } catch(const std::exception& e) {std::cerr << "FAIL " << e.what() << std::endl;return 1;}
  std::cout << "All twelve passed" << std::endl;
}
