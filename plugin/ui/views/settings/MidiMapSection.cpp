#include "MidiMapSection.h"

#include <cmath>

#include "core/Fonts.h"
#include "core/Help.h"
#include "core/MidiCatalog.h"
#include "core/Paint.h"
#include "core/Theme.h"
#include "widgets/AccessibleGroup.h"
#include "widgets/IconButton.h"
#include "widgets/TextField.h"

namespace t3k::ui {

namespace {
constexpr float kListenPulseMs = 1200;
constexpr float kListenDimAlpha = 0.45f;
constexpr int kListenDot = 7, kListenGap = 8;
constexpr int kCcFieldWidth = 54;

const juce::String kEmptyCopy =
    "No mappings yet. Choose a control, then move it on your MIDI device or type its CC number.";
const juce::String kExpressionHelp =
    "Assign the same CC to several controls to move them together. Min and Max limit each control's travel. "
    "Reverse swaps the pedal direction. Pickup waits until the pedal reaches the current setting.";
const juce::String kPresetsCaption =
    "Map Previous / Next Preset to step through presets from CC or note buttons. Program change messages also "
    "switch presets directly; each preset shows its PC number in the preset browser.";

int lineHeight(float px) { return Fonts::normalLineHeight(px); }
int monoLineHeight(float px) { return Fonts::normalLineHeight(Fonts::mono(px)); }

// A target's display name (its id when the catalog has none).
juce::String targetName(const juce::String& targetId) {
  if (const auto* target = midi::targetById(targetId)) return target->name;
  return targetId;
}

// Spoken context: the painted middle dot reads as a comma.
juce::String spokenContext(const juce::String& context) {
  return context.replace(juce::String::fromUTF8(" \xc2\xb7 "), ", ");
}
}  // namespace

// Row
// One list row: the target cell (name over its context) on the left; derived
// rows add their right-hand controls. Non-first rows draw a hairline on top.
// Screen readers: a group named after the target, holding the row's controls.
class MidiMapSection::Row : public juce::Component {
public:
  Row(juce::String targetId, juce::String context)
      : targetId_(std::move(targetId)), title_(targetName(targetId_)), context_(std::move(context)) {
    a11y::makeGroup(*this, title_);
  }

  std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override {
    return a11y::groupHandler(*this);
  }

  const juce::String& targetId() const { return targetId_; }
  const juce::String& targetTitle() const { return title_; }
  const juce::String& context() const { return context_; }
  void setFirst(bool first) { first_ = first; }

  // Two lines: title and subtitle.
  static int targetCellHeight() { return lineHeight(kTitlePx) + kSubtitleGap + lineHeight(kSubtitlePx); }
  // The row's content height (flex align center) before padding.
  virtual int contentHeight() const { return juce::jmax(targetCellHeight(), kIconButton); }
  virtual int extraHeight() const { return 0; }
  int height() const { return 2 * kRowPadY + contentHeight() + extraHeight() + (first_ ? 0 : 1); }

  void paint(juce::Graphics& g) override {
    if (!first_) {
      g.setColour(theme::kBorder);
      g.fillRect(0, 0, getWidth(), 1);
    }
    const auto cell = targetCell();
    const float top = static_cast<float>(cell.getY());
    paint::cssLine(g, title_, static_cast<float>(cell.getX()), top, static_cast<float>(lineHeight(kTitlePx)),
                   static_cast<float>(cell.getWidth()), Fonts::sans(kTitlePx, true), theme::kWhite);
    paint::cssLine(g, context_, static_cast<float>(cell.getX()), top + lineHeight(kTitlePx) + kSubtitleGap,
                   static_cast<float>(lineHeight(kSubtitlePx)), static_cast<float>(cell.getWidth()),
                   Fonts::sans(kSubtitlePx), theme::kSubtle);
  }

protected:
  // Content box: inside the padding and the top hairline.
  juce::Rectangle<int> contentBox() const {
    return getLocalBounds().withTrimmedTop(first_ ? 0 : 1).withTrimmedBottom(extraHeight())
                           .reduced(kRowPadX, kRowPadY);
  }
  // Width taken by the right-hand controls (including the gaps before them).
  virtual int trailingWidth() const = 0;
  juce::Rectangle<int> targetCell() const {
    const auto box = contentBox();
    const int h = targetCellHeight();
    return {box.getX(), box.getY() + (box.getHeight() - h) / 2, box.getWidth() - trailingWidth(), h};
  }

private:
  juce::String targetId_, title_, context_;
  bool first_ = true;
};

// Each destination has its own travel and pickup latch, even for a shared
// pedal. Keep numeric drafts local until Return or blur.
class MidiMapSection::ExpressionControls : public juce::Component {
public:
  using Commit = std::function<void(const MidiMapping&)>;

