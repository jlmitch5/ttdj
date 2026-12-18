#ifndef TTDJ_CONF_USB_HOST_H
#define TTDJ_CONF_USB_HOST_H
// The Teletype target searches the sibling src/ before libavr32/conf/.
#include "compiler.h"
#include "uhc.h"

#define UHD_NO_SLEEP_MGR
#define USB_HOST_POWER_MAX 500
#define USB_HOST_UHI { .install = ecm_install, .enable = ecm_enable, \
                       .uninstall = ecm_stop, .sof_notify = NULL }
#define UHC_CONNECTION_EVENT(dev, present) ecm_connection(present)
#define UHC_ENUM_EVENT(dev, status) ecm_enum(status)
#define UHC_MODE_CHANGE(host) ecm_mode(host)
#define UHC_VBUS_ERROR() ecm_power_error()

void ecm_connection(bool present);
void ecm_speed(uhd_speed_t speed);
void ecm_scan(uint8_t index);
void ecm_enum(uhc_enum_status_t status);
void ecm_power_error(void);
void ecm_clock_error(void);
void ecm_mode(bool host);
uhc_enum_status_t ecm_install(uhc_device_t *dev);
void ecm_enable(uhc_device_t *dev);
void ecm_stop(uhc_device_t *dev);
#endif
