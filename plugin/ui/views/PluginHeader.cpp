#include "PluginHeader.h"

#include "OutputMonitor.h"
#include "core/Brand.h"
#include "core/CustomIcons.h"
#include "core/Design.h"
#include "core/Help.h"
#include "core/Paint.h"
#include "core/Theme.h"
#include "widgets/Clickable.h"

namespace t3k::ui {

namespace {
constexpr int kPadX = 24;
constexpr int kGroupGap = 40;  // between header items
constexpr int kPairGap = 16;   // tight pairs (undo/redo)
constexpr int kLogoWidth = 160;
constexpr int kLogoHeight = 24;  // 160 * 32 / 210, rounded like the browser
}  // namespace

// The wordmark links to tone3000.com.
class PluginHeader::LogoLink : public Clickable {
public:
  LogoLink() : Clickable({}) {
    setTitle("TONE3000");  // tone3000.com, to a screen reader
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    onClick = [] { juce::URL("https://www.tone3000.com").launchInDefaultBrowser(); };
  }
  void paintButton(juce::Graphics& g, bool, bool) override {
    Brand::drawLogo(g, getLocalBounds().toFloat());
  }
};

// While bypassed, use the logo's space for a persistent way back. A separate
// button keeps the link and the audio action out of each other's click path.
class PluginHeader::RestoreRig : public Clickable, private UiClock::Listener {
public:
  RestoreRig(Services& services, OutputMonitor& monitor, LogoLink& logo)
      : Clickable("Restore rig"), services_(services), monitor_(monitor), logo_(logo) {
    setTitle("Rig bypassed. Restore rig");
    setHelpText(design::kIos ? "Return to the processed sound."
                             : "Return to the processed sound with Enter or Shift+F9.");
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    setExplicitFocusOrder(1);
    onClick = [this] {
      if (!monitor_.isBypassed()) return;
      monitor_.setBypassed(false);
      tick();
      services_.toast.show("Rig restored");
    };
    services_.clock.addListener(this);
    tick();
  }

  ~RestoreRig() override { services_.clock.removeListener(this); }

  void paintButton(juce::Graphics& g, bool hover, bool down) override {
    const auto box = getLocalBounds();
    const bool lit = hover || down || hasKeyboardFocus(false);
    paint::fill(g, box.toFloat(), 6, lit ? theme::kHighlight : theme::kSurface);
    paint::border(g, box.toFloat(), 6, lit ? theme::kWhite : theme::kBrandYellow);
    paint::text(g, "Rig bypassed", box.withTrimmedTop(4).withHeight(19),
                Fonts::sans(14, true), theme::kBrandYellow, juce::Justification::centred);
    paint::text(g, design::kIos ? "Restore rig" : "Restore (Shift+F9)", box.withTrimmedTop(23).withHeight(16),
                Fonts::sans(12), theme::kWhite, juce::Justification::centred);
  }

private:
  void tick() override {
    const bool bypass = monitor_.isBypassed();
    if (bypass == isVisible()) return;
    auto& outgoing = bypass ? static_cast<juce::Component&>(logo_) : *this;
    auto& incoming = bypass ? static_cast<juce::Component&>(*this) : logo_;
    incoming.setVisible(true);
    if (outgoing.hasKeyboardFocus(false) && incoming.isShowing())
      incoming.grabKeyboardFocus();
    outgoing.setVisible(false);
  }

