// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/sidebar/ripple_media_library.h"

#import <AppKit/AppKit.h>
#import <CoreServices/CoreServices.h>
#import <Foundation/Foundation.h>
#import <QuickLookThumbnailing/QuickLookThumbnailing.h>

#include <string>
#include <utility>
#include <vector>

#include "base/apple/foundation_util.h"
#include "base/apple/scoped_cftyperef.h"
#include "base/files/file_enumerator.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/functional/callback_helpers.h"
#include "base/path_service.h"
#include "base/strings/string_util.h"
#include "base/strings/sys_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/common/chrome_paths.h"
#include "ui/gfx/image/image_skia_util_mac.h"

namespace ripple {

namespace {

bool ShouldSkipPath(const std::string& path) {
  if (path.empty()) {
    return true;
  }
  // Skip system/cache/dev directories and app bundles.
  static constexpr const char* kSkipSubstrings[] = {
      "/Library/",
      "/.Trash/",
      "/node_modules/",
      "/.git/",
      "/.cache/",
      "/.npm/",
      "/.gemini/",
      "/out/Dev/",
      "/out/Default/",
      ".app/",
      ".framework/",
  };
  for (const char* needle : kSkipSubstrings) {
    if (path.find(needle) != std::string::npos) {
      return true;
    }
  }
  // Skip hidden dotfiles/folders.
  if (path.find("/.") != std::string::npos) {
    return true;
  }
  return false;
}

MediaFileItem MakeItemFromPath(const base::FilePath& path,
                               int64_t size_bytes,
                               base::Time modified) {
  MediaFileItem item;
  item.path = path;
  item.name = path.BaseName().LossyDisplayName();
  std::string ext = path.Extension();
  if (!ext.empty() && ext[0] == '.') {
    ext.erase(0, 1);
  }
  item.ext = ext;
  item.size_bytes = size_bytes;
  item.modified = modified;
  return item;
}

}  // namespace

std::vector<MediaFileItem> IndexMediaFilesBlocking() {
  std::vector<MediaFileItem> items;
  @autoreleasepool {
    // Query Apple's pre-built Spotlight index (mds) across user home:
    // sub-20ms, zero filesystem crawling CPU, and avoids multi-folder TCC
    // permission storms.
    CFStringRef query_str = CFSTR(
        "(kMDItemContentTypeTree == 'public.image' || "
        "kMDItemContentTypeTree == 'public.movie' || "
        "kMDItemContentTypeTree == 'public.audio' || "
        "kMDItemContentTypeTree == 'public.composite-content' || "
        "kMDItemContentTypeTree == 'public.archive' || "
        "kMDItemContentTypeTree == 'public.text') && "
        "kMDItemFSInvisible == 0");
    NSArray* value_attrs = @[
      (__bridge id)kMDItemPath,
      (__bridge id)kMDItemFSSize,
      (__bridge id)kMDItemFSContentChangeDate,
    ];
    NSArray* sort_attrs = @[ (__bridge id)kMDItemFSContentChangeDate ];

    base::apple::ScopedCFTypeRef<MDQueryRef> query(MDQueryCreate(
        kCFAllocatorDefault, query_str, (__bridge CFArrayRef)value_attrs,
        (__bridge CFArrayRef)sort_attrs));

    if (query) {
      MDQuerySetSearchScope(query.get(),
                            (__bridge CFArrayRef)@[ (__bridge id)kMDQueryScopeHome ],
                            0);
      MDQuerySetSortOptionFlagsForAttribute(query.get(),
                                            kMDItemFSContentChangeDate,
                                            kMDQueryReverseSortOrderFlag);
      MDQuerySetMaxCount(query.get(), 450);

      if (MDQueryExecute(query.get(), kMDQuerySynchronous)) {
        const CFIndex count = MDQueryGetResultCount(query.get());
        items.reserve(static_cast<size_t>(count));
        for (CFIndex i = 0; i < count; ++i) {
          MDItemRef md_item = static_cast<MDItemRef>(
              const_cast<void*>(MDQueryGetResultAtIndex(query.get(), i)));
          if (!md_item) {
            continue;
          }
          base::apple::ScopedCFTypeRef<CFTypeRef> path_ref(
              MDItemCopyAttribute(md_item, kMDItemPath));
          if (!path_ref || CFGetTypeID(path_ref.get()) != CFStringGetTypeID()) {
            continue;
          }
          std::string utf8_path = base::SysCFStringRefToUTF8(
              static_cast<CFStringRef>(path_ref.get()));
          if (ShouldSkipPath(utf8_path)) {
            continue;
          }

          int64_t size_bytes = -1;
          base::apple::ScopedCFTypeRef<CFTypeRef> size_ref(
              MDItemCopyAttribute(md_item, kMDItemFSSize));
          if (size_ref && CFGetTypeID(size_ref.get()) == CFNumberGetTypeID()) {
            CFNumberGetValue(static_cast<CFNumberRef>(size_ref.get()),
                             kCFNumberSInt64Type, &size_bytes);
          }

          base::Time modified;
          base::apple::ScopedCFTypeRef<CFTypeRef> date_ref(
              MDItemCopyAttribute(md_item, kMDItemFSContentChangeDate));
          if (date_ref && CFGetTypeID(date_ref.get()) == CFDateGetTypeID()) {
            const CFAbsoluteTime abs =
                CFDateGetAbsoluteTime(static_cast<CFDateRef>(date_ref.get()));
            modified = base::Time::FromCFAbsoluteTime(abs);
          }

          items.push_back(MakeItemFromPath(
              base::FilePath(std::move(utf8_path)), size_bytes, modified));
          if (items.size() >= 250) {
            break;
          }
        }
      }
    }

    // Fallback to ~/Downloads (single basic TCC permission) if Spotlight is
    // disabled or returned nothing.
    if (items.empty()) {
      base::FilePath downloads;
      if (base::PathService::Get(chrome::DIR_DEFAULT_DOWNLOADS, &downloads)) {
        base::FileEnumerator e(downloads, /*recursive=*/false,
                               base::FileEnumerator::FILES);
        for (base::FilePath p = e.Next(); !p.empty(); p = e.Next()) {
          if (base::StartsWith(p.BaseName().value(), ".")) {
            continue;
          }
          base::FileEnumerator::FileInfo info = e.GetInfo();
          items.push_back(MakeItemFromPath(p, info.GetSize(),
                                           info.GetLastModifiedTime()));
          if (items.size() >= 250) {
            break;
          }
        }
      }
    }
  }
  return items;
}

void GenerateMediaThumbnailPlatform(
    const base::FilePath& path,
    const gfx::Size& size_dip,
    base::OnceCallback<void(gfx::ImageSkia)> callback) {
  @autoreleasepool {
    NSURL* url = base::apple::FilePathToNSURL(path);
    if (!url) {
      std::move(callback).Run(gfx::ImageSkia());
      return;
    }

    const CGFloat scale =
        NSScreen.mainScreen ? NSScreen.mainScreen.backingScaleFactor : 2.0;
    QLThumbnailGenerationRequest* req = [[QLThumbnailGenerationRequest alloc]
        initWithFileAtURL:url
                     size:CGSizeMake(size_dip.width(), size_dip.height())
                    scale:scale
      representationTypes:QLThumbnailGenerationRequestRepresentationTypeAll];

    // The block owns the callback (via a __block OnceCallback inside
    // CallbackToBlock), so if QuickLook never calls the completion handler the
    // callback is destroyed with the block instead of leaking.
    void (^done)(gfx::ImageSkia) = base::CallbackToBlock(std::move(callback));
    scoped_refptr<base::SequencedTaskRunner> reply_runner =
        base::SequencedTaskRunner::GetCurrentDefault();
    NSString* file_path_ns = base::apple::FilePathToNSString(path);

    // QuickLook calls the completion handler on a private background queue.
    // gfx::ImageSkia is sequence-affine and NSWorkspace/NSImage are best used
    // on the main thread, so only take the NSImage on that queue, then hop
    // back to the caller's (UI) sequence to build the ImageSkia there.
    [QLThumbnailGenerator.sharedGenerator
        generateBestRepresentationForRequest:req
                           completionHandler:^(QLThumbnailRepresentation* thumb,
                                               NSError* error) {
                             NSImage* ns_image = thumb ? thumb.NSImage : nil;
                             reply_runner->PostTask(
                                 FROM_HERE, base::BindOnce(^{
                                   NSImage* image = ns_image;
                                   if (!image && file_path_ns) {
                                     image = [NSWorkspace.sharedWorkspace
                                         iconForFile:file_path_ns];
                                   }
                                   gfx::ImageSkia result;
                                   if (image) {
                                     result = gfx::ImageSkiaFromNSImage(image);
                                   }
                                   done(std::move(result));
                                 }));
                           }];
  }
}

void OpenMediaFile(const base::FilePath& path) {
  @autoreleasepool {
    if (NSURL* url = base::apple::FilePathToNSURL(path)) {
      [NSWorkspace.sharedWorkspace openURL:url];
    }
  }
}

void RevealMediaFile(const base::FilePath& path) {
  @autoreleasepool {
    if (NSURL* url = base::apple::FilePathToNSURL(path)) {
      [NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:@[ url ]];
    }
  }
}

void CopyMediaFileToClipboard(const base::FilePath& path) {
  @autoreleasepool {
    if (NSURL* url = base::apple::FilePathToNSURL(path)) {
      NSPasteboard* pb = NSPasteboard.generalPasteboard;
      [pb clearContents];
      [pb writeObjects:@[ url ]];
    }
  }
}

}  // namespace ripple
