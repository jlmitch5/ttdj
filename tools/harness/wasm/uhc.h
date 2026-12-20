// Browser-only model of the USB interfaces used by the ECM receiver.
// The firmware and native tests continue to compile against the board SDK.
#pragma once
#include "compiler.h"
typedef uint8_t usb_add_t, usb_ep_t;
typedef enum { UHD_SPEED_LOW, UHD_SPEED_FULL } uhd_speed_t;
typedef enum { UHC_ENUM_SUCCESS, UHC_ENUM_UNSUPPORTED, UHC_ENUM_HARDWARE_LIMIT=4 } uhc_enum_status_t;
typedef enum {
    UHD_TRANS_NOERROR, UHD_TRANS_DISCONNECT, UHD_TRANS_STALL=4,
    UHD_TRANS_TIMEOUT=7, UHD_TRANS_ABORTED
} uhd_trans_status_t;
enum { USB_DT_STRING=3, USB_REQ_GET_DESCRIPTOR=6, USB_REQ_SET_INTERFACE=11 };

typedef struct {
    uint8_t type, bRequest;
    uint16_t wValue, index, length;
} usb_setup_req_t;
typedef struct __attribute__((packed)) {
    uint8_t length, type, bEndpointAddress, attributes;
    uint16_t wMaxPacketSize;
    uint8_t interval;
} usb_ep_desc_t;
typedef struct __attribute__((packed)) {
    uint8_t length, type;
    uint16_t wTotalLength;
    uint8_t interfaces, bConfigurationValue;
} sim_config;
typedef struct {
    usb_add_t address;
    uhd_speed_t speed;
    sim_config *conf_desc;
} uhc_device_t;
typedef void (*uhd_callback_setup_run_t)(void);
typedef void (*uhd_callback_setup_end_t)(usb_add_t, uhd_trans_status_t, uint16_t);
typedef void (*uhd_tagged_callback_t)(usb_add_t, usb_ep_t, uhd_trans_status_t, iram_size_t, uint32_t);
bool uhd_ep_alloc(usb_add_t, usb_ep_desc_t *);
bool uhd_setup_request(usb_add_t, usb_setup_req_t *, uint8_t *, uint16_t,
                       uhd_callback_setup_run_t, uhd_callback_setup_end_t);
bool uhd_ep_run_tagged(usb_add_t, usb_ep_t, bool, uint8_t *, iram_size_t, uint16_t,
                       uhd_tagged_callback_t, uint32_t);
