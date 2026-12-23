// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_FOLDERS_SECTION_VIEW_H_
#define CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_FOLDERS_SECTION_VIEW_H_

#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "chrome/browser/ripple/sidebar/ripple_folders_model.h"
#include "chrome/browser/ripple/sidebar/ripple_space_controller.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "components/prefs/pref_change_registrar.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/geometry/point.h"
#include "ui/views/view.h"

class BrowserWindowInterface;

namespace ripple {

// Opens the clean Ripple "New Folder" / "Edit Folder" dialog (Name + Color
// only) anchored to `anchor`.
void ShowFolderDialog(views::View* anchor,
                      BrowserWindowInterface* browser,
                      std::optional<Folder> existing = std::nullopt);

// Persistent per-Space folders list rendered at the top of the vertical
// sidebar, above ungrouped/Today tabs. Syncs automatically across all open
// windows via PrefChangeRegistrar on `ripple.folders`.
class RippleFoldersSectionView : public views::View,
                                 public RippleSpaceController::Observer,
                                 public TabStripModelObserver {
  METADATA_HEADER(RippleFoldersSectionView, views::View)

 public:
  RippleFoldersSectionView(BrowserWindowInterface* browser,
                           base::RepeatingClosure on_layout_changed);
  RippleFoldersSectionView(const RippleFoldersSectionView&) = delete;
  RippleFoldersSectionView& operator=(const RippleFoldersSectionView&) = delete;
  ~RippleFoldersSectionView() override;

  static bool ShouldShow(BrowserWindowInterface* browser);

  void SetCollapsed(bool collapsed);
  bool HasFolders() const;

  // Drag-tab-into-folder support called from TabDragHandler. Returns true when
  // `screen_point` is currently hovering over a folder drop target.
  bool UpdateDragHover(const gfx::Point& screen_point);
  std::string ConsumeHoveredDropFolderId(
      std::optional<size_t>* insert_index = nullptr);

  // Internal drag-reorder / drag-out-of-folder support called by FolderItemRow.
  void OnFolderItemDragUpdated(const std::string& source_folder_id,
                               const std::string& item_id,
                               const gfx::Point& screen_point);
  void OnFolderItemDragEnded(std::string source_folder_id,
                             std::string item_id,
                             GURL item_url,
                             const gfx::Point& screen_point,
                             bool cancelled);
  void CloseLiveFolderTabs(const std::vector<std::string>& item_ids);

  // views::View:
  void AddedToWidget() override;

  // RippleSpaceController::Observer:
  void OnSpacesChanged() override;
  void OnActiveSpaceChanged() override;

  // TabStripModelObserver:
  void OnTabStripModelChanged(
      TabStripModel* tab_strip_model,
      const TabStripModelChange& change,
      const TabStripSelectionChange& selection) override;
  void OnSplitTabChanged(const SplitTabChange& change) override;

 private:
  void Attach();
  void ScheduleRebuild();
  void RebuildIfPending();
  void Rebuild();
  void UpdateActiveItemVisuals();
  void NotifyLayoutChanged();
  void AutoExpandHoveredFolder();
  std::string GetActiveSpaceId() const;

  const raw_ptr<BrowserWindowInterface> browser_;
  base::RepeatingClosure on_layout_changed_;
  base::WeakPtr<RippleSpaceController> controller_;
  PrefChangeRegistrar pref_change_registrar_;
  bool collapsed_ = false;
  bool has_folders_ = false;
  bool rebuild_pending_ = false;
  bool suppress_split_removal_ = false;
  std::string hovered_drop_folder_id_;
  std::optional<size_t> hovered_drop_insert_index_;
  base::OneShotTimer auto_expand_timer_;
  std::vector<Folder> rendered_folders_;
  base::WeakPtrFactory<RippleFoldersSectionView> weak_factory_{this};
};

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_FOLDERS_SECTION_VIEW_H_
