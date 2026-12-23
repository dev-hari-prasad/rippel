// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/onboarding/ripple_onboarding_window.h"

#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/json/string_escape.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/scoped_observation.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "chrome/browser/first_run/first_run.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_observer.h"
#include "chrome/browser/ripple/onboarding/ripple_onboarding_system.h"
#include "chrome/browser/ripple/sidebar/ripple_pinned_tab_state.h"
#include "chrome/browser/ui/browser_tabstrip.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/chrome_isolated_world_ids.h"
#include "chrome/common/pref_names.h"
#include "chrome/common/webui_url_constants.h"
#include "components/prefs/pref_service.h"
#include "components/ripple_services/pref_names.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/base_window.h"
#include "ui/views/background.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rounded_corners_f.h"
#include "ui/views/controls/webview/webview.h"
#include "ui/views/widget/widget.h"
#include "ui/views/widget/widget_delegate.h"
#include "url/origin.h"

namespace ripple {

namespace {

// Matches the design in agent-ui/src/onboarding/onboarding.css.
constexpr int kWidth = 960;
constexpr int kHeight = 550;
constexpr float kCornerRadius = 22.f;
constexpr SkColor kBackground = SkColorSetRGB(0x0b, 0x0c, 0x0f);

// Give the first browser window a moment to lay out before floating over it,
// so the popup centers on its final bounds and doesn't race the window
// opening animation.
constexpr base::TimeDelta kShowDelay = base::Milliseconds(350);

class OnboardingPopup : public ProfileObserver {
 public:
  explicit OnboardingPopup(BrowserWindowInterface* browser)
      : browser_(browser) {
    profile_observation_.Observe(browser->GetProfile());
  }
  OnboardingPopup(const OnboardingPopup&) = delete;
  OnboardingPopup& operator=(const OnboardingPopup&) = delete;
  ~OnboardingPopup() override {
    // The widget must go before the delegate it points at.
    profile_observation_.Reset();
    widget_.reset();
    delegate_.reset();
  }

  void OnProfileWillBeDestroyed(Profile* profile) override {
    profile_observation_.Reset();
    // Tear down our WebView before ProfileImpl destroys its BrowserContext.
    widget_.reset();
    delegate_.reset();
    web_view_ = nullptr;
    browser_ = nullptr;
  }

  void Show() {
    Profile* profile = browser_->GetProfile();

    delegate_ = std::make_unique<views::WidgetDelegate>();
    delegate_->SetCanResize(false);
    delegate_->SetCanMaximize(false);
    delegate_->SetCanMinimize(false);
    delegate_->SetShowCloseButton(false);
    delegate_->SetTitle(u"Welcome to Ripple");

    auto web_view = std::make_unique<views::WebView>(profile);
    web_view->SetBackground(views::CreateSolidBackground(kBackground));
    web_view_ = web_view.get();
    delegate_->SetContentsView(std::move(web_view));

    views::Widget::InitParams params(
        views::Widget::InitParams::CLIENT_OWNS_WIDGET,
        views::Widget::InitParams::TYPE_WINDOW_FRAMELESS);
    params.delegate = delegate_.get();
    params.name = "RippleOnboarding";
    params.bounds = CenteredBounds();
    params.rounded_corners = gfx::RoundedCornersF(kCornerRadius);
    params.shadow_type = views::Widget::InitParams::ShadowType::kDrop;
    params.activatable = views::Widget::InitParams::Activatable::kYes;

    widget_ = std::make_unique<views::Widget>();
    widget_->Init(std::move(params));

    // Only the onboarding window should be visible until setup finishes.
    browser_->GetWindow()->Hide();

    web_view_->LoadInitialURL(GURL(chrome::kRippleSetupURL));
    widget_->Show();
    widget_->Activate();
    web_view_->RequestFocus();
  }

  content::WebContents* web_contents() const {
    return web_view_ ? web_view_->web_contents() : nullptr;
  }

  BrowserWindowInterface* browser() const { return browser_; }
  views::Widget* widget() const { return widget_.get(); }
  bool closing() const { return closing_; }
  void set_closing() { closing_ = true; }

 private:
  gfx::Rect CenteredBounds() const {
    gfx::Rect host = browser_->GetWindow()->GetBounds();
    gfx::Rect bounds(kWidth, kHeight);
    bounds.set_origin(gfx::Point(host.x() + (host.width() - kWidth) / 2,
                                 host.y() + (host.height() - kHeight) / 2));
    return bounds;
  }