  ExpressionControls(const MidiMapping& mapping, Commit onCommit) : commit_(std::move(onCommit)) {
    configureField(minimum_, "Min %", true);
    configureField(maximum_, "Max %", false);
    reverse_.setName("Reverse");
    reverse_.setDescription("Swap the heel and toe values");
    pickup_.setName("Pickup");
    pickup_.setDescription("Wait until the pedal reaches the current value");
    reverse_.onChange = [this](bool on) {
      mapping_.reverse = on;
      commit_(mapping_);
    };
    pickup_.onChange = [this](bool on) {
      mapping_.pickup = on;
      commit_(mapping_);
    };
    addAndMakeVisible(reverse_);
    addAndMakeVisible(pickup_);
    sync(mapping);
  }

  void sync(const MidiMapping& mapping) {
    mapping_ = mapping;
    if (!minimum_.hasFocus()) minimum_.setText(percent(mapping.minimum));
    if (!maximum_.hasFocus()) maximum_.setText(percent(mapping.maximum));
    if (reverse_.value() != mapping.reverse) reverse_.setValue(mapping.reverse, false);
    if (pickup_.value() != mapping.pickup) pickup_.setValue(mapping.pickup, false);
  }

  static int height() { return lineHeight(kSmallPx) + 5 + kFieldHeight; }

  void resized() override {
    const auto width = columnWidth();
    const int fieldWidth = juce::jmin(60, width - 6);
    const int y = getHeight() - kFieldHeight;
    minimum_.setBounds((width - fieldWidth) / 2, y, fieldWidth, kFieldHeight);
    maximum_.setBounds(width + minimum_.getX(), y, fieldWidth, kFieldHeight);
    reverse_.setCentrePosition(2 * width + width / 2, y + kFieldHeight / 2);
    pickup_.setCentrePosition(3 * width + width / 2, y + kFieldHeight / 2);
  }

  void paint(juce::Graphics& g) override {
    const auto width = static_cast<float>(columnWidth());
    float x = 0;
    for (const auto* label : {"Min %", "Max %", "Reverse", "Pickup"}) {
      paint::cssLine(g, label, x, 0, static_cast<float>(lineHeight(kSmallPx)), width,
                     Fonts::sans(kSmallPx), theme::kSubtle, juce::Justification::centred);
      x += width;
    }
  }

private:
  static constexpr int kFieldHeight = 28;
  int columnWidth() const { return juce::jmin(84, getWidth() / 4); }
  static juce::String percent(float value) {
    return juce::String(value * 100.0f, 2).trimCharactersAtEnd("0").trimCharactersAtEnd(".");
  }

  void configureField(TextField& field, const juce::String& label, bool minimum) {
    field.setName(label);
    field.setAccessibleLabel(minimum ? "Minimum percent" : "Maximum percent");
    field.setFont(Fonts::mono(kSmallPx));
    field.setCornerRadius(form::kFieldRadius);
    field.setBorder(form::kFieldBorder);
    field.setPadding(4, 3, 3);
    field.setJustification(juce::Justification::centred);
    field.onEnter = field.onBlur = [this, minimum] { commitField(minimum); };
    field.onEscape = [this, minimum] {
      (minimum ? minimum_ : maximum_).setText(percent(minimum ? mapping_.minimum : mapping_.maximum));
    };
    addAndMakeVisible(field);
  }

