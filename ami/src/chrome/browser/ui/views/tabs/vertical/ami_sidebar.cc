#include "chrome/browser/ui/views/tabs/vertical/ami_sidebar.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/base64.h"
#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/i18n/case_conversion.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_attributes_entry.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/profiles/profile_window.h"
#include "chrome/browser/profiles/profiles_state.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/chrome_pages.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/singleton_tabs.h"
#include "chrome/browser/ui/tabs/vertical_tab_strip_state_controller.h"
#include "chrome/browser/ui/views/tabs/vertical/ami_google.h"
#include "chrome/browser/ui/views/tabs/vertical/ami_snapshot.h"
#include "chrome/browser/ui/views/toolbar/toolbar_ink_drop_util.h"
#include "chrome/browser/ui/webui/profile_helper.h"
#include "chrome/common/webui_url_constants.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "components/vector_icons/vector_icons.h"
#include "components/constrained_window/constrained_window_views.h"
#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/base/base_window.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/dialog_model.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/events/event.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/font.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/image/image.h"
#include "ui/gfx/image/image_skia_operations.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/controls/button/label_button.h"
#include "ui/views/controls/button/md_text_button.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/menu/menu_runner.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/controls/textfield/textfield_controller.h"
#include "ui/views/layout/box_layout_view.h"
#include "ui/views/style/typography.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"

namespace {

constexpr char16_t kHome[] = u"Гэр";
constexpr char16_t kWork[] = u"Ажил";
constexpr char16_t kNumbered[] = u"Орон зай ";
constexpr char kSpacesPref[] = "ami.spaces";
constexpr int kButtonSize = 28;
constexpr int kPortraitSize = 34;
constexpr SkColor kHues[] = {
    SkColorSetRGB(0x3E, 0xF0, 0xFF), SkColorSetRGB(0xFF, 0xC8, 0x3D),
    SkColorSetRGB(0x6E, 0xE7, 0xA0), SkColorSetRGB(0xFF, 0x9D, 0xB5),
    SkColorSetRGB(0x8F, 0xB4, 0xFF), SkColorSetRGB(0xFF, 0xA8, 0x7A)};
constexpr SkColor kPrivateHue = SkColorSetRGB(0xB9, 0xA5, 0xFF);

enum MenuCommand { kOpenSpace = 1, kDeleteSpace };

struct Space {
  base::FilePath path;
  std::u16string name;
  // Profile folders are numbered in the order they were made, so a space keeps
  // its place and its colour.
  int number = 0;
};

ProfileAttributesStorage& Storage() {
  return g_browser_process->profile_manager()->GetProfileAttributesStorage();
}

int SpaceNumber(const base::FilePath& path) {
  std::string folder = path.BaseName().AsUTF8Unsafe();
  base::ReplaceFirstSubstringAfterOffset(&folder, 0, "Profile ", "");
  int number = 0;
  base::StringToInt(folder, &number);
  return number;
}

std::vector<Space> GetSpaces() {
  std::vector<Space> spaces;
  for (ProfileAttributesEntry* entry : Storage().GetAllProfilesAttributes()) {
    if (entry->IsOmitted()) {
      continue;
    }
    spaces.push_back({entry->GetPath(), entry->GetLocalProfileName(),
                      SpaceNumber(entry->GetPath())});
  }
  std::ranges::sort(spaces, {}, &Space::number);
  return spaces;
}

// A new browser starts with a space for home and one for work. Once the first
// profile has a name of its own this never runs again.
void MakeFirstSpaces() {
  std::vector<ProfileAttributesEntry*> entries =
      Storage().GetAllProfilesAttributes();
  if (entries.size() != 1 || !entries[0]->IsUsingDefaultName()) {
    return;
  }
  entries[0]->SetLocalProfileName(kHome, /*is_default_name=*/false);
  ProfileManager::CreateMultiProfileAsync(kWork, /*icon_index=*/0,
                                          /*is_hidden=*/false,
                                          base::DoNothing());
}

// The window of the other space takes the place of this one.
void OpenSpace(base::WeakPtr<BrowserWindowInterface> from,
               const base::FilePath& path) {
  if (!from || (!from->GetProfile()->IsOffTheRecord() &&
                from->GetProfile()->GetPath() == path)) {
    return;
  }
  std::optional<gfx::Rect> bounds;
  const ui::BaseWindow* window = from->GetWindow();
  if (!window->IsFullscreen() && !window->IsMaximized()) {
    bounds = window->GetBounds();
  }
  profiles::SwitchToProfile(
      path, /*always_create=*/false,
      base::BindOnce(
          [](std::optional<gfx::Rect> bounds, BrowserWindowInterface* to) {
            if (to && bounds && !to->GetWindow()->IsFullscreen()) {
              to->GetWindow()->SetBounds(*bounds);
            }
          },
          bounds));
}

void AddSpace(base::WeakPtr<BrowserWindowInterface> from) {
  CreateAmiSpace(base::BindOnce(
      [](base::WeakPtr<BrowserWindowInterface> from, Profile* profile) {
        if (profile) {
          OpenSpace(from, profile->GetPath());
        }
      },
      from));
}

std::u16string FirstLetter(const std::u16string& name) {
  return base::i18n::ToUpper(name.substr(0, 1));
}

// The Google picture of the space as a circle, or nothing.
// shortcut: it is kept and read with the settings of the browser, fine for a
// few spaces; move it to a file when there are dozens.
gfx::ImageSkia SpacePhoto(const base::FilePath& path, int size) {
  const base::DictValue* look = AmiSpaceLook(path);
  const std::string* photo = look ? look->FindString("photo") : nullptr;
  std::optional<std::vector<uint8_t>> png =
      photo ? base::Base64Decode(*photo) : std::nullopt;
  if (!png) {
    return gfx::ImageSkia();
  }
  const gfx::ImageSkia image =
      gfx::Image::CreateFrom1xPNGBytes(*png).AsImageSkia();
  if (image.isNull()) {
    return gfx::ImageSkia();
  }
  return gfx::ImageSkiaOperations::CreateImageWithRoundRectClip(
      size / 2, gfx::ImageSkiaOperations::CreateResizedImage(
                    image, skia::ImageOperations::RESIZE_BEST,
                    gfx::Size(size, size)));
}

class SidebarButton : public views::LabelButton {
  METADATA_HEADER(SidebarButton, views::LabelButton)

