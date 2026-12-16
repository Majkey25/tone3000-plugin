#include "TunerView.h"

#include "core/AlphaTween.h"
#include "core/Design.h"
#include "core/Fonts.h"
#include "core/Pitch.h"
#include "core/Theme.h"
#include "core/Help.h"
#include "widgets/Accessible.h"

namespace t3k::ui {

namespace {
// Bar colours from the centre outward.
const juce::Colour kSideColours[pitch::kBarsPerSide] = {theme::kBrandBlue, theme::kBrandYellow, theme::kBrandYellow,
                                                        theme::kBrandRed,  theme::kBrandRed,    theme::kBrandRed};
constexpr int kBarsW = pitch::kBarsPerSide * TunerView::kBarW + (pitch::kBarsPerSide - 1) * TunerView::kBarGap;
constexpr int kRowW = 2 * kBarsW + 2 * TunerView::kSideGap + TunerView::kCentreW;
constexpr int kColumnH = 2 * TunerView::kTriangleH + 2 * TunerView::kCentreGap + static_cast<int>(TunerView::kNotePx);
// Accidental: 0.35em hung off the letter's right edge, 0.05em down.
constexpr float kAccidentalEm = 0.35f, kAccidentalTopEm = 0.05f;
// Frequency line: 13px mono pulled 6px up into the letter's descender space.
constexpr float kSubPx = 13;
constexpr int kSubLift = 6;
constexpr int kTriangleFadeMs = 90;
// Lucide Minus, which the icon set here does not carry.
constexpr const char* kMinusSvg =
    R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="#ffffff" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M5 12h14"/></svg>)svg";

juce::String referenceLabel(int hz) { return "A4 = " + juce::String(hz) + " Hz"; }
juce::String referenceSpoken(int hz) { return "Tuning reference " + juce::String(hz) + " hertz"; }

// Bars lit per side: flat lights the left, sharp the right, in tune both blues.
struct Lit {
  int left = 0, right = 0;
};
Lit litFor(const TunerFeed::State& s) {
  if (!s.hasSignal) return {};
  const float absCents = std::abs(s.cents);
  if (absCents <= pitch::kInTuneCents) return {1, 1};
  const int n = pitch::litCount(absCents);
  return s.cents < 0 ? Lit{n, 0} : Lit{0, n};
}

// "329.6 Hz +12¢", the line under the letter.
juce::String subText(const TunerFeed::State& s) {
  const int cents = juce::roundToInt(s.cents);
  return juce::String(s.frequency, 1) + " Hz " + (cents >= 0 ? "+" : "") + juce::String(cents) +
         juce::String::fromUTF8("\xc2\xa2");
}
}  // namespace

// 61×53 BRAND_BLUE triangle, faded in/out over 90ms like the web's opacity
// transition.
class TunerView::Triangle : public juce::Component {
public:
  explicit Triangle(bool pointsUp) : up_(pointsUp) {
    setInterceptsMouseClicks(false, false);
    tween_.snap(0);
  }
  void setLit(bool lit) {
    if (lit == lit_) return;
    lit_ = lit;
    tween_.animateTo(lit ? 1.0f : 0.0f, kTriangleFadeMs);
  }
  void paint(juce::Graphics& g) override {
    const auto b = getLocalBounds().toFloat();
    juce::Path p;
    if (up_) {
      p.addTriangle(b.getCentreX(), b.getY(), b.getRight(), b.getBottom(), b.getX(), b.getBottom());
    } else {
      p.addTriangle(b.getX(), b.getY(), b.getRight(), b.getY(), b.getCentreX(), b.getBottom());
    }
    g.setColour(theme::kBrandBlue);
    g.fillPath(p);
  }

private:
  bool up_, lit_ = false;
  AlphaTween tween_{*this};
};

TunerView::TunerView(Services& services)
    : backend_(services.backend),
      prefs_(services.prefs),
      feed_(services.backend, services.clock, pitch::parseReferenceHz(services.prefs.get(kReferencePref))),
      lower_(kMinusSvg, kCloseBox, kCloseGlyph),
      up_(std::make_unique<Triangle>(true)), down_(std::make_unique<Triangle>(false)) {
  setOpaque(true);
  // A Tab stop for screen readers; a click never focuses it, so the host's
  // keys keep working. No help text: the hint bar shows nothing here.
  setWantsKeyboardFocus(true);
  setMouseClickGrabsKeyboardFocus(false);
  setTitle("Tuner reading");
  close_.setName("Close tuner");
  close_.onClick = [this] {
    if (onClose) onClose();
  };
  addAndMakeVisible(close_);
  mute_.onClick = [this] {
    setMuted(!muted_);
    prefs_.setBool(UiPrefs::kTunerMuted, muted_);
  };
  addAndMakeVisible(mute_);
  setMuted(prefs_.getBool(UiPrefs::kTunerMuted, false));
  lower_.setName("Lower tuning reference");
  lower_.onClick = [this] { stepReference(-1); };
  raise_.setName("Raise tuning reference");
  raise_.onClick = [this] { stepReference(1); };
  reset_.setName("Reset tuning reference to " + juce::String(pitch::kReferenceDefaultHz) + " hertz");
  reset_.onClick = [this] { commitReference(pitch::kReferenceDefaultHz); };
  addChildComponent(lower_);
  addChildComponent(raise_);
  addChildComponent(reset_);
  addAndMakeVisible(*up_);
  addAndMakeVisible(*down_);
  feed_.onChange = [this] { feedChanged(); };
  feedChanged();
  applyReference(referenceHz());
  prefs_.addListener(this);
}

TunerView::~TunerView() { prefs_.removeListener(this); }

// Settings toggling Advanced Tools, or another editor moving the reference.
void TunerView::prefChanged(const juce::String& key) {
  if (key == kReferencePref || key == UiPrefs::kAdvancedTools)
    applyReference(pitch::parseReferenceHz(prefs_.get(kReferencePref)));
}

bool TunerView::referenceAdjustable() const { return prefs_.getBool(UiPrefs::kAdvancedTools, false); }

void TunerView::applyReference(int hz) {
  feed_.setReferenceHz(hz);
  // A button hidden or disabled while focused hands the keyboard to its
  // parent (juce::Component), which is the reading.
  const bool adjustable = referenceAdjustable();
  lower_.setVisible(adjustable);
  raise_.setVisible(adjustable);
  reset_.setVisible(referenceMoved());
  lower_.setEnabled(referenceHz() > pitch::kReferenceMinHz);
  raise_.setEnabled(referenceHz() < pitch::kReferenceMaxHz);
  layoutReference();
}

void TunerView::commitReference(int hz) {
  hz = pitch::clampReferenceHz(hz);
  if (hz == referenceHz()) return;
  applyReference(hz);
  // The default is no key at all, as on a machine that never moved it.
  if (hz == pitch::kReferenceDefaultHz) prefs_.remove(kReferencePref);
  else prefs_.set(kReferencePref, juce::String(hz));
  a11y::valueChanged(*this);
  help::announce(referenceSpoken(hz));
}

void TunerView::stepReference(int delta) {
  const int next = pitch::clampReferenceHz(referenceHz() + delta);
  if (next != referenceHz()) commitReference(next);
  else help::announce(referenceSpoken(next) + (delta < 0 ? ", lowest" : ", highest"));
}

// Left to right from the margin: lower, label, raise, reset, each only while
// it shows, so a moved reference without Advanced Tools is label + reset.
void TunerView::layoutReference() {
  const auto before = referenceBox_;
  const int y = getLocalBounds().getY() + kCloseTop;
  int x = getLocalBounds().getX() + kReferenceLeft;
  auto place = [&](IconButton& button) {
    if (!button.isVisible()) return;
    button.setBounds(x, y, kCloseBox, kCloseBox);
    x += kCloseBox + kMuteGap;
  };
  place(lower_);
  referenceBox_ = {};
  if (referenceAdjustable() || referenceMoved()) {
    referenceBox_ = {x, y, kReferenceLabelW, kCloseBox};
    x += kReferenceLabelW + kMuteGap;
  }
  place(raise_);
  place(reset_);
  repaint(before.getUnion(referenceBox_));
}

void TunerView::setMuted(bool muted) {
  muted_ = muted;
  backend_.setTunerMuted(muted);
  mute_.setIcon(muted ? Icon::VolumeX : Icon::Volume2);
  mute_.setName(muted ? "Unmute output" : "Mute output");
}

// The feed notifies on every smoothed-cents change, most of which move
// nothing visible; only the parts whose drawn state changed get dirtied,
// never the whole takeover.
void TunerView::feedChanged() {
  const auto& s = feed_.state();
  if (hasKeyboardFocus(false) && s.hasSignal && !announcedSignal_) {
    announcedSignal_ = true;
    a11y::valueChanged(*this);
    help::announce(accessibleReading());
  }
  const bool inTune = s.hasSignal && std::abs(s.cents) <= pitch::kInTuneCents;
  const bool flat = s.hasSignal && s.cents < -pitch::kInTuneCents;
  const bool sharp = s.hasSignal && s.cents > pitch::kInTuneCents;
  // Top triangle points down: "tune down" when sharp; bottom points up when flat.
  down_->setLit(inTune || sharp);
  up_->setLit(inTune || flat);

  const auto lit = litFor(s);
  if (lit.left != shownLeftLit_) {
    shownLeftLit_ = lit.left;
    repaint(leftRow_);
  }
  if (lit.right != shownRightLit_) {
    shownRightLit_ = lit.right;
    repaint(rightRow_);
  }
  const auto readout = s.hasSignal ? s.note + "\n" + subText(s) : juce::String();
  if (readout != shownReadout_) {
    shownReadout_ = readout;
    repaint(readoutArea());
  }
}

// The note box plus where its text spills: the accidental hangs off the
// letter's right edge and the frequency line runs below the box.
juce::Rectangle<int> TunerView::readoutArea() const {
  return noteBox_.expanded(kCentreW / 2, 0).withHeight(noteBox_.getHeight() + 2 * static_cast<int>(kSubPx));
}

void TunerView::resized() {
  const auto area = getLocalBounds();
  close_.setBounds(area.getRight() - kCloseRight - kCloseBox, area.getY() + kCloseTop, kCloseBox, kCloseBox);
  mute_.setBounds(close_.getX() - kMuteGap - kCloseBox, close_.getY(), kCloseBox, kCloseBox);
  layoutReference();

  const int x0 = area.getX() + (area.getWidth() - kRowW) / 2;
  const int y0 = area.getY() + (area.getHeight() - kColumnH) / 2;
  const int barY = y0 + design::snap((kColumnH - kBarH) / 2.0f);
  leftRow_ = {x0, barY, kBarsW, kBarH};
  rightRow_ = {x0 + kRowW - kBarsW, barY, kBarsW, kBarH};

  const int colX = x0 + kBarsW + kSideGap;
  const int triX = colX + (kCentreW - kTriangleW) / 2;
  down_->setBounds(triX, y0, kTriangleW, kTriangleH);
  noteBox_ = {colX, y0 + kTriangleH + kCentreGap, kCentreW, static_cast<int>(kNotePx)};
  up_->setBounds(triX, noteBox_.getBottom() + kCentreGap, kTriangleW, kTriangleH);
}

void TunerView::paint(juce::Graphics& g) {
  g.fillAll(theme::kBlack);
  const auto& s = feed_.state();
  const auto lit = litFor(s);
  const auto clip = g.getClipBounds();
  if (clip.intersects(leftRow_)) paintBars(g, Side::left, leftRow_, lit.left);
  if (clip.intersects(rightRow_)) paintBars(g, Side::right, rightRow_, lit.right);
  if (s.hasSignal && clip.intersects(readoutArea())) paintReadout(g, noteBox_);
  if (clip.intersects(referenceBox_)) paintReference(g);
}

// "A4 = 440 Hz" centred in its box on the buttons' row: GRAY at concert
// pitch, BRAND_YELLOW (the armed colour) once moved.
void TunerView::paintReference(juce::Graphics& g) const {
  const auto text = referenceLabel(referenceHz());
  const auto font = Fonts::mono(kReferencePx);
  const int lineH = Fonts::normalLineHeight(font);
  const float top = static_cast<float>(referenceBox_.getY() + (referenceBox_.getHeight() - lineH) / 2);
  juce::GlyphArrangement glyphs;
  glyphs.addLineOfText(font, text, static_cast<float>(referenceBox_.getCentreX()) - Fonts::width(font, text) / 2,
                       top + Fonts::cssBaseline(font, static_cast<float>(lineH)));
  g.setColour(referenceMoved() ? theme::kBrandYellow : theme::kGray);
  glyphs.draw(g);
}

void TunerView::paintBars(juce::Graphics& g, Side side, juce::Rectangle<int> row, int litCount) const {
  for (int slot = 0; slot < pitch::kBarsPerSide; ++slot) {
    // Bars run outermost → innermost on the left, mirrored on the right.
    const int index = side == Side::left ? pitch::kBarsPerSide - 1 - slot : slot;
    const auto b = juce::Rectangle<int>(row.getX() + slot * (kBarW + kBarGap), row.getY(), kBarW, kBarH).toFloat();
    // The short edge faces the centre so both sides recede toward the note.
    const float outerX = side == Side::left ? b.getX() : b.getRight();
    const float innerX = side == Side::left ? b.getRight() : b.getX();
    juce::Path p;
    p.startNewSubPath(outerX, b.getY());
    p.lineTo(innerX, b.getY() + b.getHeight() * kTaperTop);
    p.lineTo(innerX, b.getY() + b.getHeight() * kTaperBottom);
    p.lineTo(outerX, b.getBottom());
    p.closeSubPath();
    g.setColour(index < litCount ? kSideColours[index] : theme::kSurfaceRaised);
    g.fillPath(p);
  }
}

void TunerView::paintReadout(juce::Graphics& g, juce::Rectangle<int> box) const {
  const auto& s = feed_.state();
  const auto letterFont = Fonts::sans(kNotePx, true);
  const auto letter = s.note.substring(0, 1);
  const auto accidental = s.note.substring(1);
  const float letterW = Fonts::width(letterFont, letter);
  const float letterX = box.getCentreX() - letterW / 2;
  const float top = static_cast<float>(box.getY());

  g.setColour(theme::kWhite);
  juce::GlyphArrangement glyphs;
  glyphs.addLineOfText(letterFont, letter, letterX, top + Fonts::cssBaseline(letterFont, kNotePx));
  if (accidental.isNotEmpty()) {
    const float accPx = kNotePx * kAccidentalEm;
    const auto accFont = Fonts::sans(accPx, true);
    glyphs.addLineOfText(accFont, accidental, letterX + letterW,
                         top + kNotePx * kAccidentalTopEm + Fonts::cssBaseline(accFont, accPx));
  }
  glyphs.draw(g);

  // Frequency and cents, centred under the letter.
  const auto sub = subText(s);
  const auto subFont = Fonts::mono(kSubPx);
  const float subTop = static_cast<float>(box.getBottom() - kSubLift);
  const float subBaseline = subTop + Fonts::cssBaseline(subFont, static_cast<float>(Fonts::normalLineHeight(subFont)));
  juce::GlyphArrangement subGlyphs;
  subGlyphs.addLineOfText(subFont, sub, box.getCentreX() - Fonts::width(subFont, sub) / 2, subBaseline);
  g.setColour(theme::kGray);
  subGlyphs.draw(g);
}

juce::String TunerView::accessibleReading() const {
  const auto& s = feed_.state();
  // Only a moved reference is read out: at concert pitch nothing is added.
  const auto reference = referenceMoved() ? referenceSpoken(referenceHz()) : juce::String();
  if (!s.hasSignal) return "No signal. Play one note." + (reference.isEmpty() ? reference : " " + reference + ".");
  const auto note = pitch::fromFrequency(s.frequency, referenceHz());
  const int cents = juce::roundToInt(std::abs(s.cents));
  const auto direction = std::abs(s.cents) <= pitch::kInTuneCents ? juce::String("in tune")
      : juce::String(cents) + (s.cents < 0 ? " cents flat, tune up" : " cents sharp, tune down");
  return s.note.replace(juce::String::fromUTF8("\xe2\x99\xaf"), " sharp") + " " + juce::String(note.octave)
      + ", " + juce::String(s.frequency, 1) + " hertz, " + direction
      + (reference.isEmpty() ? reference : ", " + reference.toLowerCase());
}
void TunerView::focusGained(FocusChangeType) {
  if (!announcedSignal_) {
    help::announce(accessibleReading());
    announcedSignal_ = feed_.state().hasSignal;
  }
}
bool TunerView::keyPressed(const juce::KeyPress& key) {
  if (key == juce::KeyPress::escapeKey) { if (onClose) onClose(); return true; }
  if (key == juce::KeyPress::returnKey || key.getTextCharacter() == 'r' || key.getTextCharacter() == 'R') {
    help::announce(accessibleReading()); return true;
  }
  // Without Advanced Tools the arrows stay the host's, as they always were.
  if (referenceAdjustable() && (key == juce::KeyPress::upKey || key == juce::KeyPress::downKey)) {
    stepReference(key == juce::KeyPress::upKey ? 1 : -1); return true;
  }
  if (referenceMoved() && (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)) {
    commitReference(pitch::kReferenceDefaultHz); return true;
  }
  return false;
}
std::unique_ptr<juce::AccessibilityHandler> TunerView::createAccessibilityHandler() {
  a11y::Spec spec;
  spec.role = juce::AccessibilityRole::staticText;
  spec.value = [this] { return accessibleReading(); };
  // Spoken only: the keys.
  spec.help = [this] {
    juce::String keys = "Play one note. Enter or R repeats the reading.";
    if (referenceAdjustable()) keys << " Up and Down move the tuning reference.";
    if (referenceMoved()) keys << " Delete resets the tuning reference.";
    return keys + " Escape closes the tuner.";
  };
  return a11y::handler(*this, std::move(spec));
}

}  // namespace t3k::ui
