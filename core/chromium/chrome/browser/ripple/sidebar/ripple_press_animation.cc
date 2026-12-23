// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/sidebar/ripple_press_animation.h"

#include <memory>

#include "base/functional/bind.h"
#include "base/scoped_observation.h"
#include "base/time/time.h"
#include "ui/base/class_property.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/layer_animator.h"
#include "ui/gfx/animation/animation.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/views/animation/animation_builder.h"
#include "ui/views/view.h"
#include "ui/views/view_observer.h"
#include "ui/views/view_tracker.h"

namespace ripple {

namespace {

// Tracks whether this helper created the view's layer so it can DestroyLayer()
// once the animation settles without touching caller-owned layers.
DEFINE_UI_CLASS_PROPERTY_KEY(bool, kOwnedAnimationLayerKey, false)

void EnsureOwnedLayer(views::View* view) {
  if (!view->layer()) {
    view->SetPaintToLayer();
    view->layer()->SetFillsBoundsOpaquely(false);
    view->SetProperty(kOwnedAnimationLayerKey, true);
  }
}

void DestroyOwnedLayerIfUnused(std::unique_ptr<views::ViewTracker> tracker) {
  views::View* view = tracker->view();
  if (view && view->GetProperty(kOwnedAnimationLayerKey)) {
    view->ClearProperty(kOwnedAnimationLayerKey);
    view->DestroyLayer();
  }
}

gfx::Transform CenteredScaleTransform(const views::View* view, float scale) {
  const float cx = view->width() * 0.5f;
  const float cy = view->height() * 0.5f;
  gfx::Transform transform;
  transform.Translate(cx, cy);
  transform.Scale(scale, scale);
  transform.Translate(-cx, -cy);
  return transform;
}

void StartZenTabOpenAnimation(views::View* view) {
  ui::Layer* layer = view->layer();
  if (!layer) {
    return;
  }
  layer->SetOpacity(0.0f);
  layer->SetTransform(CenteredScaleTransform(view, 0.95f));

  views::AnimationBuilder builder;
  builder.SetPreemptionStrategy(
      ui::LayerAnimator::IMMEDIATELY_ANIMATE_TO_NEW_TARGET);
  if (view->GetProperty(kOwnedAnimationLayerKey)) {
    builder.OnEnded(base::BindOnce(&DestroyOwnedLayerIfUnused,
                                   std::make_unique<views::ViewTracker>(view)));
  }
  builder.Once()
      .SetDuration(base::Milliseconds(220))
      .SetOpacity(layer, 1.0f, gfx::Tween::FAST_OUT_SLOW_IN)
      .SetTransform(layer, gfx::Transform(), gfx::Tween::FAST_OUT_SLOW_IN);
}

class TabOpenLayoutObserver : public views::ViewObserver {
 public:
  explicit TabOpenLayoutObserver(views::View* view) {
    scoped_observation_.Observe(view);
  }
  TabOpenLayoutObserver(const TabOpenLayoutObserver&) = delete;
  TabOpenLayoutObserver& operator=(const TabOpenLayoutObserver&) = delete;
  ~TabOpenLayoutObserver() override = default;

  // views::ViewObserver:
  void OnViewBoundsChanged(views::View* observed_view) override;
  void OnViewIsDeleting(views::View* observed_view) override {
    scoped_observation_.Reset();
  }

 private:
  base::ScopedObservation<views::View, views::ViewObserver> scoped_observation_{
      this};
};

}  // namespace
}  // namespace ripple

// Instantiates the ClassProperty templates for the file-local observer type.
DEFINE_UI_CLASS_PROPERTY_TYPE(ripple::TabOpenLayoutObserver*)

namespace ripple {
namespace {

DEFINE_OWNED_UI_CLASS_PROPERTY_KEY(TabOpenLayoutObserver,
                                   kTabOpenLayoutObserverKey)

void TabOpenLayoutObserver::OnViewBoundsChanged(views::View* observed_view) {
  if (observed_view->width() <= 0 || observed_view->height() <= 0) {
    return;
  }
  scoped_observation_.Reset();
  StartZenTabOpenAnimation(observed_view);
  // Deletes `this` since the view owns the property.
  observed_view->ClearProperty(kTabOpenLayoutObserverKey);
}

}  // namespace

void ApplyZenPressScale(views::View* view, bool pressed, float scale) {
  if (!view) {
    return;
  }
  if (gfx::Animation::PrefersReducedMotion()) {
    if (view->GetProperty(kOwnedAnimationLayerKey)) {
      view->ClearProperty(kOwnedAnimationLayerKey);
      view->DestroyLayer();
    }
    return;
  }
  if (pressed) {
    if (view->width() <= 0 || view->height() <= 0) {
      return;
    }
    EnsureOwnedLayer(view);
    ui::Layer* layer = view->layer();
    if (!layer) {
      return;
    }
    views::AnimationBuilder()
        .SetPreemptionStrategy(
            ui::LayerAnimator::IMMEDIATELY_ANIMATE_TO_NEW_TARGET)
        .Once()
        .SetDuration(base::Milliseconds(100))
        .SetTransform(layer, CenteredScaleTransform(view, scale),
                      gfx::Tween::FAST_OUT_SLOW_IN);
    return;
  }

  ui::Layer* layer = view->layer();
  if (!layer) {
    return;
  }
  views::AnimationBuilder builder;
  builder.SetPreemptionStrategy(
      ui::LayerAnimator::IMMEDIATELY_ANIMATE_TO_NEW_TARGET);
  if (view->GetProperty(kOwnedAnimationLayerKey)) {
    builder.OnEnded(base::BindOnce(&DestroyOwnedLayerIfUnused,
                                   std::make_unique<views::ViewTracker>(view)));
  }
  builder.Once()
      .SetDuration(base::Milliseconds(100))
      .SetTransform(layer, gfx::Transform(), gfx::Tween::FAST_OUT_SLOW_IN);
}

void AnimateZenTabOpen(views::View* view) {
  if (!view || gfx::Animation::PrefersReducedMotion()) {
    return;
  }
  EnsureOwnedLayer(view);
  if (view->width() <= 0 || view->height() <= 0) {
    if (ui::Layer* layer = view->layer()) {
      layer->SetOpacity(0.0f);
    }
    view->SetProperty(kTabOpenLayoutObserverKey,
                      std::make_unique<TabOpenLayoutObserver>(view));
    return;
  }
  view->ClearProperty(kTabOpenLayoutObserverKey);
  StartZenTabOpenAnimation(view);
}

}  // namespace ripple