 public:
  SidebarButton(PressedCallback callback,
                const std::u16string& text,
                const std::u16string& tooltip,
                int size = kButtonSize)
      : LabelButton(std::move(callback), text), size_(size) {
    SetTooltipText(tooltip);
    GetViewAccessibility().SetName(tooltip);
    SetHorizontalAlignment(gfx::ALIGN_CENTER);
    SetBorder(nullptr);
    views::HighlightPathGenerator::Install(
        this, std::make_unique<views::RoundRectHighlightPathGenerator>(
                  gfx::Insets(), size == kButtonSize ? 9 : size / 2));
    ConfigureToolbarInkdropForRefresh2023(this, kColorToolbarInkDropHover,
                                          kColorToolbarInkDropRipple);
  }

  void SetIcon(const gfx::VectorIcon& icon, ui::ColorVariant color) {
    SetImageModel(STATE_NORMAL, ui::ImageModel::FromVectorIcon(icon, color, 18));
  }

  // Shows the picture in place of the letter.
  void SetPhoto(const gfx::ImageSkia& photo) {
    if (!photo.isNull()) {
      SetText(std::u16string());
      SetImageModel(STATE_NORMAL, ui::ImageModel::FromImageSkia(photo));
    }
  }

  void set_space(const base::FilePath& space) { space_ = space; }
  const base::FilePath& space() const { return space_; }

  void SetFont(const gfx::FontList& font) { label()->SetFontList(font); }

  // views::LabelButton:
  gfx::Size CalculatePreferredSize(const views::SizeBounds&) const override {
    return gfx::Size(size_, size_);
  }
  gfx::Size GetMinimumSize() const override {
    return gfx::Size(18, size_);
  }

