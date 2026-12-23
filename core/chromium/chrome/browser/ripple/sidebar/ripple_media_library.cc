// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/sidebar/ripple_media_library.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <utility>

#include "base/containers/lru_cache.h"
#include "base/files/file_enumerator.h"
#include "base/files/file.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/i18n/case_conversion.h"
#include "base/no_destructor.h"
#include "base/path_service.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/synchronization/lock.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "build/build_config.h"
#include "chrome/common/chrome_paths.h"
#include "ui/gfx/image/image_skia_rep.h"

namespace ripple {

namespace {

constexpr base::TimeDelta kCacheTtl = base::Seconds(15);
// Keep the thumbnail cache within a 32 MB byte budget instead of an entry
// count so a few large previews cannot blow past memory limits.
constexpr size_t kMaxThumbCacheBytes = 32 * 1024 * 1024;

struct ThumbCacheEntry {
  gfx::ImageSkia image;
  size_t bytes = 0;
};

size_t EstimateImageSkiaBytes(const gfx::ImageSkia& image) {
  size_t total = 0;
  for (const gfx::ImageSkiaRep& rep : image.image_reps()) {
    if (rep.pixel_width() > 0 && rep.pixel_height() > 0) {
      total += static_cast<size_t>(rep.pixel_width()) *
               static_cast<size_t>(rep.pixel_height()) * 4;
    }
  }
  return std::max<size_t>(total, 1);
}

struct MediaCacheState {
  base::Lock lock;
  std::vector<MediaFileItem> items;
  base::Time last_indexed;
  // Values are made thread-safe (MakeThreadSafe) before insertion.
  base::LRUCache<std::string, ThumbCacheEntry> thumb_cache{
      base::LRUCache<std::string, ThumbCacheEntry>::NO_AUTO_EVICT};
  size_t thumb_cache_bytes = 0;
};

MediaCacheState& Cache() {
  static base::NoDestructor<MediaCacheState> state;
  return *state;
}

MediaCategory CategorizeExtension(const std::string& lower_ext) {
  static constexpr std::array<const char*, 12> kImages = {
      "png", "jpg", "jpeg", "webp", "gif", "heic",
      "heif", "avif", "svg", "bmp", "tiff", "tif"};
  static constexpr std::array<const char*, 12> kDocs = {
      "pdf", "doc", "docx", "txt", "md", "rtf",
      "csv", "xls", "xlsx", "ppt", "pptx", "pages"};
  for (const char* e : kImages) {
    if (lower_ext == e) {
      return MediaCategory::kImages;
    }
  }
  for (const char* e : kDocs) {
    if (lower_ext == e) {
      return MediaCategory::kDocs;
    }
  }
  return MediaCategory::kOther;
}

std::u16string FormatRelativeTime(base::Time modified) {
  if (modified.is_null()) {
    return std::u16string();
  }
  const base::TimeDelta delta = base::Time::Now() - modified;
  if (delta < base::Minutes(1)) {
    return u"Just now";
  }
  if (delta < base::Hours(1)) {
    return base::NumberToString16(delta.InMinutes()) + u"m ago";
  }
  if (delta < base::Days(1)) {
    return base::NumberToString16(delta.InHours()) + u"h ago";
  }
  if (delta < base::Days(30)) {
    return base::NumberToString16(delta.InDays()) + u"d ago";
  }
  return base::NumberToString16(delta.InDays() / 30) + u"mo ago";
}

std::vector<MediaFileItem> RefreshIndexWorker() {
  std::vector<MediaFileItem> items = IndexMediaFilesBlocking();
  for (auto& item : items) {
    if (item.lower_ext.empty() && !item.ext.empty()) {
      item.lower_ext = base::ToLowerASCII(item.ext);
    }
    if (item.lower_name.empty() && !item.name.empty()) {
      item.lower_name = base::i18n::ToLower(item.name);
    }
    item.category = CategorizeExtension(item.lower_ext);
  }
  std::sort(items.begin(), items.end(),
            [](const MediaFileItem& a, const MediaFileItem& b) {
              return a.modified > b.modified;
            });
  {
    base::AutoLock lock(Cache().lock);
    Cache().items = items;
    Cache().last_indexed = base::Time::Now();
  }
  return items;
}

std::string ThumbCacheKey(const base::FilePath& path,
                          base::Time modified,
                          const gfx::Size& size) {
  return path.AsUTF8Unsafe() + "#" + base::NumberToString(size.width()) + "x" +
         base::NumberToString(size.height()) + "@" +
         base::NumberToString(
             modified.ToDeltaSinceWindowsEpoch().InMicroseconds());
}

base::Time GetModifiedTimeBlocking(const base::FilePath& path) {
  base::File::Info info;
  if (!base::GetFileInfo(path, &info)) {
    return base::Time();
  }
  return info.last_modified;
}

}  // namespace

MediaFileItem::MediaFileItem() = default;
MediaFileItem::MediaFileItem(const MediaFileItem&) = default;
MediaFileItem& MediaFileItem::operator=(const MediaFileItem&) = default;
MediaFileItem::MediaFileItem(MediaFileItem&&) = default;
MediaFileItem& MediaFileItem::operator=(MediaFileItem&&) = default;
MediaFileItem::~MediaFileItem() = default;

void QueryMediaLibrary(
    bool force_refresh,
    base::OnceCallback<void(std::vector<MediaFileItem>)> callback) {
  std::vector<MediaFileItem> cached;
  bool fresh = false;
  {
    base::AutoLock lock(Cache().lock);
    if (!Cache().items.empty()) {
      cached = Cache().items;
      fresh = !force_refresh &&
              (base::Time::Now() - Cache().last_indexed) < kCacheTtl;
    }
  }
  if (!cached.empty() && fresh) {
    std::move(callback).Run(std::move(cached));
    return;
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE,
      {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
       base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN},
      base::BindOnce(&RefreshIndexWorker), std::move(callback));
}

std::vector<MediaFileItem> FilterMediaItems(
    const std::vector<MediaFileItem>& items,
    MediaCategory category,
    const std::u16string& query) {
  const std::u16string lower_q = base::i18n::ToLower(query);
  const std::string ascii_q = base::UTF16ToUTF8(lower_q);
  std::vector<MediaFileItem> out;
  out.reserve(std::min<size_t>(items.size(), 120));
  for (const auto& item : items) {
    if (category != MediaCategory::kAll && item.category != category) {
      continue;
    }
    if (!lower_q.empty() &&
        item.lower_name.find(lower_q) == std::u16string::npos &&
        item.lower_ext.find(ascii_q) == std::string::npos) {
      continue;
    }
    out.push_back(item);
    if (out.size() >= 120) {
      break;
    }
  }
  return out;
}

void LoadMediaThumbnail(const base::FilePath& path,
                        const gfx::Size& size_dip,
                        base::OnceCallback<void(gfx::ImageSkia)> callback) {
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE,
      {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
       base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN},
      base::BindOnce(&GetModifiedTimeBlocking, path),
      base::BindOnce(
          [](base::FilePath path, gfx::Size size_dip,
             base::OnceCallback<void(gfx::ImageSkia)> callback,
             base::Time modified) {
            LoadMediaThumbnail(path, modified, size_dip, std::move(callback));
          },
          path, size_dip, std::move(callback)));
}