  Services& services_;
  OutputMonitor& monitor_;
  LogoLink& logo_;
};

PluginHeader::PluginHeader(Services& services)
    : services_(services),
      logo_(std::make_unique<LogoLink>()),
      presetBar_(services),
      tuner_(custom_icons::kTuningFork, 28, 18) {
  addAndMakeVisible(*logo_);
  if (auto* monitor = services.backend.standaloneMonitor()) {
    restoreRig_ = std::make_unique<RestoreRig>(services, *monitor, *logo_);
    addChildComponent(*restoreRig_);
  }
  addAndMakeVisible(presetBar_);

  stereo_.onToggle = [this](bool stereo) {
    if (onStereoToggle) onStereoToggle(stereo);
  };
  tools_.addAndMakeVisible(stereo_);

  tuner_.setHelpText(help::text(help::Key::tuner));
  tuner_.setFillWhenActive(true);
  tuner_.onClick = [this] {
    if (onToggleTuner) onToggleTuner(!tunerShown_);
  };
  tools_.addAndMakeVisible(tuner_);

  undo_.setHelpText(help::text(help::Key::undo));
  undo_.onClick = [this] {
    if (onUndo) onUndo();
  };
  redo_.setHelpText(help::text(help::Key::redo));
  redo_.onClick = [this] {
    if (onRedo) onRedo();
  };
  tools_.addAndMakeVisible(undo_);
  tools_.addAndMakeVisible(redo_);

  account_.onOpenSettings = [this] {
    if (onOpenSettings) onOpenSettings();
  };
  account_.onLogin = [this] {
    if (onLogin) onLogin();
  };
  account_.onLogout = [this] {
    if (onLogout) onLogout();
  };
  tools_.addAndMakeVisible(account_);
  addAndMakeVisible(tools_);

  // Left to right, as the bar reads (JUCE would sort by top edge first).
  logo_->setExplicitFocusOrder(1);
  presetBar_.setExplicitFocusOrder(2);
  tools_.setExplicitFocusOrder(3);
  int order = 1;
  for (juce::Component* c : std::initializer_list<juce::Component*>{&stereo_, &tuner_, &undo_, &redo_, &account_})
    c->setExplicitFocusOrder(order++);

  services_.chain.addListener(this);
  services_.session.addListener(this);
  sessionChanged();
  chainChanged(services_.chain.state());
  setTunerShown(false);
  setSize(design::kWidth, kHeight);
}

PluginHeader::~PluginHeader() {
  services_.session.removeListener(this);
  services_.chain.removeListener(this);
}

void PluginHeader::sessionChanged() {
  const auto& session = services_.session;
  account_.setAuthenticated(session.authenticated());
  const auto user = session.user();
  account_.setDisplayName(user ? user->name() : juce::String());
  const auto url = user ? user->avatarUrl : juce::String();
  if (url == avatarUrl_ && (url.isNotEmpty() || !session.authenticated())) return;
  avatarUrl_ = url;
  account_.setAvatar(services_.images, url);
}

void PluginHeader::setTunerShown(bool shown) {
  tunerShown_ = shown;
  // Lit + HIGHLIGHT fill while the tuner is up; the icon itself stays white.
  tuner_.setActive(true);
  tuner_.setFillWhenActive(shown);
}

void PluginHeader::chainChanged(const ChainState& state) {
  undo_.setEnabled(state.canUndo);
  redo_.setEnabled(state.canRedo);
  stereo_.setStereoEnabled(state.stereoEnabled);
}

void PluginHeader::paint(juce::Graphics& g) {
  g.fillAll(theme::kBlack);
  paint::hairlineH(g, 0, static_cast<float>(getWidth()), static_cast<float>(getHeight() - 1),
                   theme::kBorder);
}

void PluginHeader::resized() {
  // The 1px bottom border is inside the 64px box; items centre in the 63px
  // content row like the flex container did.
  auto area = getLocalBounds().withTrimmedBottom(1).reduced(kPadX, 0);
  // 31.5 in the browser; rounding up puts even-height boxes where the
  // browser's anti-aliased edges land.
  const int cy = (area.getHeight() + 1) / 2;
  auto place = [&](juce::Component& c, int right) {
    c.setBounds(right - c.getWidth(), cy - c.getHeight() / 2, c.getWidth(), c.getHeight());
    return c.getX();
  };

  logo_->setBounds(area.getX(), cy - kLogoHeight / 2, kLogoWidth, kLogoHeight);
  if (restoreRig_) restoreRig_->setBounds(logo_->getBounds().withSizeKeepingCentre(kLogoWidth, 44));
  tools_.setBounds(getLocalBounds());  // placed in header coordinates, then fitted

  // Right group, laid out from the right edge: account · undo/redo · tuner ·
  // stereo · presets, 40px apart (16px inside the undo/redo pair).
  int x = place(account_, area.getRight()) - kGroupGap;
  x = place(redo_, x) - kPairGap;
  x = place(undo_, x) - kGroupGap;
  x = place(tuner_, x) - kGroupGap;
  x = place(stereo_, x) - kGroupGap;
  tools_.fitToChildren();
  place(presetBar_, x);
}

}  // namespace t3k::ui