 private:
  const int size_;
  base::FilePath space_;
};

BEGIN_METADATA(SidebarButton)
END_METADATA

// The colour the person picked for a space, else the one its number gives.
int SpaceHueIndex(const base::FilePath& path) {
  const base::DictValue* look = AmiSpaceLook(path);
  const int index =
      look ? look->FindInt("hue").value_or(SpaceNumber(path)) : SpaceNumber(path);
  return std::max(index, 0) % static_cast<int>(std::size(kHues));
}

class SpaceCard : public views::BoxLayoutView, public views::TextfieldController {
  METADATA_HEADER(SpaceCard, views::BoxLayoutView)

 public:
  explicit SpaceCard(BrowserWindowInterface* browser)
      : browser_(browser->GetWeakPtr()), profile_(browser->GetProfile()) {
    SetOrientation(views::BoxLayout::Orientation::kVertical);
    SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kStretch);
    SetBetweenChildSpacing(8);

    std::u16string name;
    for (const Space& space : GetSpaces()) {
      if (space.path == profile_->GetPath()) {
        name = space.name;
      }
    }
    AddWords(u"Нэр");
    name_ = AddChildView(std::make_unique<views::Textfield>());
    name_->SetText(name);
    name_->GetViewAccessibility().SetName(u"Орон зайн нэр");
    name_->SetController(this);

    AddWords(u"Өнгө");
    auto* row = AddChildView(std::make_unique<views::BoxLayoutView>());
    row->SetBetweenChildSpacing(10);
    for (size_t i = 0; i < std::size(kHues); ++i) {
      auto* hue = row->AddChildView(std::make_unique<SidebarButton>(
          base::BindRepeating(&SpaceCard::PickHue, base::Unretained(this),
                              static_cast<int>(i)),
          std::u16string(), kHueNames[i]));
      hue->SetBackground(
          views::CreateRoundedRectBackground(kHues[i], kButtonSize / 2));
      hues_.push_back(hue);
    }
    MarkHue();

    google_ = AddChildView(std::make_unique<views::MdTextButton>(
        base::BindRepeating(&SpaceCard::OpenGoogle, base::Unretained(this)),
        u"Google-ээр нэвтрэх"));
    google_->SetStyle(ui::ButtonStyle::kProminent);
    google_->SetCornerRadius(9);
    google_->SetProperty(views::kMarginsKey, gfx::Insets::TLBR(10, 0, 0, 0));
    google_words_ = AddWords(
        u"Нэг нэвтрэхэд Gmail, YouTube, Drive энэ орон зайд нээгдэнэ. Бусад "
        u"орон зайд өөр бүртгэл ашиглаж болно.");
    AddChildView(std::make_unique<views::MdTextButton>(
                     base::BindRepeating(&SpaceCard::OpenImport,
                                         base::Unretained(this)),
                     u"Хавчуурга оруулах"))
        ->SetCornerRadius(9);

    const base::DictValue* look = AmiSpaceLook(profile_->GetPath());
    if (const std::string* email = look ? look->FindString("email") : nullptr) {
      google_->SetText(u"Google бүртгэлээ нээх");
      google_words_->SetText(base::UTF8ToUTF16(*email) +
                             u" бүртгэлээр нэвтэрсэн.");
    }
  }

  ~SpaceCard() override { name_->SetController(nullptr); }

  views::View* name() { return name_; }

  // views::TextfieldController:
  void ContentsChanged(views::Textfield*, const std::u16string& text) override {
    const std::u16string name(
        base::TrimWhitespace(text, base::TRIM_ALL));
    if (!name.empty()) {
      profiles::UpdateProfileName(profile_, name);
    }
  }

  bool HandleKeyEvent(views::Textfield*, const ui::KeyEvent& event) override {
    if (event.type() != ui::EventType::kKeyPressed ||
        event.key_code() != ui::VKEY_RETURN) {
      return false;
    }
    CloseSoon();
    return true;
  }