void LoadMediaThumbnail(const base::FilePath& path,
                        base::Time modified,
                        const gfx::Size& size_dip,
                        base::OnceCallback<void(gfx::ImageSkia)> callback) {
  const std::string key = ThumbCacheKey(path, modified, size_dip);
  gfx::ImageSkia hit;
  {
    base::AutoLock lock(Cache().lock);
    auto it = Cache().thumb_cache.Get(key);  // Get() refreshes recency.
    if (it != Cache().thumb_cache.end()) {
      hit = it->second.image;
    }
  }
  if (!hit.isNull()) {
    std::move(callback).Run(std::move(hit));
    return;
  }

  // GenerateMediaThumbnailPlatform() replies on this (the caller's) sequence.
  GenerateMediaThumbnailPlatform(
      path, size_dip,
      base::BindOnce(
          [](std::string key, base::OnceCallback<void(gfx::ImageSkia)> cb,
             gfx::ImageSkia image) {
            if (!image.isNull()) {
              // The cache is shared by every sequence that asks for
              // thumbnails, so the stored image must be thread-safe.
              image.MakeThreadSafe();
              const size_t entry_bytes = EstimateImageSkiaBytes(image);
              base::AutoLock lock(Cache().lock);
              if (entry_bytes <= kMaxThumbCacheBytes) {
                auto existing = Cache().thumb_cache.Peek(key);
                if (existing != Cache().thumb_cache.end()) {
                  Cache().thumb_cache_bytes -= existing->second.bytes;
                  Cache().thumb_cache.Erase(existing);
                }
                while (Cache().thumb_cache_bytes + entry_bytes >
                           kMaxThumbCacheBytes &&
                       !Cache().thumb_cache.empty()) {
                  auto lru = Cache().thumb_cache.rbegin();
                  Cache().thumb_cache_bytes -= lru->second.bytes;
                  Cache().thumb_cache.Erase(lru);
                }
                Cache().thumb_cache_bytes += entry_bytes;
                Cache().thumb_cache.Put(
                    std::move(key), ThumbCacheEntry{image, entry_bytes});
              }
            }
            std::move(cb).Run(std::move(image));
          },
          key, std::move(callback)));
}

