#include "chrome/browser/ui/views/tabs/vertical/ami_snapshot.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/no_destructor.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/timer/timer.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/location_bar/location_bar_view.h"
#include "chrome/browser/ui/views/tabs/vertical/ami_sidebar.h"
#include "chrome/browser/ui/views/toolbar/toolbar_view.h"
#include "chrome/browser/ui/views/omnibox/omnibox_view_views.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/global_browser_collection.h"
#include "components/viz/common/frame_sinks/copy_output_request.h"
#include "components/viz/common/frame_sinks/copy_output_result.h"
#include "ui/compositor/compositor.h"
#include "ui/compositor/layer.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/menu/menu_controller.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"

namespace {

void Save(base::FilePath file, std::unique_ptr<viz::CopyOutputResult> result) {
  if (result->IsEmpty()) {
    return;
  }
  auto access = result->ScopedAccessSkBitmap();
  std::optional<std::vector<uint8_t>> png =
      gfx::PNGCodec::EncodeBGRASkBitmap(access.bitmap(), false);
  if (png) {
    base::ThreadPool::PostTask(
        FROM_HERE, {base::MayBlock()},
        base::BindOnce(
            [](base::FilePath file, std::vector<uint8_t> png) {
              base::WriteFile(file, png);
            },
            std::move(file), std::move(*png)));
  }
}

void TakeAll(const base::FilePath& folder) {
  int n = 0;
  auto take = [&](views::Widget* widget) {
    if (!widget->GetLayer() || !widget->GetCompositor()) {
      return;
    }
    widget->GetLayer()->RequestCopyOfOutput(
        std::make_unique<viz::CopyOutputRequest>(
            viz::CopyOutputRequest::ResultFormat::RGBA,
            viz::CopyOutputRequest::ResultDestination::kSystemMemory,
            base::BindOnce(&Save,
                           folder.AppendASCII("window-" +
                                              base::NumberToString(n++) +
                                              ".png"))));
    widget->GetCompositor()->ScheduleFullRedraw();
  };
  GlobalBrowserCollection::GetInstance()->ForEach(
      [&](BrowserWindowInterface* browser) {
        BrowserView* view = BrowserView::GetBrowserViewForBrowser(browser);
        if (view && view->GetWidget()) {
          take(view->GetWidget());
          for (views::Widget* child : views::Widget::GetAllOwnedWidgets(
                   view->GetWidget()->GetNativeView())) {
            if (child->IsVisible()) {
              take(child);
            }
          }
        }
        return true;
      });
}

// Presses the button called `name`, or writes `text` in the first text field of
// a card, in any window.
bool Reach(views::View* view,
           bool click,
           const std::u16string& words,
           bool menu = false) {
  if (auto* button = views::AsViewClass<views::Button>(view);
      click && button && button->GetVisible() &&
      (button->GetTooltipText() == words ||
       button->GetViewAccessibility().GetCachedName() == words)) {
    if (menu) {
      button->ShowContextMenu(button->GetBoundsInScreen().CenterPoint(),
                              ui::mojom::MenuSourceType::kMouse);
      return true;
    }
    button->AcceleratorPressed(ui::Accelerator(ui::VKEY_RETURN, 0));
    return true;
  }
  if (auto* field = views::AsViewClass<views::Textfield>(view);
      !click && field) {
    field->SelectAll(false);
    field->InsertOrReplaceText(words);
    return true;
  }
  for (views::View* child : view->children()) {
    if (Reach(child, click, words, menu)) {
      return true;
    }
  }
  return false;
}

// Takes the entry `command` of the open menu of a space.
bool Pick(views::View* view, int command) {
  if (auto* part = views::AsViewClass<AmiSidebarPart>(view);
      part && part->has_menu()) {
    if (auto* menu = views::MenuController::GetActiveInstance()) {
      menu->Cancel(views::MenuController::ExitType::kAll);
    }
    if (part->IsCommandIdEnabled(command)) {
      part->ExecuteCommand(command, 0);
    }
    return true;
  }
  return std::ranges::any_of(view->children(), [&](views::View* child) {
    return Pick(child, command);
  });
}

void Act(const std::string& what) {
  const bool menu = what.starts_with("menu:");
  const bool click = menu || what.starts_with("click:");
  const std::u16string words = base::UTF8ToUTF16(what.substr(what.find(':') + 1));
  bool done = false;
  GlobalBrowserCollection::GetInstance()->ForEach(
      [&](BrowserWindowInterface* browser) {
        BrowserView* view = BrowserView::GetBrowserViewForBrowser(browser);
        for (views::Widget* child : views::Widget::GetAllOwnedWidgets(
                 view->GetWidget()->GetNativeView())) {
          if (what == "away:") {
            if (!child->IsVisible() || !child->widget_delegate() ||
                !child->widget_delegate()->AsBubbleDialogDelegate()) {
              continue;
            }
            // What macOS says when a card gets the keyboard and loses it.
            child->OnNativeWidgetActivationChanged(true);
            child->OnNativeWidgetActivationChanged(false);
            done = true;
            break;
          }
          done = done || Reach(child->GetRootView(), click, words, menu);
        }
        int command = 0;
        if (what.starts_with("pick:") &&
            base::StringToInt(what.substr(5), &command)) {
          done = Pick(view->GetWidget()->GetRootView(), command);
          return !done;
        }
        done = done || (click && Reach(view->GetWidget()->GetRootView(), click,
                                       words, menu));
        return !done;
      });
  LOG(ERROR) << "ami-try " << what << (done ? " done" : " NOT FOUND");
}

void Try(const std::string& what) {
  if (what.starts_with("click:") || what.starts_with("type:") ||
      what.starts_with("away:") || what.starts_with("menu:")) {
    int n = 0;
    for (const std::string& step : base::SplitString(
             what, "|", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
      base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
          FROM_HERE, base::BindOnce(&Act, step), base::Seconds(2 * n++));
    }
    return;
  }
  BrowserWindowInterface* const browser =
      GlobalBrowserCollection::GetInstance()->GetActiveBrowser();
  int command = 0;
  if (!browser) {
    return;
  }
  if (base::StringToInt(what, &command)) {
    chrome::ExecuteCommand(browser, command);
    return;
  }
  OmniboxViewViews* const omnibox = BrowserView::GetBrowserViewForBrowser(browser)
                                   ->toolbar()
                                   ->location_bar_view()
                                   ->omnibox_view();
  omnibox->SetFocus(/*is_user_initiated=*/true);
  omnibox->SetUserText(base::UTF8ToUTF16(what), /*update_popup=*/true);
}

}  // namespace

void StartAmiSnapshots() {
  static base::NoDestructor<base::RepeatingTimer> timer;
  const base::FilePath folder =
      base::CommandLine::ForCurrentProcess()->GetSwitchValuePath(
          "ami-snapshots");
  if (!folder.empty() && !timer->IsRunning()) {
    timer->Start(FROM_HERE, base::Seconds(1),
                 base::BindRepeating(&TakeAll, folder));
    const std::string what =
        base::CommandLine::ForCurrentProcess()->GetSwitchValueUTF8("ami-try");
    if (!what.empty()) {
      base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
          FROM_HERE, base::BindOnce(&Try, what), base::Seconds(4));
    }
  }
}
