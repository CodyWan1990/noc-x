#pragma once

#include "render/animation/animation_manager.h"
#include "render/scene/node.h"
#include "shell/panel/panel_manager.h"
#include "ui/style.h"

#include <functional>
#include <utility>

namespace control_center {

  // Shared horizontal slide-out / slide-in transition for tab view switches
  // (NotificationsTab filter, WeatherTab forecast view, ScreenTimeTab range).
  class SlideTransition {
  public:
    bool slideOutActive() const noexcept { return m_animId != 0 && !m_pendingSlideIn; }
    bool idle() const noexcept { return m_animId == 0 && !m_pendingSlideIn; }

    void captureBase(const Node* target) noexcept {
      if (target != nullptr) {
        m_baseX = target->x();
        m_baseY = target->y();
      }
    }

    void reset() noexcept {
      m_animId = 0;
      m_pendingSlideIn = false;
      m_direction = 0;
      m_baseX = 0.0F;
      m_baseY = 0.0F;
    }

    void cancel(Node* animOwner, Node* target, bool forceRestore = false) {
      const bool wasAnimating = m_animId != 0;
      if (wasAnimating && animOwner != nullptr) {
        if (AnimationManager* animations = animOwner->animationManager(); animations != nullptr) {
          animations->cancel(m_animId);
        }
        m_animId = 0;
      }
      m_pendingSlideIn = false;
      if ((wasAnimating || forceRestore) && target != nullptr) {
        target->setPosition(m_baseX, m_baseY);
        target->setOpacity(1.0F);
      }
    }

    // Returns false if animations are unavailable (caller should apply immediately).
    bool beginSlideOut(
        Node* animOwner, Node* travelNode, Node* target, int direction, std::function<void()> onMidpoint
    ) {
      AnimationManager* animations = animOwner != nullptr ? animOwner->animationManager() : nullptr;
      if (animations == nullptr || target == nullptr) {
        return false;
      }

      captureBase(target);
      m_direction = direction;

      PanelManager::instance().requestFrameTick();
      m_animId = animations->animate(
          0.0F, 1.0F, static_cast<float>(Style::animFast), Easing::EaseOutCubic,
          [this, travelNode, target](float progress) {
            apply(travelNode, target, progress, false);
            PanelManager::instance().requestRedraw();
          },
          [this, onMidpoint = std::move(onMidpoint)] {
            m_animId = 0;
            m_pendingSlideIn = true;
            if (onMidpoint) {
              onMidpoint();
            }
          },
          animOwner
      );
      return true;
    }

    void maybeBeginSlideIn(Node* animOwner, Node* travelNode, Node* target) {
      if (!m_pendingSlideIn) {
        return;
      }
      m_pendingSlideIn = false;
      captureBase(target);
      AnimationManager* animations = animOwner != nullptr ? animOwner->animationManager() : nullptr;
      if (animations == nullptr || target == nullptr) {
        return;
      }

      apply(travelNode, target, 0.0F, true);
      PanelManager::instance().requestFrameTick();
      m_animId = animations->animate(
          0.0F, 1.0F, static_cast<float>(Style::animFast), Easing::EaseOutCubic,
          [this, travelNode, target](float progress) {
            apply(travelNode, target, progress, true);
            PanelManager::instance().requestRedraw();
          },
          [this, target] {
            m_animId = 0;
            if (target != nullptr) {
              target->setPosition(m_baseX, m_baseY);
              target->setOpacity(1.0F);
            }
          },
          animOwner
      );
    }

  private:
    void apply(const Node* travelNode, Node* target, float progress, bool slidingIn) const {
      if (target == nullptr || travelNode == nullptr) {
        return;
      }
      const float travel = travelNode->width();
      if (travel <= 0.0F) {
        return;
      }
      const auto dir = static_cast<float>(m_direction);
      if (slidingIn) {
        target->setPosition(m_baseX + dir * travel * (1.0F - progress), m_baseY);
        target->setOpacity(0.7F + 0.3F * progress);
      } else {
        target->setPosition(m_baseX - dir * travel * progress, m_baseY);
        target->setOpacity(1.0F - 0.3F * progress);
      }
    }

    AnimationManager::Id m_animId = 0;
    bool m_pendingSlideIn = false;
    int m_direction = 0;
    float m_baseX = 0.0F;
    float m_baseY = 0.0F;
  };

} // namespace control_center
