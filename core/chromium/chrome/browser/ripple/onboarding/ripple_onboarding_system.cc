// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/onboarding/ripple_onboarding_system.h"

#include <string>
#include <utility>
#include <vector>

#include "base/environment.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/path_service.h"
#include "base/strings/string_split.h"
#include "base/task/thread_pool.h"
#include "build/build_config.h"
#include "ui/gfx/geometry/rect.h"

namespace ripple {

namespace {

// Where agent CLIs usually land: $PATH as the browser sees it (a GUI app on
// macOS gets a short one), plus the install locations of the common
// installers (Homebrew, npm/pnpm/bun globals, the vendors' own scripts).
std::vector<base::FilePath> SearchDirs() {
  std::vector<base::FilePath> dirs;
  std::unique_ptr<base::Environment> env = base::Environment::Create();
  if (std::optional<std::string> path = env->GetVar("PATH")) {
    for (const auto& dir : base::SplitString(*path, ":", base::TRIM_WHITESPACE,
                                             base::SPLIT_WANT_NONEMPTY)) {
      dirs.emplace_back(dir);
    }
  }
  dirs.emplace_back("/opt/homebrew/bin");
  dirs.emplace_back("/usr/local/bin");

  base::FilePath home;
  if (base::PathService::Get(base::DIR_HOME, &home)) {
    for (const char* rel :
         {".local/bin", ".npm-global/bin", ".bun/bin", ".opencode/bin",
          ".codex/bin", "Library/pnpm", ".volta/bin"}) {
      dirs.push_back(home.Append(rel));
    }
  }
  return dirs;
}

bool HasExecutable(const std::vector<base::FilePath>& dirs,
                   const char* name) {
  for (const auto& dir : dirs) {
    if (base::PathExists(dir.Append(name))) {
      return true;
    }
  }
  return false;
}

base::DictValue DetectOnBlockingThread() {
  const std::vector<base::FilePath> dirs = SearchDirs();
  bool antigravity = HasExecutable(dirs, "antigravity");
#if BUILDFLAG(IS_MAC)
  base::FilePath home;
  antigravity =
      antigravity ||
      base::PathExists(base::FilePath("/Applications/Antigravity.app")) ||
      (base::PathService::Get(base::DIR_HOME, &home) &&
       base::PathExists(home.Append("Applications/Antigravity.app")));
#endif
  return base::DictValue()
      .Set("codex", HasExecutable(dirs, "codex"))
      .Set("opencode", HasExecutable(dirs, "opencode"))
      .Set("antigravity", antigravity);
}

}  // namespace

void DetectAgentClis(base::OnceCallback<void(base::DictValue)> callback) {
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE,
      {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
       base::TaskShutdownBehavior::CONTINUE_ON_SHUTDOWN},
      base::BindOnce(&DetectOnBlockingThread), std::move(callback));
}

#if !BUILDFLAG(IS_MAC)
void AddRippleToDock() {}
void SetRippleLaunchAtLogin(bool) {}
void GetAppIcons(std::vector<std::string>,
                 int,
                 base::OnceCallback<void(base::DictValue)> callback) {
  std::move(callback).Run(base::DictValue());
}
std::string GetSystemDefaultBrowserName() {
  return std::string();
}
void AnimateOnboardingWindowOut(gfx::NativeWindow,
                                const gfx::Rect&,
                                base::OnceClosure done) {
  std::move(done).Run();
}
#endif

}  // namespace ripple