  void commitField(bool minimum) {
    auto& field = minimum ? minimum_ : maximum_;
    auto& bound = minimum ? mapping_.minimum : mapping_.maximum;
    const auto text = field.text().trim().replaceCharacter(',', '.');
    if (text == percent(bound)) return;
    const float next = text.getFloatValue() / 100.0f;
    const bool validNumber = text.isNotEmpty() && text != "." && text.containsOnly("0123456789.") &&
                             text.indexOfChar('.') == text.lastIndexOfChar('.');
    if (validNumber && next >= 0.0f && next <= 1.0f &&
        (minimum ? next < mapping_.maximum : next > mapping_.minimum)) {
      bound = next;
      commit_(mapping_);
    } else {
      help::announce("Enter 0 to 100 percent, with Min below Max.");
    }
    field.setText(percent(bound));
  }

  MidiMapping mapping_;
  Commit commit_;
  TextField minimum_, maximum_;
  PillToggle reverse_, pickup_;
};

// MappingRow
// Source + behaviour on the right, then the borderless re-learn / remove
// icon buttons (muted at rest, white on hover).
class MidiMapSection::MappingRow : public Row {
public:
  MappingRow(const MidiMapping& mapping, juce::String context, std::function<void()> onRelearn,
             std::function<void()> onRemove, ExpressionControls::Commit onEdit)
      : Row(mapping.targetId, std::move(context)),
        source_(midi::sourceLabel(mapping)),
        relearn_(Icon::RotateCcw, kIconButton, 14),
        remove_(Icon::X, kIconButton, 15) {
    for (auto* b : {&relearn_, &remove_}) {
      b->setActive(false);
      addAndMakeVisible(*b);
    }
    relearn_.setName("Re-learn");
    remove_.setName("Remove");
    // Spoken: which mapping each button acts on, and what it maps from.
    relearn_.setTitle("Re-learn " + targetTitle());
    remove_.setTitle("Remove " + targetTitle());
    relearn_.onClick = std::move(onRelearn);
    remove_.onClick = std::move(onRemove);
    if (onEdit) {
      expression_ = std::make_unique<ExpressionControls>(mapping, std::move(onEdit));
      addAndMakeVisible(*expression_);
    }
    sync(mapping);
  }

  bool matches(const MidiMapping& mapping, const juce::String& context, bool editable) const {
    return source_ == midi::sourceLabel(mapping) && context == Row::context() &&
           editable == (expression_ != nullptr);
  }

  void sync(const MidiMapping& mapping) {
    if (expression_) expression_->sync(mapping);
    behaviour_ = midi::behaviorLabel(mapping);
    const auto spoken = source_ + ", " + behaviour_;
    relearn_.setDescription(spoken);
    remove_.setDescription(spoken);
    auto groupDescription = spokenContext(Row::context());
    setDescription(groupDescription.isNotEmpty() ? groupDescription + ", " + spoken : spoken);
    repaint();
  }

  int contentHeight() const override { return juce::jmax(Row::contentHeight(), sourceCellHeight()); }
  int extraHeight() const override { return expression_ ? 10 + ExpressionControls::height() : 0; }

  void paint(juce::Graphics& g) override {
    Row::paint(g);
    const auto box = contentBox();
    const int w = sourceCellWidth(), h = sourceCellHeight();
    const int x = box.getRight() - iconsWidth() - kRowGap - w;
    const float top = static_cast<float>(box.getY() + (box.getHeight() - h) / 2);
    paint::cssLine(g, source_, static_cast<float>(x), top, static_cast<float>(monoLineHeight(kSourcePx)),
                   static_cast<float>(w), Fonts::mono(kSourcePx), theme::kWhite, juce::Justification::right);
    paint::cssLine(g, behaviour_, static_cast<float>(x), top + monoLineHeight(kSourcePx) + kSubtitleGap,
                   static_cast<float>(lineHeight(kSubtitlePx)), static_cast<float>(w), Fonts::sans(kSubtitlePx),
                   theme::kSubtle, juce::Justification::right);
  }

