// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/onboarding/ripple_onboarding_system.h"

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#import <ServiceManagement/ServiceManagement.h>

#include <algorithm>

#include "base/apple/bundle_locations.h"
#include "base/apple/foundation_util.h"
#include "base/base64.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/sys_string_conversions.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/logging.h"
#include "base/task/thread_pool.h"
#include "chrome/browser/mac/dock.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/mac/coordinate_conversion.h"

namespace ripple {

namespace {

constexpr base::TaskTraits kBlocking = {
    base::MayBlock(), base::TaskPriority::USER_VISIBLE,
    base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN};

void AddToDockBlocking() {
  dock::AddIcon(base::apple::OuterBundle().bundlePath, nil);
}

void SetLaunchAtLoginBlocking(bool enabled) {
  if (@available(macOS 13.0, *)) {
    SMAppService* service = SMAppService.mainAppService;
    NSError* error = nil;
    const bool registered = service.status == SMAppServiceStatusEnabled;
    if (enabled && !registered) {
      [service registerAndReturnError:&error];
    } else if (!enabled && registered) {
      [service unregisterAndReturnError:&error];
    }
    if (error) {
      LOG(WARNING) << "Ripple login item: "
                   << error.localizedDescription.UTF8String;
    }
  }
}

// Finds "<name>.app" in the places apps live. The importer's names don't
// always match the app's ("Mozilla Firefox" is Firefox.app), so it also
// tries the name without its leading words, and with " Browser" added
// ("Brave" is Brave Browser.app). No per-browser table to keep up to date.
NSString* FindApp(const std::string& name) {
  std::vector<std::string> candidates;
  const std::vector<std::string> words = base::SplitString(
      name, " ", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  for (size_t i = 0; i < words.size(); ++i) {
    std::string tail = base::JoinString(
        base::span(words).subspan(i), " ");
    candidates.push_back(tail);
    candidates.push_back(tail + " Browser");
  }
  NSArray<NSString*>* dirs = @[
    @"/Applications", [NSHomeDirectory() stringByAppendingPathComponent:@"Applications"],
    @"/System/Applications",
    @"/System/Volumes/Preboot/Cryptexes/App/System/Applications",
  ];
  NSFileManager* fm = NSFileManager.defaultManager;
  for (const std::string& candidate : candidates) {
    NSString* file = [base::SysUTF8ToNSString(candidate)
        stringByAppendingPathExtension:@"app"];
    for (NSString* dir in dirs) {
      NSString* path = [dir stringByAppendingPathComponent:file];
      if ([fm fileExistsAtPath:path]) {
        return path;
      }
    }
  }
  return nil;
}

std::string IconDataUrl(NSString* app_path, int px) {
  NSImage* icon = [NSWorkspace.sharedWorkspace iconForFile:app_path];
  NSBitmapImageRep* rep = [[NSBitmapImageRep alloc]
      initWithBitmapDataPlanes:nullptr
                    pixelsWide:px
                    pixelsHigh:px
                 bitsPerSample:8
               samplesPerPixel:4
                      hasAlpha:YES
                      isPlanar:NO
                colorSpaceName:NSDeviceRGBColorSpace
                   bytesPerRow:0
                  bitsPerPixel:0];
  if (!icon || !rep) {
    return std::string();
  }
  [NSGraphicsContext saveGraphicsState];
  NSGraphicsContext.currentContext =
      [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
  [icon drawInRect:NSMakeRect(0, 0, px, px)
          fromRect:NSZeroRect
         operation:NSCompositingOperationCopy
          fraction:1.0];
  [NSGraphicsContext restoreGraphicsState];
  NSData* png = [rep representationUsingType:NSBitmapImageFileTypePNG
                                  properties:@{}];
  if (!png.length) {
    return std::string();
  }
  return "data:image/png;base64," +
         base::Base64Encode(base::apple::NSDataToSpan(png));
}

base::DictValue GetAppIconsBlocking(std::vector<std::string> names, int px) {
  base::DictValue icons;
  @autoreleasepool {
    for (const std::string& name : names) {
      if (NSString* path = FindApp(name)) {
        std::string url = IconDataUrl(path, px);
        if (!url.empty()) {
          icons.Set(name, std::move(url));
        }
      }
    }
  }
  return icons;
}

}  // namespace

void GetAppIcons(std::vector<std::string> names,
                 int px,
                 base::OnceCallback<void(base::DictValue)> callback) {
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, kBlocking,
      base::BindOnce(&GetAppIconsBlocking, std::move(names),
                     std::clamp(px, 16, 256)),
      std::move(callback));
}

std::string GetSystemDefaultBrowserName() {
  @autoreleasepool {
    NSURL* https_url = [NSURL URLWithString:@"https://"];
    NSURL* app_url =
        [NSWorkspace.sharedWorkspace URLForApplicationToOpenURL:https_url];
    if (!app_url) {
      return std::string();
    }
    NSBundle* bundle = [NSBundle bundleWithURL:app_url];
    NSString* name =
        [bundle objectForInfoDictionaryKey:@"CFBundleDisplayName"]
            ?: [bundle objectForInfoDictionaryKey:@"CFBundleName"]
            ?: app_url.lastPathComponent.stringByDeletingPathExtension;
    return name ? base::SysNSStringToUTF8(name) : std::string();
  }
}

void AddRippleToDock() {
  base::ThreadPool::PostTask(FROM_HERE, kBlocking,
                             base::BindOnce(&AddToDockBlocking));
}

void SetRippleLaunchAtLogin(bool enabled) {
  base::ThreadPool::PostTask(
      FROM_HERE, kBlocking, base::BindOnce(&SetLaunchAtLoginBlocking, enabled));
}

void AnimateOnboardingWindowOut(gfx::NativeWindow native_window,
                                const gfx::Rect& target,
                                base::OnceClosure done) {
  NSWindow* window = native_window.GetNativeNSWindow();
  if (!window || target.IsEmpty() ||
      NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion) {
    std::move(done).Run();
    return;
  }
  // Blocks copy __block C++ captures, and OnceClosure is move-only, so the
  // callback rides along on the heap until the animation ends.
  base::OnceClosure* completion = new base::OnceClosure(std::move(done));
  // Ease-in: slow to start, then rushing outward like the page's dive.
  [NSAnimationContext
      runAnimationGroup:^(NSAnimationContext* context) {
        context.duration = 0.46;
        context.timingFunction = [CAMediaTimingFunction
            functionWithControlPoints:0.55 :0.0 :0.25 :1.0];
        context.allowsImplicitAnimation = YES;
        [window.animator setFrame:gfx::ScreenRectToNSRect(target) display:YES];
        window.animator.alphaValue = 0.0;
      }
      completionHandler:^{
        std::move(*completion).Run();
        delete completion;
      }];
}

}  // namespace ripple
