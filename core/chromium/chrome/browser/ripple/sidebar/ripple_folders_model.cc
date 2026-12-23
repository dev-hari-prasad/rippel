// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/sidebar/ripple_folders_model.h"

#include <algorithm>
#include <set>
#include <utility>

#include "base/strings/utf_string_conversions.h"
#include "base/supports_user_data.h"
#include "base/uuid.h"
#include "base/values.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"

namespace ripple {

namespace {

constexpr char kKeyId[] = "id";
constexpr char kKeySpaceId[] = "space_id";
constexpr char kKeyName[] = "name";
constexpr char kKeyColor[] = "color";
constexpr char kKeyCollapsed[] = "collapsed";
constexpr char kKeyItems[] = "items";
constexpr char kKeyUrl[] = "url";
constexpr char kKeyTitle[] = "title";
constexpr char kKeyGroupId[] = "group_id";
constexpr char kKeyGroupTitle[] = "group_title";
constexpr char kKeyGroupColor[] = "group_color";
constexpr char kKeySplitId[] = "split_id";

constexpr char kFolderItemUserDataKey[] = "ripple_folder_item_id";

class FolderItemUserData : public base::SupportsUserData::Data {
 public:
  explicit FolderItemUserData(std::string item_id)
      : item_id_(std::move(item_id)) {}
  const std::string& item_id() const { return item_id_; }