 private:
  static constexpr char kGoogleAccount[] = "https://accounts.google.com/";
  static constexpr const char16_t* kHueNames[] = {
      u"Оюу", u"Шар", u"Ногоон", u"Ягаан", u"Цэнхэр", u"Улбар шар"};
  static_assert(std::size(kHueNames) == std::size(kHues));

  // Closing deletes this card, so the button press has to end first.
  void CloseSoon() {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(&views::Widget::Close, GetWidget()->GetWeakPtr()));
  }

  views::Label* AddWords(const std::u16string& text) {
    auto* words = AddChildView(std::make_unique<views::Label>(
        text, views::style::CONTEXT_LABEL, views::style::STYLE_SECONDARY));
    words->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    words->SetMultiLine(true);
    return words;
  }

  void MarkHue() {
    const int picked = SpaceHueIndex(profile_->GetPath());
    for (int i = 0; i < static_cast<int>(hues_.size()); ++i) {
      if (i == picked) {
        hues_[i]->SetIcon(kCheckIcon, SK_ColorBLACK);
      } else {
        hues_[i]->SetImageModel(views::Button::STATE_NORMAL, ui::ImageModel());
      }
    }
  }

  void PickHue(int index) {
    SetAmiSpaceLook(profile_->GetPath(), "hue", base::Value(index));
    MarkHue();
    for (BrowserWindowInterface* browser : GetAllBrowserWindowInterfaces()) {
      if (browser->GetProfile() != profile_ || !browser->GetWindow()) {
        continue;
      }
      if (auto* widget = views::Widget::GetWidgetForNativeWindow(
              browser->GetWindow()->GetNativeWindow())) {
        widget->ThemeChanged();
      }
    }
  }

  void OpenGoogle() {
    if (browser_) {
      ShowSingletonTab(browser_.get(), GURL(kGoogleAccount));
    }
    CloseSoon();
  }

  void OpenImport() {
    if (browser_) {
      chrome::ShowSettingsSubPage(browser_.get(), chrome::kImportDataSubPage);
    }
    CloseSoon();
  }

  const base::WeakPtr<BrowserWindowInterface> browser_;
  const raw_ptr<Profile> profile_;
  raw_ptr<views::Textfield> name_ = nullptr;
  raw_ptr<views::MdTextButton> google_ = nullptr;
  raw_ptr<views::Label> google_words_ = nullptr;
  std::vector<raw_ptr<SidebarButton>> hues_;
};

BEGIN_METADATA(SpaceCard)
END_METADATA

}  // namespace

const base::DictValue* AmiSpaceLook(const base::FilePath& path) {
  return g_browser_process->local_state()
      ->GetDict(kSpacesPref)
      .FindDict(path.BaseName().AsUTF8Unsafe());
}

void SetAmiSpaceLook(const base::FilePath& path,
                     std::string_view key,
                     base::Value value) {
  const base::DictValue* look = AmiSpaceLook(path);
  const base::Value* old = look ? look->Find(key) : nullptr;
  if (old ? *old == value : value.is_none()) {
    return;
  }
  ScopedDictPrefUpdate update(g_browser_process->local_state(), kSpacesPref);
  base::DictValue* dict = update->EnsureDict(path.BaseName().AsUTF8Unsafe());
  if (value.is_none()) {
    dict->Remove(key);
  } else {
    dict->Set(key, std::move(value));
  }
}

bool IsAmiSpaceNameGiven(const base::FilePath& path) {
  for (const Space& space : GetSpaces()) {
    if (space.path == path) {
      return space.name == kHome || space.name == kWork ||
             space.name.starts_with(kNumbered);
    }
  }
  return false;
}

SkColor AmiSpaceHue(const base::FilePath& path) {
  return kHues[SpaceHueIndex(path)];
}

void CreateAmiSpace(base::OnceCallback<void(Profile*)> done) {
  ProfileManager::CreateMultiProfileAsync(
      kNumbered + base::NumberToString16(GetSpaces().size() + 1),
      /*icon_index=*/0, /*is_hidden=*/false, std::move(done));
}

