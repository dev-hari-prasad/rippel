// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_MEDIA_LIBRARY_H_
#define CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_MEDIA_LIBRARY_H_

#include <cstdint>
#include <string>
#include <vector>

#include "base/files/file_path.h"
#include "base/functional/callback_forward.h"
#include "base/time/time.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/image/image_skia.h"

namespace ripple {

enum class MediaCategory {
  kAll,
  kImages,
  kDocs,
  kOther,
};

struct MediaFileItem {
  MediaFileItem();
  MediaFileItem(const MediaFileItem&);
  MediaFileItem& operator=(const MediaFileItem&);
  MediaFileItem(MediaFileItem&&);
  MediaFileItem& operator=(MediaFileItem&&);
  ~MediaFileItem();

  base::FilePath path;
  std::u16string name;
  std::u16string lower_name;
  std::string ext;
  std::string lower_ext;
  int64_t size_bytes = 0;
  base::Time modified;
  MediaCategory category = MediaCategory::kOther;
};

// Fetches recent user files & media (cached in memory for instant reopening,
// refreshed asynchronously via Spotlight MDQuery on macOS or Downloads scan).
// `callback` runs on the caller's sequence.
void QueryMediaLibrary(
    bool force_refresh,
    base::OnceCallback<void(std::vector<MediaFileItem>)> callback);

// Filters `items` in memory by `category` and case-insensitive substring `query`.
std::vector<MediaFileItem> FilterMediaItems(
    const std::vector<MediaFileItem>& items,
    MediaCategory category,
    const std::u16string& query);

// Asynchronously generates a crisp thumbnail/preview for `path` at `size_dip`
// (using macOS QuickLookThumbnailing or file icon fallback), caching recent
// thumbnails in a bounded in-memory LRU keyed by path, size and mtime.
// `callback` runs on the caller's sequence. This overload stats the file on a
// worker thread first to learn its modification time.
void LoadMediaThumbnail(const base::FilePath& path,
                        const gfx::Size& size_dip,
                        base::OnceCallback<void(gfx::ImageSkia)> callback);

// Same as above, but uses the caller-supplied modification time (e.g.
// `MediaFileItem::modified`) so a cache hit is answered synchronously.
void LoadMediaThumbnail(const base::FilePath& path,
                        base::Time modified,
                        const gfx::Size& size_dip,
                        base::OnceCallback<void(gfx::ImageSkia)> callback);

// Formats e.g. "PNG · 1.4 MB · 2m ago".
std::u16string FormatMediaSubtitle(const MediaFileItem& item);

// Formats human-readable byte size (e.g. "1.4 MB").
std::u16string FormatMediaSize(int64_t bytes);

// Native OS actions for the file viewer.
void OpenMediaFile(const base::FilePath& path);
void RevealMediaFile(const base::FilePath& path);
void CopyMediaFileToClipboard(const base::FilePath& path);

// Platform backend hooks implemented in ripple_media_library_mac.mm (or
// fallback in ripple_media_library.cc on other platforms).
std::vector<MediaFileItem> IndexMediaFilesBlocking();
// `callback` runs on the calling sequence (it may be dropped, never leaked, if
// the platform never produces a thumbnail).
void GenerateMediaThumbnailPlatform(
    const base::FilePath& path,
    const gfx::Size& size_dip,
    base::OnceCallback<void(gfx::ImageSkia)> callback);

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_MEDIA_LIBRARY_H_
