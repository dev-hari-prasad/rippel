// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_FOLDERS_MODEL_H_
#define CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_FOLDERS_MODEL_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "components/tabs/public/tab_collection_types.h"
#include "third_party/skia/include/core/SkColor.h"
#include "url/gurl.h"

class PrefService;

namespace content {
class WebContents;
}  // namespace content

namespace ripple {

// Profile pref storing all persistent Ripple folders across Spaces.
// Synced automatically across every open window via PrefChangeRegistrar.
inline constexpr char kFoldersPref[] = "ripple.folders";

struct FolderItem {
  FolderItem();
  FolderItem(const FolderItem&);
  FolderItem& operator=(const FolderItem&);
  FolderItem(FolderItem&&) noexcept;
  FolderItem& operator=(FolderItem&&) noexcept;
  ~FolderItem();

  std::string id;
  GURL url;
  std::u16string title;
  std::string group_id;
  std::u16string group_title;
  SkColor group_color = SK_ColorTRANSPARENT;
  std::string split_id;
};

struct NewFolderItem {
  NewFolderItem();
  NewFolderItem(const NewFolderItem&);
  NewFolderItem& operator=(const NewFolderItem&);
  NewFolderItem(NewFolderItem&&) noexcept;
  NewFolderItem& operator=(NewFolderItem&&) noexcept;
  ~NewFolderItem();

  GURL url;
  std::u16string title;
  std::string group_id;
  std::u16string group_title;
  SkColor group_color = SK_ColorTRANSPARENT;
  std::string split_id;
};

struct Folder {
  Folder();
  Folder(const Folder&);
  Folder& operator=(const Folder&);
  Folder(Folder&&) noexcept;
  Folder& operator=(Folder&&) noexcept;
  ~Folder();

  std::string id;
  std::string space_id;
  std::u16string name;
  // SK_ColorTRANSPARENT = default neutral grey.
  SkColor color = SK_ColorTRANSPARENT;
  bool collapsed = false;
  std::vector<FolderItem> items;
};

std::vector<Folder> GetFoldersForSpace(const PrefService* prefs,
                                       std::string_view space_id);

std::optional<Folder> GetFolderById(const PrefService* prefs,
                                    std::string_view folder_id);

bool FindFolderItemLocation(const PrefService* prefs,
                            std::string_view item_id,
                            std::string* out_folder_id,
                            FolderItem* out_item = nullptr);

std::string CreateFolder(PrefService* prefs,
                         std::string_view space_id,
                         std::u16string name,
                         SkColor color);

void UpdateFolder(PrefService* prefs,
                  std::string_view folder_id,
                  std::u16string name,
                  SkColor color);

void SetFolderCollapsed(PrefService* prefs,
                        std::string_view folder_id,
                        bool collapsed);

void DeleteFolder(PrefService* prefs, std::string_view folder_id);

std::string AddItemToFolder(PrefService* prefs,
                            std::string_view folder_id,
                            const GURL& url,
                            std::u16string title,
                            std::string group_id = {},
                            std::u16string group_title = {},
                            SkColor group_color = SK_ColorTRANSPARENT,
                            std::string split_id = {});

std::vector<std::string> AddItemsToFolder(
    PrefService* prefs,
    std::string_view folder_id,
    std::vector<NewFolderItem> new_items,
    std::optional<size_t> insert_index = std::nullopt);

void SetFolderItemsSplitId(PrefService* prefs,
                           std::string_view folder_id,
                           const std::vector<std::string>& ordered_item_ids,
                           std::string_view split_id);

void ClearFolderSplitId(PrefService* prefs,
                        std::string_view folder_id,
                        std::string_view split_id);

void RemoveItemFromFolder(PrefService* prefs,
                          std::string_view folder_id,
                          std::string_view item_id);

// Removes every item in `item_ids` from `folder_id` with a single pref write
// (one observer notification). Splits left with fewer than two members are
// dissolved.
void RemoveItemsFromFolder(PrefService* prefs,
                           std::string_view folder_id,
                           const std::vector<std::string>& item_ids);

void MoveItemWithinFolder(PrefService* prefs,
                          std::string_view folder_id,
                          std::string_view item_id,
                          size_t new_index);

void MoveItemToFolder(PrefService* prefs,
                      std::string_view source_folder_id,
                      std::string_view target_folder_id,
                      std::string_view item_id,
                      std::optional<size_t> insert_index = std::nullopt);

void MoveFolderToSpace(PrefService* prefs,
                       std::string_view folder_id,
                       std::string_view target_space_id);

void ReorderFolderInSpace(PrefService* prefs,
                          std::string_view folder_id,
                          int delta);

// Per-WebContents ownership tag binding a live tab to a specific folder item
// so folder tabs stay separate from the main unpinned tab list and independent
// of any other tab open to the same URL.
void SetWebContentsFolderItemId(content::WebContents* contents,
                                std::string item_id);
std::string GetWebContentsFolderItemId(const content::WebContents* contents);
bool IsFolderTab(tabs::ConstChildPtr node);

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_FOLDERS_MODEL_H_