AmiSidebarPart::AmiSidebarPart(Kind kind,
                               BrowserWindowInterface* browser,
                               tabs::VerticalTabStripStateController* state)
    : kind_(kind), browser_(browser), state_(state) {
  if (kind == Kind::kSpaces && !browser->GetProfile()->IsOffTheRecord()) {
    MakeFirstSpaces();
    StartAmiSnapshots();
  }
  if (kind == Kind::kSpaceName && !browser->GetProfile()->IsOffTheRecord()) {
    WatchAmiGoogle(browser->GetProfile());
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE,
        base::BindOnce(&AmiSidebarPart::WelcomeOnce, weak_factory_.GetWeakPtr()),
        base::Seconds(1));
  }
  observation_.Observe(&Storage());
  look_registrar_.Init(g_browser_process->local_state());
  look_registrar_.Add(kSpacesPref,
                      base::BindRepeating(&AmiSidebarPart::Rebuild,
                                          base::Unretained(this)));
  collapse_subscription_ = state->RegisterOnCollapseChanged(base::BindRepeating(
      [](AmiSidebarPart* self, tabs::VerticalTabStripCollapseState) {
        self->Rebuild();
      },
      base::Unretained(this)));
}

AmiSidebarPart::~AmiSidebarPart() = default;

void AmiSidebarPart::OnThemeChanged() {
  views::FlexLayoutView::OnThemeChanged();
  // Children cannot be replaced while the change of colours goes through them.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&AmiSidebarPart::Rebuild, weak_factory_.GetWeakPtr()));
}

void AmiSidebarPart::OnProfileAdded(const base::FilePath&) {
  Rebuild();
}

void AmiSidebarPart::OnProfileWasRemoved(const base::FilePath& path,
                                         const std::u16string&) {
  if (AmiSpaceLook(path)) {
    ScopedDictPrefUpdate(g_browser_process->local_state(), kSpacesPref)
        ->Remove(path.BaseName().AsUTF8Unsafe());
  }
  Rebuild();
}

void AmiSidebarPart::OnProfileNameChanged(const base::FilePath&,
                                          const std::u16string&) {
  Rebuild();
}

void AmiSidebarPart::OnProfileAuthInfoChanged(const base::FilePath&) {
  Rebuild();
}

void AmiSidebarPart::Rebuild() {
  if (!GetColorProvider()) {
    return;
  }
  RemoveAllChildViews();
  const bool slim =
      state_->GetCollapseState() != tabs::VerticalTabStripCollapseState::kExpanded;
  SetOrientation(slim && kind_ == Kind::kSpaces
                     ? views::LayoutOrientation::kVertical
                     : views::LayoutOrientation::kHorizontal);
  SetCrossAxisAlignment(views::LayoutAlignment::kCenter);
  SetMainAxisAlignment(slim ? views::LayoutAlignment::kCenter
                            : views::LayoutAlignment::kStart);
  SetDefault(views::kMarginsKey, slim ? gfx::Insets::VH(1, 0)
                                      : gfx::Insets::TLBR(0, 0, 0, 2));
  if (kind_ == Kind::kSpaceName) {
    BuildSpaceName();
  } else {
    BuildSpaces();
  }
  InvalidateLayout();
}

