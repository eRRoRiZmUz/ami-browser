// The parts of the side panel that Ami adds: the name of the space above the
// tabs and the row of spaces below them. A space is a browser profile.

#ifndef CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_AMI_SIDEBAR_H_
#define CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_AMI_SIDEBAR_H_

#include <memory>
#include <string_view>

#include "base/callback_list.h"
#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/values.h"
#include "chrome/browser/profiles/profile_attributes_storage.h"
#include "chrome/browser/profiles/profile_attributes_storage_observer.h"
#include "components/prefs/pref_change_registrar.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/menus/simple_menu_model.h"
#include "ui/views/context_menu_controller.h"
#include "ui/views/layout/flex_layout_view.h"

class BrowserWindowInterface;
class Profile;

// The colour of the space kept in the profile folder `path`.
SkColor AmiSpaceHue(const base::FilePath& path);

// What is kept about the look of a space (hue, welcomed, email, photo); null
// when nothing is. Setting an empty value forgets it.
const base::DictValue* AmiSpaceLook(const base::FilePath& path);
void SetAmiSpaceLook(const base::FilePath& path,
                     std::string_view key,
                     base::Value value);

// Whether the space still has the name Ami gave it.
bool IsAmiSpaceNameGiven(const base::FilePath& path);

// Makes a space with the next free name; gives null when it fails.
void CreateAmiSpace(base::OnceCallback<void(Profile*)> done);

namespace views {
class BubbleDialogDelegate;
class MenuRunner;
class Widget;
}  // namespace views

namespace tabs {
class VerticalTabStripStateController;
}  // namespace tabs

class AmiSidebarPart : public views::FlexLayoutView,
                       public ProfileAttributesStorageObserver,
                       public views::ContextMenuController,
                       public ui::SimpleMenuModel::Delegate {
  METADATA_HEADER(AmiSidebarPart, views::FlexLayoutView)

 public:
  enum class Kind { kSpaceName, kSpaces };

  AmiSidebarPart(Kind kind,
                 BrowserWindowInterface* browser,
                 tabs::VerticalTabStripStateController* state);
  ~AmiSidebarPart() override;

  bool has_menu() const { return !!menu_; }

  // views::View:
  void OnThemeChanged() override;

  // ProfileAttributesStorageObserver:
  void OnProfileAdded(const base::FilePath& path) override;
  void OnProfileWasRemoved(const base::FilePath& path,
                           const std::u16string& name) override;
  void OnProfileNameChanged(const base::FilePath& path,
                            const std::u16string& old_name) override;
  void OnProfileAuthInfoChanged(const base::FilePath& path) override;

  // views::ContextMenuController:
  void ShowContextMenuForViewImpl(views::View* source,
                                  const gfx::Point& point,
                                  ui::mojom::MenuSourceType type) override;

  // ui::SimpleMenuModel::Delegate:
  bool IsCommandIdEnabled(int command) const override;
  void ExecuteCommand(int command, int event_flags) override;

 private:
  void Rebuild();
  void BuildSpaceName();
  void BuildSpaces();
  // The card where a space gets its name, its colour and its Google account.
  void ToggleCard();
  void ShowCard(bool active);
  void WelcomeOnce();

  const Kind kind_;
  const raw_ptr<BrowserWindowInterface> browser_;
  const raw_ptr<tabs::VerticalTabStripStateController> state_;
  void ForgetCard();
  void AskToDelete(const base::FilePath& path);

  // The delegate has to outlive the widget.
  std::unique_ptr<views::BubbleDialogDelegate> card_delegate_;
  std::unique_ptr<views::Widget> card_;
  // The space the open menu is about.
  base::FilePath menu_space_;
  std::unique_ptr<ui::SimpleMenuModel> menu_;
  std::unique_ptr<views::MenuRunner> menu_runner_;
  PrefChangeRegistrar look_registrar_;
  base::CallbackListSubscription collapse_subscription_;
  base::ScopedObservation<ProfileAttributesStorage,
                          ProfileAttributesStorageObserver>
      observation_{this};
  base::WeakPtrFactory<AmiSidebarPart> weak_factory_{this};
};

#endif  // CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_AMI_SIDEBAR_H_