  void resized() override {
    const auto box = contentBox();
    const int y = box.getY() + (box.getHeight() - kIconButton) / 2;
    remove_.setBounds(box.getRight() - kIconButton, y, kIconButton, kIconButton);
    relearn_.setBounds(remove_.getX() - kIconGap - kIconButton, y, kIconButton, kIconButton);
    if (expression_)
      expression_->setBounds(box.getX(), box.getBottom() + 10, box.getWidth(), ExpressionControls::height());
  }

private:
  static int iconsWidth() { return 2 * kIconButton + kIconGap; }
  int sourceCellWidth() const {
    return juce::roundToInt(juce::jmax(Fonts::width(Fonts::mono(kSourcePx), source_),
                                       Fonts::width(Fonts::sans(kSubtitlePx), behaviour_)));
  }
  static int sourceCellHeight() { return monoLineHeight(kSourcePx) + kSubtitleGap + lineHeight(kSubtitlePx); }
  int trailingWidth() const override { return kRowGap + sourceCellWidth() + kRowGap + iconsWidth(); }

  juce::String source_, behaviour_;
  IconButton relearn_, remove_;
  std::unique_ptr<ExpressionControls> expression_;
};

// LearningRow
// The armed row: a pulsing "● Listening...", a typed-CC field (Enter commits)
// and Cancel.
class MidiMapSection::LearningRow : public Row, private juce::Timer {
public:
  LearningRow(juce::String targetId, juce::String context, std::function<void(const juce::String&)> onDraft,
              std::function<void()> onCommit, std::function<void()> onCancel)
      : Row(std::move(targetId), std::move(context)),
        cancel_("Cancel", FormButton::text(kSmallPx, true, theme::kWhite, 2, 4, juce::Justification::centred)) {
    cc_.setPlaceholder("CC #");
    cc_.setFont(Fonts::mono(kSmallPx));
    cc_.setCornerRadius(form::kFieldRadius);
    cc_.setBorder(form::kFieldBorder);
    cc_.setPadding(4, 6, 6);
    cc_.setJustification(juce::Justification::centred);
    cc_.setName("CC number");
    cc_.onChange = [this, draft = std::move(onDraft)](const juce::String& text) {
      // Digits only, at most three.
      const auto digits = text.retainCharacters("0123456789").substring(0, 3);
      if (digits != text) cc_.setText(digits);
      draft(digits);
    };
    cc_.onEnter = std::move(onCommit);
    cancel_.onClick = std::move(onCancel);
    cancel_.setTitle("Cancel learning " + targetTitle());
    const auto where = spokenContext(Row::context());
    setDescription(where.isNotEmpty() ? where + ", listening for MIDI" : juce::String("Listening for MIDI"));
    cancel_.fitToContent();
    addAndMakeVisible(cc_);
    addAndMakeVisible(cancel_);
    startTimerHz(30);
  }

  int contentHeight() const override { return juce::jmax(Row::contentHeight(), ccFieldHeight()); }

  void paint(juce::Graphics& g) override {
    Row::paint(g);
    const auto box = contentBox();
    const float lineH = static_cast<float>(lineHeight(kSmallPx));
    const int x = cc_.getX() - kRowGap - listeningWidth();
    const float top = static_cast<float>(box.getY()) + (box.getHeight() - lineH) / 2;
    const float alpha = pulseAlpha();
    g.setColour(theme::kBrandYellow.withAlpha(alpha));
    g.fillEllipse(static_cast<float>(x), top + (lineH - kListenDot) / 2, kListenDot, kListenDot);
    paint::cssLine(g, kListening, static_cast<float>(x + kListenDot + kListenGap), top, lineH, 200,
                   Fonts::sans(kSmallPx), theme::kWhite.withAlpha(alpha));
  }

  void resized() override {
    const auto box = contentBox();
    cancel_.setBounds(box.getRight() - cancel_.getWidth(), box.getCentreY() - cancel_.getHeight() / 2,
                      cancel_.getWidth(), cancel_.getHeight());
    const int fieldH = ccFieldHeight();
    cc_.setBounds(cancel_.getX() - kRowGap - kCcFieldWidth, box.getCentreY() - fieldH / 2, kCcFieldWidth, fieldH);
  }

private:
  inline static const juce::String kListening = juce::String::fromUTF8("Listening\xe2\x80\xa6");