void AmiSidebarPart::BuildSpaceName() {
  Profile* const profile = browser_->GetProfile();
  std::u16string name = u"Нууцлалтай";
  SkColor hue = kPrivateHue;
  if (!profile->IsOffTheRecord()) {
    for (const Space& space : GetSpaces()) {
      if (space.path == profile->GetPath()) {
        name = space.name;
        hue = AmiSpaceHue(space.path);
      }
    }
  }
  if (!color_utils::IsDark(GetColorProvider()->GetColor(ui::kColorFrameActive))) {
    hue = color_utils::AlphaBlend(hue, SK_ColorBLACK, 0.4f);
  }

  auto* portrait = AddChildView(std::make_unique<SidebarButton>(
      base::BindRepeating(&AmiSidebarPart::ToggleCard, base::Unretained(this)),
      FirstLetter(name), u"Нэр, өнгө, Google бүртгэл", kPortraitSize));
  portrait->SetEnabled(!profile->IsOffTheRecord());
  portrait->SetTextColor(views::Button::STATE_NORMAL, hue);
  portrait->SetTextColor(views::Button::STATE_HOVERED, hue);
  portrait->SetTextColor(views::Button::STATE_PRESSED, hue);
  portrait->SetTextColor(views::Button::STATE_DISABLED, hue);
  portrait->SetFont(
      gfx::FontList().Derive(1, gfx::Font::NORMAL, gfx::Font::Weight::BOLD));
  if (!profile->IsOffTheRecord()) {
    portrait->SetPhoto(SpacePhoto(profile->GetPath(), kPortraitSize));
    portrait->set_context_menu_controller(this);
  }
  portrait->SetBackground(views::CreateRoundedRectBackground(
      kColorLocationBarBackground, kPortraitSize / 2));

  if (state_->GetCollapseState() !=
      tabs::VerticalTabStripCollapseState::kExpanded) {
    return;
  }
  auto* words = AddChildView(std::make_unique<views::LabelButton>(
      base::BindRepeating(&AmiSidebarPart::ToggleCard, base::Unretained(this)),
      name));
  words->SetEnabled(!profile->IsOffTheRecord());
  words->SetEnabledTextColors(kColorToolbarText);
  words->SetTextColor(views::Button::STATE_DISABLED, kColorToolbarText);
  words->SetLabelStyle(views::style::STYLE_BODY_3_EMPHASIS);
  words->SetBorder(views::CreateEmptyBorder(gfx::Insets::VH(6, 8)));
  words->SetTooltipText(u"Нэр, өнгө, Google бүртгэл");
  words->SetProperty(
      views::kFlexBehaviorKey,
      views::FlexSpecification(views::LayoutOrientation::kHorizontal,
                               views::MinimumFlexSizeRule::kScaleToZero,
                               views::MaximumFlexSizeRule::kUnbounded));
  if (!profile->IsOffTheRecord()) {
    words->set_context_menu_controller(this);
    AddChildView(std::make_unique<SidebarButton>(
                     base::BindRepeating(&AmiSidebarPart::ToggleCard,
                                         base::Unretained(this)),
                     std::u16string(), u"Орон зайгаа тохируулах"))
        ->SetIcon(vector_icons::kEditIcon, kColorToolbarButtonIcon);
  }
}

void AmiSidebarPart::ShowContextMenuForViewImpl(
    views::View* source,
    const gfx::Point& point,
    ui::mojom::MenuSourceType type) {
  // The name row is about the space of this window.
  auto* button = views::AsViewClass<SidebarButton>(source);
  menu_space_ = button && !button->space().empty()
                    ? button->space()
                    : browser_->GetProfile()->GetPath();
  menu_ = std::make_unique<ui::SimpleMenuModel>(this);
  menu_->AddItem(kOpenSpace, u"Нээх");
  menu_->AddSeparator(ui::NORMAL_SEPARATOR);
  menu_->AddItem(kDeleteSpace, u"Устгах");
  menu_runner_ = std::make_unique<views::MenuRunner>(
      menu_.get(), views::MenuRunner::HAS_MNEMONICS |
                       views::MenuRunner::CONTEXT_MENU);
  menu_runner_->RunMenuAt(GetWidget(), nullptr, gfx::Rect(point, gfx::Size()),
                          views::MenuAnchorPosition::kTopLeft, type);
}

bool AmiSidebarPart::IsCommandIdEnabled(int command) const {
  if (command == kDeleteSpace) {
    // The browser needs a space to be in.
    return GetSpaces().size() > 1;
  }
  return browser_->GetProfile()->IsOffTheRecord() ||
         browser_->GetProfile()->GetPath() != menu_space_;
}

void AmiSidebarPart::ExecuteCommand(int command, int) {
  if (command == kDeleteSpace) {
    AskToDelete(menu_space_);
  } else {
    OpenSpace(browser_->GetWeakPtr(), menu_space_);
  }
}