  raw_ptr<BrowserWindowInterface> browser_;
  base::ScopedObservation<Profile, ProfileObserver> profile_observation_{this};
  std::unique_ptr<views::WidgetDelegate> delegate_;
  std::unique_ptr<views::Widget> widget_;
  raw_ptr<views::WebView> web_view_ = nullptr;
  bool closing_ = false;
};

// Only one first run can be in flight.
std::unique_ptr<OnboardingPopup>& Current() {
  static base::NoDestructor<std::unique_ptr<OnboardingPopup>> popup;
  return *popup;
}

void ShowNow(base::WeakPtr<BrowserWindowInterface> browser) {
  if (!browser || Current()) {
    return;
  }
  Current() = std::make_unique<OnboardingPopup>(browser.get());
  Current()->Show();
}

// Pins `url` as a sidebar Favorite (a pinned tab remembering its home URL).
void PinFavorite(BrowserWindowInterface* browser, const GURL& url) {
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
    return;
  }
  content::WebContents* contents =
      chrome::AddAndReturnTabAt(browser, url, /*index=*/-1,
                                /*foreground=*/false, /*group=*/std::nullopt,
                                /*pinned=*/true);
  if (contents) {
    SetPinnedTabUrl(contents, url);
  }
}

// The New Tab page lives on the agent-ui origin and keeps its composer
// model in localStorage. Write the choice there from an isolated world
// (same origin storage, no access to page script) and reload so the
// composer picks it up.
void HandAgentToNewTabPage(BrowserWindowInterface* browser,
                           const std::string& agent_model) {
  if (agent_model.empty()) {
    return;
  }
  const std::string ntp_override =
      browser->GetProfile()->GetPrefs()->GetString(
          prefs::kNewTabPageLocationOverride);
  if (ntp_override.empty()) {
    return;
  }
  const url::Origin ntp_origin = url::Origin::Create(GURL(ntp_override));

  TabStripModel* tabs = browser->GetTabStripModel();
  for (int i = 0; i < tabs->count(); ++i) {
    content::WebContents* contents = tabs->GetWebContentsAt(i);
    content::RenderFrameHost* frame = contents->GetPrimaryMainFrame();
    if (!frame || frame->GetLastCommittedOrigin() != ntp_origin) {
      continue;
    }
    std::string quoted;
    base::EscapeJSONString(agent_model, /*put_in_quotes=*/true, &quoted);
    frame->ExecuteJavaScriptInIsolatedWorld(
        base::UTF8ToUTF16(base::StrCat(
            {"localStorage.setItem('ripple_ntp_model', ", quoted,
             "); location.reload();"})),
        base::NullCallback(), ISOLATED_WORLD_ID_CHROME_INTERNAL);
  }
}

}  // namespace

OnboardingChoices::OnboardingChoices() = default;
OnboardingChoices::OnboardingChoices(OnboardingChoices&&) = default;
OnboardingChoices& OnboardingChoices::operator=(OnboardingChoices&&) = default;
OnboardingChoices::~OnboardingChoices() = default;

void MaybeShowOnboarding(BrowserWindowInterface* browser) {
  if (!browser || !first_run::IsChromeFirstRun()) {
    return;
  }
  Profile* profile = browser->GetProfile();
  if (profile->IsOffTheRecord() || profile->IsGuestSession()) {
    return;
  }
  if (profile->GetPrefs()->GetBoolean(prefs::kRippleDidOnboarding)) {
    return;
  }

  base::SingleThreadTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE, base::BindOnce(&ShowNow, browser->GetWeakPtr()),
      kShowDelay);
}

void FinishOnboarding(content::WebContents* contents,
                      OnboardingChoices choices) {
  std::unique_ptr<OnboardingPopup>& popup = Current();
  if (!popup || popup->web_contents() != contents || popup->closing()) {
    return;
  }
  popup->set_closing();

  BrowserWindowInterface* browser = popup->browser();
  browser->GetProfile()->GetPrefs()->SetBoolean(prefs::kRippleDidOnboarding,
                                                true);

  for (const GURL& url : choices.pinned) {
    PinFavorite(browser, url);
  }
  HandAgentToNewTabPage(browser, choices.agent_model);

  // Show the browser window underneath so the popup's 460ms zoom-and-fade
  // reveals and lands directly inside it.
  browser->GetWindow()->Show();

  // The page has started its dive; grow the popup out to the browser window
  // while it fades, then close it.
  views::Widget* widget = popup->widget();
  AnimateOnboardingWindowOut(
      widget->GetNativeWindow(), browser->GetWindow()->GetBounds(),
      base::BindOnce(
          [](base::WeakPtr<BrowserWindowInterface> browser) {
            // Close outside the animation callback's stack.
            base::SingleThreadTaskRunner::GetCurrentDefault()->DeleteSoon(
                FROM_HERE, std::move(Current()));
            if (browser) {
              browser->GetWindow()->Activate();
            }
          },
          browser->GetWeakPtr()));
}

}  // namespace ripple