std::u16string FormatMediaSize(int64_t bytes) {
  if (bytes < 0) {
    return u"";
  }
  if (bytes < 1024) {
    return base::NumberToString16(bytes) + u" B";
  }
  if (bytes < 1024 * 1024) {
    return base::NumberToString16((bytes + 512) / 1024) + u" KB";
  }
  if (bytes < 1024LL * 1024 * 1024) {
    const int64_t tenths = (bytes * 10 + (512 * 1024)) / (1024 * 1024);
    return base::NumberToString16(tenths / 10) + u"." +
           base::NumberToString16(tenths % 10) + u" MB";
  }
  const int64_t tenths =
      (bytes * 10 + (512LL * 1024 * 1024)) / (1024LL * 1024 * 1024);
  return base::NumberToString16(tenths / 10) + u"." +
         base::NumberToString16(tenths % 10) + u" GB";
}

std::u16string FormatMediaSubtitle(const MediaFileItem& item) {
  std::u16string out;
  if (!item.ext.empty()) {
    out = base::UTF8ToUTF16(base::ToUpperASCII(item.ext));
  }
  const std::u16string sz = FormatMediaSize(item.size_bytes);
  if (!sz.empty()) {
    if (!out.empty()) {
      out += u" · ";
    }
    out += sz;
  }
  const std::u16string rel = FormatRelativeTime(item.modified);
  if (!rel.empty()) {
    if (!out.empty()) {
      out += u" · ";
    }
    out += rel;
  }
  return out;
}

#if !BUILDFLAG(IS_MAC)
std::vector<MediaFileItem> IndexMediaFilesBlocking() {
  std::vector<MediaFileItem> out;
  base::FilePath downloads;
  if (!base::PathService::Get(chrome::DIR_DEFAULT_DOWNLOADS, &downloads)) {
    return out;
  }
  base::FileEnumerator e(downloads, /*recursive=*/false,
                         base::FileEnumerator::FILES);
  for (base::FilePath p = e.Next(); !p.empty(); p = e.Next()) {
    base::FileEnumerator::FileInfo info = e.GetInfo();
    MediaFileItem item;
    item.path = p;
    item.name = p.BaseName().LossyDisplayName();
    std::string ext = p.Extension();
    if (!ext.empty() && ext[0] == '.') {
      ext.erase(0, 1);
    }
    item.ext = ext;
    item.size_bytes = info.GetSize();
    item.modified = info.GetLastModifiedTime();
    out.push_back(std::move(item));
    if (out.size() >= 250) {
      break;
    }
  }
  return out;
}

void GenerateMediaThumbnailPlatform(
    const base::FilePath&,
    const gfx::Size&,
    base::OnceCallback<void(gfx::ImageSkia)> callback) {
  std::move(callback).Run(gfx::ImageSkia());
}

void OpenMediaFile(const base::FilePath&) {}
void RevealMediaFile(const base::FilePath&) {}
void CopyMediaFileToClipboard(const base::FilePath&) {}
#endif  // !BUILDFLAG(IS_MAC)

}  // namespace ripple