void AmiSidebarPart::AskToDelete(const base::FilePath& path) {
  std::u16string name;
  base::FilePath other;
  for (const Space& space : GetSpaces()) {
    if (space.path == path) {
      name = space.name;
    } else if (other.empty()) {
      other = space.path;
    }
  }
  if (name.empty() || other.empty()) {
    return;
  }
  // Windows of the space close, so another one opens first when this window is
  // one of them.
  const bool here = browser_->GetProfile()->GetPath() == path;
  auto remove = base::BindOnce(
      [](const base::FilePath& path, const base::FilePath& other, bool here) {
        auto now = base::BindOnce(
            [](const base::FilePath& path, BrowserWindowInterface*) {
              webui::DeleteProfileAtPath(
                  path, ProfileMetrics::DELETE_PROFILE_USER_MANAGER);
            },
            path);
        if (here) {
          profiles::SwitchToProfile(other, /*always_create=*/false,
                                    std::move(now));
        } else {
          std::move(now).Run(nullptr);
        }
      },
      path, other, here);
  views::Widget* const question = constrained_window::ShowBrowserModal(
      ui::DialogModel::Builder()
          .SetTitle(u"\"" + name + u"\" орон зайг устгах уу?")
          .AddParagraph(ui::DialogModelLabel(
              u"Энэ орон зайн таб, түүх, хавчуурга, нууц үг, нэвтрэлт энэ "
              u"компьютерээс бүрмөсөн устана. Буцаах боломжгүй. Google "
              u"бүртгэл өөрөө устахгүй."))
          .AddOkButton(std::move(remove),
                       ui::DialogModel::Button::Params()
                           .SetLabel(u"Устгах")
                           .SetStyle(ui::ButtonStyle::kProminent))
          .AddCancelButton(base::DoNothing(),
                           ui::DialogModel::Button::Params()
                               .SetLabel(u"Болих")
                               .SetStyle(ui::ButtonStyle::kDefault))
          .OverrideDefaultButton(ui::mojom::DialogButton::kNone)
          .Build(),
      browser_->GetWindow()->GetNativeWindow());
  // Red, so that it is not taken for the way out.
  if (views::MdTextButton* button =
          question->widget_delegate()->AsDialogDelegate()->GetOkButton()) {
    button->SetBgColorOverride(SkColorSetRGB(0xD9, 0x30, 0x25));
    button->SetEnabledTextColors(SK_ColorWHITE);
  }
}

void AmiSidebarPart::ToggleCard() {
  if (card_) {
    card_->Close();
  } else {
    ShowCard(/*active=*/true);
  }
}

void AmiSidebarPart::ShowCard(bool active) {
  auto contents = std::make_unique<SpaceCard>(browser_);
  auto card = std::make_unique<views::BubbleDialogDelegate>(
      this, views::BubbleBorder::TOP_LEFT);
  card->SetTitle(u"Орон зайгаа тохируулах");
  card->SetShowCloseButton(true);
  card->SetButtons(static_cast<int>(ui::mojom::DialogButton::kOk));
  card->SetButtonLabel(ui::mojom::DialogButton::kOk, u"Болсон");
  card->SetDefaultButton(static_cast<int>(ui::mojom::DialogButton::kNone));
  card->SetInitiallyFocusedView(contents->name());
  card->set_fixed_width(320);
  card->SetContentsView(std::move(contents));
  card_delegate_ = std::move(card);
  card_ = views::BubbleDialogDelegate::CreateBubble(
      card_delegate_.get(),
      base::IgnoreArgs<views::Widget::ClosedReason>(base::BindOnce(
          &AmiSidebarPart::ForgetCard, weak_factory_.GetWeakPtr())));
  if (active) {
    card_->Show();
  } else {
    card_->ShowInactive();
  }
}

void AmiSidebarPart::ForgetCard() {
  // The card may be in the middle of telling its watchers that it lost the
  // keyboard, so it goes only when that is over. The widget goes first.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(
          [](std::unique_ptr<views::BubbleDialogDelegate> delegate,
             std::unique_ptr<views::Widget> widget) { widget.reset(); },
          std::move(card_delegate_), std::move(card_)));
}