 private:
  std::string item_id_;
};

std::optional<Folder> ParseFolder(const base::Value& value) {
  const base::DictValue* dict = value.GetIfDict();
  if (!dict) {
    return std::nullopt;
  }
  const std::string* id = dict->FindString(kKeyId);
  if (!id || id->empty()) {
    return std::nullopt;
  }
  Folder folder;
  folder.id = *id;
  if (const std::string* space_id = dict->FindString(kKeySpaceId)) {
    folder.space_id = *space_id;
  }
  if (const std::string* name = dict->FindString(kKeyName)) {
    folder.name = base::UTF8ToUTF16(*name);
  }
  if (std::optional<int> color = dict->FindInt(kKeyColor)) {
    folder.color = static_cast<SkColor>(static_cast<uint32_t>(*color));
  }
  folder.collapsed = dict->FindBool(kKeyCollapsed).value_or(false);

  if (const base::ListValue* items = dict->FindList(kKeyItems)) {
    for (const base::Value& item_val : *items) {
      const base::DictValue* item_dict = item_val.GetIfDict();
      if (!item_dict) {
        continue;
      }
      const std::string* item_id = item_dict->FindString(kKeyId);
      const std::string* url_str = item_dict->FindString(kKeyUrl);
      if (!item_id || !url_str) {
        continue;
      }
      GURL url(*url_str);
      if (!url.is_valid()) {
        continue;
      }
      FolderItem item;
      item.id = *item_id;
      item.url = std::move(url);
      if (const std::string* title = item_dict->FindString(kKeyTitle)) {
        item.title = base::UTF8ToUTF16(*title);
      }
      if (const std::string* gid = item_dict->FindString(kKeyGroupId)) {
        item.group_id = *gid;
      }
      if (const std::string* gtitle = item_dict->FindString(kKeyGroupTitle)) {
        item.group_title = base::UTF8ToUTF16(*gtitle);
      }
      if (std::optional<int> gcolor = item_dict->FindInt(kKeyGroupColor)) {
        item.group_color = static_cast<SkColor>(static_cast<uint32_t>(*gcolor));
      }
      if (const std::string* sid = item_dict->FindString(kKeySplitId)) {
        item.split_id = *sid;
      }
      folder.items.push_back(std::move(item));
    }
  }
  return folder;
}

std::vector<size_t> CollectItemOrSplitIndices(const base::ListValue& items,
                                                std::string_view item_id) {
  std::vector<size_t> indices;
  size_t found_index = items.size();
  std::string split_id;
  for (size_t i = 0; i < items.size(); ++i) {
    const base::DictValue* item_dict = items[i].GetIfDict();
    const std::string* cur_id =
        item_dict ? item_dict->FindString(kKeyId) : nullptr;
    if (cur_id && *cur_id == item_id) {
      found_index = i;
      if (const std::string* sid = item_dict->FindString(kKeySplitId)) {
        split_id = *sid;
      }
      break;
    }
  }
  if (found_index >= items.size()) {
    return indices;
  }
  if (split_id.empty()) {
    indices.push_back(found_index);
    return indices;
  }
  for (size_t i = 0; i < items.size(); ++i) {
    const base::DictValue* item_dict = items[i].GetIfDict();
    const std::string* sid =
        item_dict ? item_dict->FindString(kKeySplitId) : nullptr;
    if (sid && *sid == split_id) {
      indices.push_back(i);
    }
  }
  if (indices.empty()) {
    indices.push_back(found_index);
  }
  return indices;
}

bool AnyItemHasSplitId(const base::ListValue& folders,
                       std::string_view folder_id,
                       std::string_view split_id) {
  for (const base::Value& value : folders) {
    const base::DictValue* dict = value.GetIfDict();
    if (!dict) {
      continue;
    }
    const std::string* id = dict->FindString(kKeyId);
    if (!folder_id.empty() && (!id || *id != folder_id)) {
      continue;
    }
    const base::ListValue* items = dict->FindList(kKeyItems);
    if (!items) {
      continue;
    }
    for (const base::Value& item_val : *items) {
      const base::DictValue* item_dict = item_val.GetIfDict();
      const std::string* sid =
          item_dict ? item_dict->FindString(kKeySplitId) : nullptr;
      if (sid && *sid == split_id) {
        return true;
      }
    }
  }
  return false;
}

base::DictValue BuildItemDict(const std::string& item_id,
                              const GURL& url,
                              const std::u16string& title,
                              const std::string& group_id,
                              const std::u16string& group_title,
                              SkColor group_color,
                              const std::string& split_id) {
  base::DictValue item_dict;
  item_dict.Set(kKeyId, item_id);
  item_dict.Set(kKeyUrl, url.spec());
  item_dict.Set(kKeyTitle, base::UTF16ToUTF8(title));
  if (!group_id.empty()) {
    item_dict.Set(kKeyGroupId, group_id);
    item_dict.Set(kKeyGroupTitle, base::UTF16ToUTF8(group_title));
    item_dict.Set(kKeyGroupColor, static_cast<int>(group_color));
  }
  if (!split_id.empty()) {
    item_dict.Set(kKeySplitId, split_id);
  }
  return item_dict;
}

}  // namespace

FolderItem::FolderItem() = default;
FolderItem::FolderItem(const FolderItem&) = default;
FolderItem& FolderItem::operator=(const FolderItem&) = default;
FolderItem::FolderItem(FolderItem&&) noexcept = default;
FolderItem& FolderItem::operator=(FolderItem&&) noexcept = default;
FolderItem::~FolderItem() = default;

NewFolderItem::NewFolderItem() = default;
NewFolderItem::NewFolderItem(const NewFolderItem&) = default;
NewFolderItem& NewFolderItem::operator=(const NewFolderItem&) = default;
NewFolderItem::NewFolderItem(NewFolderItem&&) noexcept = default;
NewFolderItem& NewFolderItem::operator=(NewFolderItem&&) noexcept = default;
NewFolderItem::~NewFolderItem() = default;

Folder::Folder() = default;
Folder::Folder(const Folder&) = default;
Folder& Folder::operator=(const Folder&) = default;
Folder::Folder(Folder&&) noexcept = default;
Folder& Folder::operator=(Folder&&) noexcept = default;
Folder::~Folder() = default;

std::vector<Folder> GetFoldersForSpace(const PrefService* prefs,
                                       std::string_view space_id) {
  std::vector<Folder> out;
  if (!prefs) {
    return out;
  }
  const base::ListValue& list = prefs->GetList(kFoldersPref);
  for (const base::Value& value : list) {
    std::optional<Folder> folder = ParseFolder(value);
    if (folder && folder->space_id == space_id) {
      out.push_back(std::move(*folder));
    }
  }
  return out;
}

std::optional<Folder> GetFolderById(const PrefService* prefs,
                                    std::string_view folder_id) {
  if (!prefs) {
    return std::nullopt;
  }
  const base::ListValue& list = prefs->GetList(kFoldersPref);
  for (const base::Value& value : list) {
    std::optional<Folder> folder = ParseFolder(value);
    if (folder && folder->id == folder_id) {
      return folder;
    }
  }
  return std::nullopt;
}

bool FindFolderItemLocation(const PrefService* prefs,
                            std::string_view item_id,
                            std::string* out_folder_id,
                            FolderItem* out_item) {
  if (!prefs || item_id.empty()) {
    return false;
  }
  const base::ListValue& list = prefs->GetList(kFoldersPref);
  for (const base::Value& value : list) {
    std::optional<Folder> folder = ParseFolder(value);
    if (!folder) {
      continue;
    }
    for (const FolderItem& item : folder->items) {
      if (item.id == item_id) {
        if (out_folder_id) {
          *out_folder_id = folder->id;
        }
        if (out_item) {
          *out_item = item;
        }
        return true;
      }
    }
  }
  return false;
}

std::string CreateFolder(PrefService* prefs,
                         std::string_view space_id,
                         std::u16string name,
                         SkColor color) {
  if (!prefs) {
    return std::string();
  }
  const std::string id = base::Uuid::GenerateRandomV4().AsLowercaseString();
  ScopedListPrefUpdate update(prefs, kFoldersPref);
  base::DictValue dict;
  dict.Set(kKeyId, id);
  dict.Set(kKeySpaceId, std::string(space_id));
  dict.Set(kKeyName, base::UTF16ToUTF8(name));
  dict.Set(kKeyColor, static_cast<int>(static_cast<uint32_t>(color)));
  dict.Set(kKeyCollapsed, false);
  dict.Set(kKeyItems, base::ListValue());
  update->Append(std::move(dict));
  return id;
}

void UpdateFolder(PrefService* prefs,
                  std::string_view folder_id,
                  std::u16string name,
                  SkColor color) {
  if (!prefs) {
    return;
  }
  ScopedListPrefUpdate update(prefs, kFoldersPref);
  for (base::Value& value : *update) {
    base::DictValue* dict = value.GetIfDict();
    if (!dict) {
      continue;
    }
    const std::string* id = dict->FindString(kKeyId);
    if (id && *id == folder_id) {
      dict->Set(kKeyName, base::UTF16ToUTF8(name));
      dict->Set(kKeyColor, static_cast<int>(static_cast<uint32_t>(color)));
      return;
    }
  }
}

void SetFolderCollapsed(PrefService* prefs,
                        std::string_view folder_id,
                        bool collapsed) {
  if (!prefs) {
    return;
  }
  ScopedListPrefUpdate update(prefs, kFoldersPref);
  for (base::Value& value : *update) {
    base::DictValue* dict = value.GetIfDict();
    if (!dict) {
      continue;
    }
    const std::string* id = dict->FindString(kKeyId);
    if (id && *id == folder_id) {
      dict->Set(kKeyCollapsed, collapsed);
      return;
    }
  }
}

void DeleteFolder(PrefService* prefs, std::string_view folder_id) {
  if (!prefs) {
    return;
  }
  ScopedListPrefUpdate update(prefs, kFoldersPref);
  update->EraseIf([folder_id](const base::Value& value) {
    const base::DictValue* dict = value.GetIfDict();
    const std::string* id = dict ? dict->FindString(kKeyId) : nullptr;
    return id && *id == folder_id;
  });
}

std::string AddItemToFolder(PrefService* prefs,
                            std::string_view folder_id,
                            const GURL& url,
                            std::u16string title,
                            std::string group_id,
                            std::u16string group_title,
                            SkColor group_color,
                            std::string split_id) {
  NewFolderItem item;
  item.url = url;
  item.title = std::move(title);
  item.group_id = std::move(group_id);
  item.group_title = std::move(group_title);
  item.group_color = group_color;
  item.split_id = std::move(split_id);
  std::vector<NewFolderItem> batch;
  batch.push_back(std::move(item));
  std::vector<std::string> ids =
      AddItemsToFolder(prefs, folder_id, std::move(batch));
  return ids.empty() ? std::string() : ids.front();
}

std::vector<std::string> AddItemsToFolder(
    PrefService* prefs,
    std::string_view folder_id,
    std::vector<NewFolderItem> new_items,
    std::optional<size_t> insert_index) {
  std::vector<std::string> out_ids(new_items.size());
  if (!prefs || new_items.empty()) {
    return out_ids;
  }
  ScopedListPrefUpdate update(prefs, kFoldersPref);
  for (base::Value& value : *update) {
    base::DictValue* dict = value.GetIfDict();
    if (!dict) {
      continue;
    }
    const std::string* id = dict->FindString(kKeyId);
    if (!id || *id != folder_id) {
      continue;
    }
    base::ListValue* items = dict->FindList(kKeyItems);
    if (!items) {
      dict->Set(kKeyItems, base::ListValue());
      items = dict->FindList(kKeyItems);
    }
    size_t pos = insert_index.has_value()
                     ? std::min(*insert_index, items->size())
                     : items->size();
    bool added_any = false;
    for (size_t i = 0; i < new_items.size(); ++i) {
      const NewFolderItem& entry = new_items[i];
      if (!entry.url.is_valid()) {
        continue;
      }
      const std::string new_item_id =
          base::Uuid::GenerateRandomV4().AsLowercaseString();
      base::DictValue item_dict = BuildItemDict(
          new_item_id, entry.url, entry.title, entry.group_id,
          entry.group_title, entry.group_color, entry.split_id);
      if (pos >= items->size()) {
        items->Append(std::move(item_dict));
        pos = items->size();
      } else {
        items->Insert(items->begin() + static_cast<ptrdiff_t>(pos),
                      base::Value(std::move(item_dict)));
        ++pos;
      }
      out_ids[i] = new_item_id;
      added_any = true;
    }
    if (added_any) {
      dict->Set(kKeyCollapsed, false);
    }
    return out_ids;
  }
  return out_ids;
}

void SetFolderItemsSplitId(PrefService* prefs,
                           std::string_view folder_id,
                           const std::vector<std::string>& ordered_item_ids,
                           std::string_view split_id) {
  if (!prefs || ordered_item_ids.empty()) {
    return;
  }
  ScopedListPrefUpdate update(prefs, kFoldersPref);
  for (base::Value& value : *update) {
    base::DictValue* dict = value.GetIfDict();
    if (!dict) {
      continue;
    }
    const std::string* id = dict->FindString(kKeyId);
    if (!id || *id != folder_id) {
      continue;
    }
    base::ListValue* items = dict->FindList(kKeyItems);
    if (!items) {
      return;
    }
    std::set<std::string> id_set(ordered_item_ids.begin(),
                                 ordered_item_ids.end());
    size_t first_pos = items->size();
    for (size_t i = 0; i < items->size(); ++i) {
      base::DictValue* item_dict = (*items)[i].GetIfDict();
      const std::string* cur_id =
          item_dict ? item_dict->FindString(kKeyId) : nullptr;
      if (cur_id && id_set.contains(*cur_id)) {
        if (first_pos == items->size()) {
          first_pos = i;
        }
        if (split_id.empty()) {
          item_dict->Remove(kKeySplitId);
        } else {
          item_dict->Set(kKeySplitId, std::string(split_id));
        }
      }
    }
    if (split_id.empty() || ordered_item_ids.size() < 2 ||
        first_pos >= items->size()) {
      return;
    }
    // Reorder the split items to be contiguous at `first_pos` in the exact
    // order of `ordered_item_ids`.
    std::vector<base::Value> extracted;
    extracted.reserve(ordered_item_ids.size());
    for (const std::string& target_id : ordered_item_ids) {
      for (size_t i = 0; i < items->size(); ++i) {
        const base::DictValue* item_dict = (*items)[i].GetIfDict();
        const std::string* cur_id =
            item_dict ? item_dict->FindString(kKeyId) : nullptr;
        if (cur_id && *cur_id == target_id) {
          extracted.push_back(std::move((*items)[i]));
          items->erase(items->begin() + static_cast<ptrdiff_t>(i));
          if (i < first_pos) {
            --first_pos;
          }
          break;
        }
      }
    }
    size_t insert_pos = std::min(first_pos, items->size());
    for (base::Value& item_val : extracted) {
      items->Insert(items->begin() + static_cast<ptrdiff_t>(insert_pos),
                    std::move(item_val));
      ++insert_pos;
    }
    return;
  }
}

void ClearFolderSplitId(PrefService* prefs,
                        std::string_view folder_id,
                        std::string_view split_id) {
  if (!prefs || split_id.empty()) {
    return;
  }
  // Read-only pass first: opening a ScopedListPrefUpdate always notifies
  // observers (and rebuilds every sidebar), so only write when an item
  // actually carries `split_id`.
  if (!AnyItemHasSplitId(prefs->GetList(kFoldersPref), folder_id, split_id)) {
    return;
  }
  ScopedListPrefUpdate update(prefs, kFoldersPref);
  for (base::Value& value : *update) {
    base::DictValue* dict = value.GetIfDict();
    if (!dict) {
      continue;
    }
    const std::string* id = dict->FindString(kKeyId);
    if (!folder_id.empty() && (!id || *id != folder_id)) {
      continue;
    }
    if (base::ListValue* items = dict->FindList(kKeyItems)) {
      for (base::Value& item_val : *items) {
        if (base::DictValue* item_dict = item_val.GetIfDict()) {
          const std::string* sid = item_dict->FindString(kKeySplitId);
          if (sid && *sid == split_id) {
            item_dict->Remove(kKeySplitId);
          }
        }
      }
    }
  }
}

void RemoveItemFromFolder(PrefService* prefs,
                          std::string_view folder_id,
                          std::string_view item_id) {
  RemoveItemsFromFolder(prefs, folder_id, {std::string(item_id)});
}

void RemoveItemsFromFolder(PrefService* prefs,
                           std::string_view folder_id,
                           const std::vector<std::string>& item_ids) {
  if (!prefs || item_ids.empty()) {
    return;
  }
  const std::set<std::string> id_set(item_ids.begin(), item_ids.end());
  ScopedListPrefUpdate update(prefs, kFoldersPref);
  for (base::Value& value : *update) {
    base::DictValue* dict = value.GetIfDict();
    if (!dict) {
      continue;
    }
    const std::string* id = dict->FindString(kKeyId);
    if (!id || *id != folder_id) {
      continue;
    }
    if (base::ListValue* items = dict->FindList(kKeyItems)) {
      std::set<std::string> removed_split_ids;
      for (const base::Value& item_val : *items) {
        const base::DictValue* item_dict = item_val.GetIfDict();
        const std::string* cur_id =
            item_dict ? item_dict->FindString(kKeyId) : nullptr;
        if (cur_id && id_set.contains(*cur_id)) {
          if (const std::string* sid = item_dict->FindString(kKeySplitId);
              sid && !sid->empty()) {
            removed_split_ids.insert(*sid);
          }
        }
      }
      items->EraseIf([&id_set](const base::Value& item_val) {
        const base::DictValue* item_dict = item_val.GetIfDict();
        const std::string* cur_id =
            item_dict ? item_dict->FindString(kKeyId) : nullptr;
        return cur_id && id_set.contains(*cur_id);
      });
      // A split that drops below two members is no longer a split.
      for (const std::string& removed_split_id : removed_split_ids) {
        size_t remaining = 0;
        for (const base::Value& item_val : *items) {
          const base::DictValue* item_dict = item_val.GetIfDict();
          const std::string* sid =
              item_dict ? item_dict->FindString(kKeySplitId) : nullptr;
          if (sid && *sid == removed_split_id) {
            ++remaining;
          }
        }
        if (remaining < 2) {
          for (base::Value& item_val : *items) {
            if (base::DictValue* item_dict = item_val.GetIfDict()) {
              const std::string* sid = item_dict->FindString(kKeySplitId);
              if (sid && *sid == removed_split_id) {
                item_dict->Remove(kKeySplitId);
              }
            }
          }
        }
      }
    }
    return;
  }
}

void MoveItemWithinFolder(PrefService* prefs,
                          std::string_view folder_id,
                          std::string_view item_id,
                          size_t new_index) {
  if (!prefs) {
    return;
  }
  ScopedListPrefUpdate update(prefs, kFoldersPref);
  for (base::Value& value : *update) {
    base::DictValue* dict = value.GetIfDict();
    if (!dict) {
      continue;
    }
    const std::string* id = dict->FindString(kKeyId);
    if (!id || *id != folder_id) {
      continue;
    }
    base::ListValue* items = dict->FindList(kKeyItems);
    if (!items || items->size() < 2) {
      return;
    }
    std::vector<size_t> group_indices =
        CollectItemOrSplitIndices(*items, item_id);
    if (group_indices.empty()) {
      return;
    }
    size_t shift = 0;
    for (size_t idx : group_indices) {
      if (idx < new_index) {
        ++shift;
      }
    }
    const size_t adjusted_index = new_index - shift;
    std::vector<base::Value> moved(group_indices.size());
    for (size_t k = group_indices.size(); k-- > 0;) {
      const size_t idx = group_indices[k];
      moved[k] = std::move((*items)[idx]);
      items->erase(items->begin() + static_cast<ptrdiff_t>(idx));
    }
    size_t insert_pos = std::min(adjusted_index, items->size());
    for (base::Value& val : moved) {
      items->Insert(items->begin() + static_cast<ptrdiff_t>(insert_pos),
                    std::move(val));
      ++insert_pos;
    }
    return;
  }
}

void MoveItemToFolder(PrefService* prefs,
                      std::string_view source_folder_id,
                      std::string_view target_folder_id,
                      std::string_view item_id,
                      std::optional<size_t> insert_index) {
  if (!prefs || source_folder_id == target_folder_id) {
    return;
  }
  ScopedListPrefUpdate update(prefs, kFoldersPref);
  base::DictValue* source_dict = nullptr;
  base::DictValue* target_dict = nullptr;
  for (base::Value& value : *update) {
    base::DictValue* dict = value.GetIfDict();
    if (!dict) {
      continue;
    }
    const std::string* id = dict->FindString(kKeyId);
    if (!id) {
      continue;
    }
    if (*id == source_folder_id) {
      source_dict = dict;
    } else if (*id == target_folder_id) {
      target_dict = dict;
    }
  }
  if (!source_dict || !target_dict) {
    return;
  }
  base::ListValue* src_items = source_dict->FindList(kKeyItems);
  if (!src_items) {
    return;
  }
  std::vector<size_t> group_indices =
      CollectItemOrSplitIndices(*src_items, item_id);
  if (group_indices.empty()) {
    return;
  }
  std::vector<base::Value> moved(group_indices.size());
  for (size_t k = group_indices.size(); k-- > 0;) {
    const size_t idx = group_indices[k];
    moved[k] = std::move((*src_items)[idx]);
    src_items->erase(src_items->begin() + static_cast<ptrdiff_t>(idx));
  }
  base::ListValue* dst_items = target_dict->FindList(kKeyItems);
  if (!dst_items) {
    target_dict->Set(kKeyItems, base::ListValue());
    dst_items = target_dict->FindList(kKeyItems);
  }
  size_t pos = insert_index.has_value()
                   ? std::min(*insert_index, dst_items->size())
                   : dst_items->size();
  for (base::Value& val : moved) {
    if (pos >= dst_items->size()) {
      dst_items->Append(std::move(val));
      pos = dst_items->size();
    } else {
      dst_items->Insert(dst_items->begin() + static_cast<ptrdiff_t>(pos),
                        std::move(val));
      ++pos;
    }
  }
  target_dict->Set(kKeyCollapsed, false);
}

void MoveFolderToSpace(PrefService* prefs,
                       std::string_view folder_id,
                       std::string_view target_space_id) {
  if (!prefs) {
    return;
  }
  ScopedListPrefUpdate update(prefs, kFoldersPref);
  for (base::Value& value : *update) {
    base::DictValue* dict = value.GetIfDict();
    if (!dict) {
      continue;
    }
    const std::string* id = dict->FindString(kKeyId);
    if (id && *id == folder_id) {
      dict->Set(kKeySpaceId, std::string(target_space_id));
      return;
    }
  }
}

void ReorderFolderInSpace(PrefService* prefs,
                          std::string_view folder_id,
                          int delta) {
  if (!prefs || delta == 0) {
    return;
  }
  ScopedListPrefUpdate update(prefs, kFoldersPref);
  std::string space_id;
  std::vector<size_t> space_indices;
  size_t pos_in_space = 0;
  bool found = false;
  for (size_t i = 0; i < update->size(); ++i) {
    const base::DictValue* dict = (*update)[i].GetIfDict();
    if (!dict) {
      continue;
    }
    const std::string* id = dict->FindString(kKeyId);
    if (id && *id == folder_id) {
      const std::string* sid = dict->FindString(kKeySpaceId);
      space_id = sid ? *sid : std::string();
      found = true;
      break;
    }
  }
  if (!found) {
    return;
  }
  for (size_t i = 0; i < update->size(); ++i) {
    const base::DictValue* dict = (*update)[i].GetIfDict();
    if (!dict) {
      continue;
    }
    const std::string* sid = dict->FindString(kKeySpaceId);
    if ((sid ? *sid : std::string()) == space_id) {
      const std::string* id = dict->FindString(kKeyId);
      if (id && *id == folder_id) {
        pos_in_space = space_indices.size();
      }
      space_indices.push_back(i);
    }
  }
  const int target_pos = static_cast<int>(pos_in_space) + delta;
  if (target_pos < 0 ||
      target_pos >= static_cast<int>(space_indices.size())) {
    return;
  }
  std::swap((*update)[space_indices[pos_in_space]],
            (*update)[space_indices[static_cast<size_t>(target_pos)]]);
}

void SetWebContentsFolderItemId(content::WebContents* contents,
                                std::string item_id) {
  if (!contents) {
    return;
  }
  if (item_id.empty()) {
    contents->RemoveUserData(kFolderItemUserDataKey);
  } else {
    contents->SetUserData(kFolderItemUserDataKey,
                          std::make_unique<FolderItemUserData>(
                              std::move(item_id)));
  }
}

std::string GetWebContentsFolderItemId(const content::WebContents* contents) {
  if (!contents) {
    return std::string();
  }
  auto* data = static_cast<const FolderItemUserData*>(
      contents->GetUserData(kFolderItemUserDataKey));
  return data ? data->item_id() : std::string();
}

bool IsFolderTab(tabs::ConstChildPtr node) {
  if (!std::holds_alternative<tabs::ConstDanglingUntriagedTabInterface>(node)) {
    return false;
  }
  const tabs::TabInterface* tab =
      std::get<tabs::ConstDanglingUntriagedTabInterface>(node).get();
  return tab && !GetWebContentsFolderItemId(tab->GetContents()).empty();
}

}  // namespace ripple