  static int ccFieldHeight() { return monoLineHeight(kSmallPx) + 2 * 4 + 2; }
  int listeningWidth() const {
    return kListenDot + kListenGap + juce::roundToInt(Fonts::width(Fonts::sans(kSmallPx), kListening));
  }
  int trailingWidth() const override {
    return kRowGap + listeningWidth() + kRowGap + kCcFieldWidth + kRowGap + cancel_.getWidth();
  }
  // opacity 1 → 0.45 → 1 over 1.2s, ease-in-out.
  float pulseAlpha() const {
    const double t = std::fmod(static_cast<double>(juce::Time::getMillisecondCounter()), kListenPulseMs) /
                     kListenPulseMs;
    const double wave = 0.5 - 0.5 * std::cos(t * juce::MathConstants<double>::twoPi);
    return static_cast<float>(1.0 - (1.0 - kListenDimAlpha) * wave);
  }
  void timerCallback() override { repaint(); }

  TextField cc_;
  FormButton cancel_;
};

// ListCard
// The bordered card of rows (or the italic empty-state note).
class MidiMapSection::ListCard : public FormItem {
public:
  ListCard() : empty_(RichText{}, kSmallPx, theme::kSubtle, juce::Justification::centred, 14.0f / kSmallPx) {
    empty_.setItalicText(kEmptyCopy);
    addChildComponent(empty_);
  }

  void setRows(std::vector<std::unique_ptr<Row>> rows) {
    rows_ = std::move(rows);
    for (size_t i = 0; i < rows_.size(); ++i) {
      rows_[i]->setFirst(i == 0);
      if (rows_[i]->getParentComponent() != this) addAndMakeVisible(*rows_[i]);
    }
    empty_.setVisible(rows_.empty());
    heightChanged();
    // The host only re-lays out when the card's height changes; a learning
    // row committing to a mapping row of the same height still needs the new
    // rows placed, or they sit at 0×0 and the card paints empty.
    resized();
  }

  // Keep the child attached so typing or tabbing between fields survives a
  // store refresh. A row that isn't reused detaches on destruction.
  std::unique_ptr<Row> takeRow(const juce::String& targetId) {
    for (auto it = rows_.begin(); it != rows_.end(); ++it)
      if ((*it)->targetId() == targetId) {
        auto row = std::move(*it);
        rows_.erase(it);
        return row;
      }
    return nullptr;
  }

  float heightFor(float width) const override {
    if (rows_.empty()) return 2 + 2 * kEmptyPad + empty_.heightFor(width - 2 - 2 * kEmptyPad);
    int h = 2;
    for (const auto& row : rows_) h += row->height();
    return static_cast<float>(h);
  }

  void paint(juce::Graphics& g) override {
    paint::border(g, getLocalBounds().toFloat(), form::kCardRadius, form::kFieldBorder);
  }