// The first time a space is opened its card comes up by itself, without taking
// the keyboard from the page.
void AmiSidebarPart::WelcomeOnce() {
  const base::FilePath path = browser_->GetProfile()->GetPath();
  const base::DictValue* look = AmiSpaceLook(path);
  if (card_ || !GetWidget() || !GetWidget()->IsVisible() ||
      (look && look->FindBool("welcomed").value_or(false))) {
    return;
  }
  SetAmiSpaceLook(path, "welcomed", base::Value(true));
  ShowCard(/*active=*/false);
}

void AmiSidebarPart::BuildSpaces() {
  Profile* const profile = browser_->GetProfile();
  const bool dark =
      color_utils::IsDark(GetColorProvider()->GetColor(ui::kColorFrameActive));
  const auto weak = browser_->GetWeakPtr();
  auto add = [&](std::unique_ptr<SidebarButton> button) {
    button->SetProperty(
        views::kFlexBehaviorKey,
        views::FlexSpecification(views::LayoutOrientation::kHorizontal,
                                 views::MinimumFlexSizeRule::kScaleToMinimum,
                                 views::MaximumFlexSizeRule::kPreferred));
    return AddChildView(std::move(button));
  };
  auto add_command = [&](int command, const gfx::VectorIcon& icon,
                         const std::u16string& tooltip) {
    auto* button = add(std::make_unique<SidebarButton>(
        base::BindRepeating(
            [](BrowserWindowInterface* browser, int command) {
              chrome::ExecuteCommand(browser, command);
            },
            base::Unretained(browser_.get()), command),
        std::u16string(), tooltip));
    button->SetIcon(icon, kColorToolbarButtonIcon);
    return button;
  };

  for (const Space& space : GetSpaces()) {
    const bool here =
        !profile->IsOffTheRecord() && profile->GetPath() == space.path;
    auto* button = add(std::make_unique<SidebarButton>(
        base::BindRepeating(&OpenSpace, weak, space.path),
        FirstLetter(space.name), space.name));
    button->SetFont(
        gfx::FontList().DeriveWithWeight(gfx::Font::Weight::SEMIBOLD));
    button->SetEnabledTextColors(kColorToolbarButtonIcon);
    button->SetPhoto(SpacePhoto(space.path, 20));
    button->set_space(space.path);
    button->set_context_menu_controller(this);
    if (here) {
      const SkColor hue = AmiSpaceHue(space.path);
      button->SetEnabledTextColors(
          dark ? hue : color_utils::AlphaBlend(hue, SK_ColorBLACK, 0.4f));
      button->SetBackground(
          views::CreateRoundedRectBackground(kColorLocationBarBackground, 9));
    }
  }
  auto* secret = add_command(IDC_NEW_INCOGNITO_WINDOW, kIncognitoIcon,
                             u"Нууцлалтай цонх");
  if (profile->IsOffTheRecord()) {
    secret->SetIcon(kIncognitoIcon,
                    dark ? kPrivateHue
                         : color_utils::AlphaBlend(kPrivateHue, SK_ColorBLACK,
                                                   0.4f));
    secret->SetBackground(
        views::CreateRoundedRectBackground(kColorLocationBarBackground, 9));
  }
  auto* plus = add(std::make_unique<SidebarButton>(
      base::BindRepeating(&AddSpace, weak), std::u16string(),
      u"Орон зай нэмэх"));
  plus->SetIcon(vector_icons::kAdd2Icon, kColorToolbarButtonIcon);

  auto* gap = AddChildView(std::make_unique<views::View>());
  gap->SetProperty(
      views::kFlexBehaviorKey,
      views::FlexSpecification(views::LayoutOrientation::kHorizontal,
                               views::MinimumFlexSizeRule::kScaleToZero,
                               views::MaximumFlexSizeRule::kUnbounded));
  add_command(IDC_SHOW_DOWNLOADS, vector_icons::kDownloadIcon, u"Таталтууд");
  add_command(IDC_OPTIONS, vector_icons::kSettingsIcon, u"Тохиргоо");
}

BEGIN_METADATA(AmiSidebarPart)
END_METADATA
