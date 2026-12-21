#include <WiFi.h>

#include "extensions/framework/service_extension.h"
#include "ui/ui.h"

const char* service_status_label(ServiceStatus status) {
    switch (status) {
        case ServiceStatus::Online:
            return "ONLINE";
        case ServiceStatus::Error:
            return "ERROR";
        case ServiceStatus::Offline:
            return "OFFLINE";
        case ServiceStatus::Ready:
            return "READY";
        case ServiceStatus::NotChecked:
            break;
    }
    return "NOT CHECKED";
}

uint16_t service_status_color(ServiceStatus status) {
    switch (status) {
        case ServiceStatus::Online:
        case ServiceStatus::Ready:
            return ui::color::kGood;
        case ServiceStatus::Error:
        case ServiceStatus::Offline:
            return ui::color::kBad;
        case ServiceStatus::NotChecked:
            break;
    }
    return ui::color::kWarn;
}

ServiceStatus network_service_status(bool checked, bool online) {
    if (WiFi.status() != WL_CONNECTED) {
        return ServiceStatus::Offline;
    }
    if (!checked) {
        return ServiceStatus::NotChecked;
    }
    return online ? ServiceStatus::Online : ServiceStatus::Error;
}
