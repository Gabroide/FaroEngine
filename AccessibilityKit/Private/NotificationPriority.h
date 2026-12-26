// NotificationPriority.h — de EAnnouncePriority a lo que entiende UI Automation. Incluir después de <uiautomation.h>.
#pragma once

#include "AccessibleWindowRoot.h"

namespace Faro::AccessibilityKit
{
    [[nodiscard]] inline NotificationProcessing ToNotificationProcessing(EAnnouncePriority Priority) noexcept
    {
        switch (Priority)
        {
        case EAnnouncePriority::MostRecent: return NotificationProcessing_MostRecent;
        case EAnnouncePriority::Urgent: return NotificationProcessing_ImportantMostRecent;
        case EAnnouncePriority::Polite: break;
        }
        return NotificationProcessing_All;
    }
}