  void resized() override {
    const auto inner = getLocalBounds().reduced(1);
    if (rows_.empty()) {
      empty_.setBounds(inner.reduced(kEmptyPad));
      return;
    }
    int y = inner.getY();
    for (auto& row : rows_) {
      row->setBounds(inner.getX(), y, inner.getWidth(), row->height());
      y += row->height();
    }
  }

private:
  std::vector<std::unique_ptr<Row>> rows_;
  Paragraph empty_;
};

// MidiMapSection
MidiMapSection::MidiMapSection(Services& services)
    : services_(services),
      list_(std::make_unique<ListCard>()),
      expressionHelp_(kExpressionHelp),
      caption_(kPresetsCaption),
      channel_("MIDI Channel", "Omni listens on every channel.") {
  picker_.setPlaceholder("Choose a control");
  picker_.onChange = [this](const juce::String& targetId) { services_.midiMap.startLearn(targetId); };

  std::vector<SelectField::Option> channels{{"0", "Omni", {}}};
  for (int i = 1; i <= 16; ++i) channels.push_back({juce::String(i), "Channel " + juce::String(i), {}});
  channelSelect_.setOptions(std::move(channels));
  channelSelect_.onChange = [this](const juce::String& v) { services_.midiMap.setChannel(v.getIntValue()); };
  channel_.content().add(channelSelect_);

  add(*list_);
  add(picker_, form::kControlGap);
  add(expressionHelp_, form::kControlGap);
  add(caption_, form::kControlGap);
  add(channel_, form::kSectionGap);

  services_.midiMap.addListener(this);
  services_.chain.addListener(this);
  services_.prefs.addListener(this);
  rebuild();
}

MidiMapSection::~MidiMapSection() {
  services_.prefs.removeListener(this);
  services_.chain.removeListener(this);
  services_.midiMap.removeListener(this);
}

juce::String MidiMapSection::targetContext(const juce::String& targetId) const {
  const auto* target = midi::targetById(targetId);
  if (target == nullptr) return {};
  if (target->blockIndex < 0) return target->group;
  const auto& chain = services_.chain.state();
  const bool stereo = chain.chainRight.has_value();
  // Lanes are only worth naming while two exist.
  const juce::String lane = target->right ? "Chain R" : stereo ? "Chain L" : "Chain";
  const juce::String sep = juce::String::fromUTF8(" \xc2\xb7 ");
  if (target->right && !stereo) return lane + sep + "Stereo off";
  // Positions count along the side's signal path, like the processor's.
  const auto path = chain.pathBlocks(target->right ? ChainSide::right : ChainSide::left);
  const auto index = static_cast<size_t>(target->blockIndex);
  if (index < path.size()) return lane + sep + path[index]->tone.title;
  return lane + sep + "Empty slot";
}

void MidiMapSection::rebuild() {
  const auto& state = services_.midiMap.state();
  if (!state) return;
  const auto& learn = state->learnTargetId;
  const bool advanced = services_.prefs.getBool(UiPrefs::kAdvancedTools, false);

  // The listening row survives a rebuild for the same target (its typed
  // draft with it); a new target starts clean.
  std::unique_ptr<Row> learning = learn.isNotEmpty() ? list_->takeRow(learn) : nullptr;
  if (learning != nullptr && dynamic_cast<LearningRow*>(learning.get()) == nullptr) learning.reset();
  if (learning == nullptr) ccDraft_.clear();
  auto makeLearning = [&](const juce::String& targetId) -> std::unique_ptr<Row> {
    if (learning != nullptr) return std::move(learning);
    return std::make_unique<LearningRow>(
        targetId, targetContext(targetId),
        [this](const juce::String& draft) {
          ccDraft_ = draft;
          armTimeout();
        },
        [this] { defer([this] { commitCc(); }); },
        [this] { defer([this] { services_.midiMap.cancelLearn(); }); });
  };

  std::vector<std::unique_ptr<Row>> rows;
  bool pending = learn.isNotEmpty();
  for (const auto& mapping : state->mappings) {
    if (mapping.targetId == learn) {
      rows.push_back(makeLearning(mapping.targetId));
      pending = false;
    } else {
      const auto id = mapping.targetId;
      const auto context = targetContext(id);
      const auto* target = midi::targetById(id);
      const bool editable = mapping.source == MidiSource::cc && target != nullptr &&
                            target->kind == midi::TargetKind::continuous && (advanced || mapping.hasCustomOptions());
      auto existing = list_->takeRow(id);
      auto* row = dynamic_cast<MappingRow*>(existing.get());
      if (row != nullptr && row->matches(mapping, context, editable)) {
        row->sync(mapping);
        rows.push_back(std::move(existing));
        continue;
      }
      ExpressionControls::Commit onEdit;
      if (editable) {
        onEdit = [this](const MidiMapping& next) {
          defer([this, next] { services_.midiMap.setCcOptions(next); });
        };
      }
      rows.push_back(std::make_unique<MappingRow>(
          mapping, context, [this, id] { defer([this, id] { services_.midiMap.startLearn(id); }); },
          [this, id] { defer([this, id] { services_.midiMap.removeMapping(id); }); }, std::move(onEdit)));
    }
  }
  // A learn armed for a not-yet-mapped target renders as a pending row at
  // the end of the list.
  if (pending) rows.push_back(makeLearning(learn));
  list_->setRows(std::move(rows));

  // Positions include shared head and tail blocks just as in the processor.
  const auto& chain = services_.chain.state();
  const auto leftCount = chain.pathBlocks(ChainSide::left).size();
  const auto rightCount = chain.chainRight ? chain.pathBlocks(ChainSide::right).size() : 0;
  std::vector<SelectField::Option> options;
  for (const auto& target : midi::mappableTargets()) {
    if (target.blockIndex >= 0) {
      if (!advanced && target.kind == midi::TargetKind::continuous) continue;
      if (static_cast<size_t>(target.blockIndex) >= (target.right ? rightCount : leftCount)) continue;
    }
    if (state->mappingFor(target.id) != nullptr) continue;
    options.push_back({target.id, target.name, targetContext(target.id)});
  }
  const bool anyOptions = !options.empty();
  picker_.setOptions(std::move(options));
  picker_.setValue(std::nullopt);
  setShown(picker_, anyOptions);
  setShown(expressionHelp_, advanced);

  channelSelect_.setValue(juce::String(state->channel));
  armTimeout();
  announceChanges(*state);
}

// Only the learn row's pulsing dot and the list itself show these, so they
// are spoken. The first state seen is the starting point, not a change.
void MidiMapSection::announceChanges(const MidiMapState& state) {
  std::map<juce::String, juce::String> sources;
  for (const auto& mapping : state.mappings) sources[mapping.targetId] = midi::sourceLabel(mapping);

  if (seenState_) {
    const auto& learn = state.learnTargetId;
    // A learn that ended with its target (re)mapped: the control was learned.
    bool learned = false;
    if (seenLearn_.isNotEmpty() && learn != seenLearn_) {
      const auto now = sources.find(seenLearn_);
      const auto before = seenSources_.find(seenLearn_);
      if (now != sources.end() && (before == seenSources_.end() || before->second != now->second)) {
        help::announce(targetName(seenLearn_) + " mapped to " + now->second);
        learned = true;
      }
    }
    if (learn.isNotEmpty() && learn != seenLearn_) help::announce("Listening for MIDI. Move a control.");
    else if (learn.isEmpty() && seenLearn_.isNotEmpty() && !learned) help::announce("Stopped listening.");
    for (const auto& seen : seenSources_)
      if (sources.find(seen.first) == sources.end()) help::announce(targetName(seen.first) + " mapping removed");
  }

  seenState_ = true;
  seenLearn_ = state.learnTargetId;
  seenSources_ = std::move(sources);
}

// Learn is armed until hardware answers; give up after a while so an
// unplugged controller doesn't leave the row listening forever. Typing a CC
// number means the user is present, so a draft pauses the timer.
void MidiMapSection::armTimeout() {
  const auto& state = services_.midiMap.state();
  const bool armed = state && state->learnTargetId.isNotEmpty();
  if (!armed || ccDraft_.isNotEmpty()) {
    learnTimeout_.cancel();
    return;
  }
  learnTimeout_.start(kLearnTimeoutMs, [this] { services_.midiMap.cancelLearn(); });
}

// Out-of-range numbers are ignored (digits-only, so 128-999 is the only
// invalid shape).
void MidiMapSection::commitCc() {
  const auto& state = services_.midiMap.state();
  if (!state || ccDraft_.isEmpty()) return;
  const int number = ccDraft_.getIntValue();
  if (number <= 127) services_.midiMap.setCcMapping(state->learnTargetId, number);
}

// The store notifies synchronously, so a change asked for by a row control
// would rebuild the list, and destroy that control, under its own callback.
// Posting the change lets the click or Return finish first; the section may
// have gone by then (Settings closed), so the action is skipped if so.
void MidiMapSection::defer(std::function<void()> action) {
  juce::MessageManager::callAsync(
      [safe = juce::Component::SafePointer<MidiMapSection>(this), run = std::move(action)] {
        if (safe != nullptr) run();
      });
}

}  // namespace t3k::ui
