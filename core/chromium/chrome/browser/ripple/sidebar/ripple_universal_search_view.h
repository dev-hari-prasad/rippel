// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_UNIVERSAL_SEARCH_VIEW_H_
#define CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_UNIVERSAL_SEARCH_VIEW_H_

#include <optional>
#include <string>
#include <vector>

#include "base/containers/flat_map.h"
#include "base/containers/flat_set.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/task/cancelable_task_tracker.h"
#include "chrome/browser/ripple/sidebar/ripple_media_library.h"
#include "components/history/core/browser/history_types.h"
#include "components/tabs/public/tab_interface.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/views/controls/textfield/textfield_controller.h"
#include "ui/views/drag_controller.h"
#include "ui/views/view.h"
#include "ui/views/view_tracker.h"
#include "url/gurl.h"

class BrowserWindowInterface;

namespace views {
class BubbleDialogDelegate;
class ImageButton;
class ImageView;
class ScrollView;
class Textfield;
}  // namespace views

namespace ripple {

class RippleSpaceController;

// Dia-style universal fast search popover anchored to the sidebar footer:
// searches open tabs, bookmarks, history, and downloads, plus direct Ask AI,
// and hosts an integrated Arc-style Media browser with fast Spotlight search,
// drag-and-drop, and inline file preview.
class RippleUniversalSearchView : public views::View,
                                  public views::TextfieldController,
                                  public views::DragController {
  METADATA_HEADER(RippleUniversalSearchView, views::View)

 public:
  explicit RippleUniversalSearchView(BrowserWindowInterface* browser,
                                     RippleSpaceController* space_controller,
                                     views::View* anchor);
  RippleUniversalSearchView(const RippleUniversalSearchView&) = delete;
  RippleUniversalSearchView& operator=(const RippleUniversalSearchView&) =
      delete;
  ~RippleUniversalSearchView() override;

  void set_bubble_delegate(views::BubbleDialogDelegate* delegate) {
    bubble_delegate_ = delegate;
  }
  views::View* GetFocusView();

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override;
  void OnThemeChanged() override;

  // views::TextfieldController:
  void ContentsChanged(views::Textfield* sender,
                       const std::u16string& new_contents) override;
  bool HandleKeyEvent(views::Textfield* sender,
                      const ui::KeyEvent& key_event) override;

  // views::DragController:
  void WriteDragDataForView(views::View* sender,
                            const gfx::Point& press_pt,
                            ui::OSExchangeData* data) override;
  int GetDragOperationsForView(views::View* sender,
                               const gfx::Point& p) override;
  bool CanStartDragForView(views::View* sender,
                           const gfx::Point& press_pt,
                           const gfx::Point& p) override;
  void OnWillStartDragForView(views::View* dragged_view) override;

 private:
  enum class Mode {
    kSearch,
    kMedia,
  };

  struct SearchItem {
    enum class Kind {
      kAskAi,
      kNewFolder,
      kNewSpace,
      kNewSplitTab,
      kOpenTab,
      kBookmark,
      kHistory,
      kDownload,
      kSettings,
    };
    Kind kind;
    std::u16string title;
    std::u16string subtitle;
    GURL url;
    gfx::ImageSkia icon;
    tabs::TabHandle tab_handle;
    std::string download_guid;
    std::string settings_subpage;
  };

  void SetMode(Mode mode);
  void ToggleMediaMode();
  void SetMediaCategory(MediaCategory category);
  void OpenMediaPreview(const MediaFileItem& item);
  void CloseMediaPreview();
  void OnMediaIndexed(std::vector<MediaFileItem> items);

  void RunQuery(const std::u16string& query);
  void OnHistoryResults(const std::u16string& query,
                        history::QueryResults results);
  void RebuildResults(
      std::optional<SearchItem> preserve_selection = std::nullopt);
  void RebuildMediaResults();
  void RebuildMediaPreview();
  void ActivateItem(const SearchItem& item);
  void MoveSelection(int delta);
  void ClearSearch();

  const base::WeakPtr<BrowserWindowInterface> browser_;
  const base::WeakPtr<RippleSpaceController> space_controller_;
  views::ViewTracker anchor_tracker_;
  raw_ptr<views::BubbleDialogDelegate> bubble_delegate_ = nullptr;
  raw_ptr<views::ImageView> search_icon_ = nullptr;
  raw_ptr<views::Textfield> search_field_ = nullptr;
  raw_ptr<views::ImageButton> clear_button_ = nullptr;
  raw_ptr<views::ScrollView> scroll_view_ = nullptr;
  raw_ptr<views::View> results_container_ = nullptr;
  raw_ptr<views::View> media_button_ = nullptr;

  Mode mode_ = Mode::kSearch;
  MediaCategory media_category_ = MediaCategory::kAll;
  bool media_loading_ = false;
  std::vector<MediaFileItem> media_all_items_;
  std::vector<MediaFileItem> media_filtered_items_;
  std::optional<MediaFileItem> preview_item_;
  base::flat_map<views::View*, MediaFileItem> drag_sources_;
  base::flat_map<std::string, gfx::ImageSkia> loaded_thumbs_;
  base::flat_set<std::string> pending_thumbs_;

  std::u16string current_query_;
  std::vector<SearchItem> action_items_;
  std::vector<SearchItem> tab_items_;
  std::vector<SearchItem> bookmark_items_;
  std::vector<SearchItem> history_items_;
  std::vector<SearchItem> download_items_;
  std::vector<SearchItem> setting_items_;
  std::vector<SearchItem> flat_items_;
  int selected_index_ = -1;

  base::CancelableTaskTracker history_task_tracker_;
  base::WeakPtrFactory<RippleUniversalSearchView> weak_factory_{this};
};

// Returns the crisp 4-point sparkles vector icon used for the unified
// Search / Ask AI / Create launcher button.
const gfx::VectorIcon& GetSparklesIcon();

// Opens the unified Search + Actions popover anchored above `anchor`.
void ShowUniversalSearchPopover(views::View* anchor,
                                BrowserWindowInterface* browser,
                                RippleSpaceController* space_controller);

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_UNIVERSAL_SEARCH_VIEW_H_
