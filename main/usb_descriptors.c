/*
 * usb_descriptors.c
 * usb_descriptors module - Descriptor definitions, including the bitmap and settings report descriptors,
 * and the report descriptor callback
 * Reference: USB 2.0 spec chapter 9; HID 1.11 (sec. 6.2.1 and Appendix B);
 * HID Usage Tables 1.7 (Keyboard/Keypad page 0x07, LED page 0x08, Vendor-defined page 0xFF00)
 * Author: Armin Samaei
 */

#include "usb_descriptors.h"

// Total Configuration descriptor length (config + one HID block per interface)
#define AS_CONFIG_TOTAL_LEN      (TUD_CONFIG_DESC_LEN + ITF_COUNT * TUD_HID_DESC_LEN)

/* Endpoint addresses for each interface
 * endpoint 1 IN (boot)
 * endpoint 2 IN (bitmap)
 * endpoint 3 IN (settings) - Unused, only there as a requirement of USB HID spec
 */
#define EP_ADDR_BOOT 0x81
#define EP_ADDR_BITMAP 0x82
#define EP_ADDR_SETTINGS 0x83

/* Bitmap Interface (ITF_BITMAP) Report Descriptor Template
 * 3 bytes input report (numpad bitmap of button state),
 * 1 byte output report (LED)
 */
#define BITMAP_REPORT_DESC_KEYBOARD \
  HID_USAGE_PAGE ( HID_USAGE_PAGE_DESKTOP     )                   ,\
  HID_USAGE      ( HID_USAGE_DESKTOP_KEYBOARD )                   ,\
  HID_COLLECTION ( HID_COLLECTION_APPLICATION )                   ,\
    /* Input 17 bits bitmap of Numpad Keys */ \
    HID_USAGE_PAGE ( HID_USAGE_PAGE_KEYBOARD )                    ,\
      /* NumLock (Keyboard/Keypad Page) (0x07) */ \
      HID_USAGE_MIN    ( 0x53                                   ) ,\
      /* . and delete */ \
      HID_USAGE_MAX    ( 0x63                                   ) ,\
      HID_LOGICAL_MIN  ( 0                                      ) ,\
      HID_LOGICAL_MAX  ( 1                                      ) ,\
      HID_REPORT_COUNT ( 17                                     ) ,\
      HID_REPORT_SIZE  ( 1                                      ) ,\
      HID_INPUT        ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ) ,\
      /* Input padding */ \
      HID_REPORT_COUNT ( 1                                      ) ,\
      HID_REPORT_SIZE  ( 7                                      ) ,\
      HID_INPUT        ( HID_CONSTANT                           ) ,\
    /* Output 1-bit LED Indicator NumLock */ \
    HID_USAGE_PAGE     ( HID_USAGE_PAGE_LED                     ) ,\
      HID_USAGE        ( 0x01                                   ) ,\
      HID_REPORT_COUNT ( 1                                      ) ,\
      HID_REPORT_SIZE  ( 1                                      ) ,\
      HID_OUTPUT       ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ) ,\
      /* led padding */ \
      HID_REPORT_COUNT ( 1                                      ) ,\
      HID_REPORT_SIZE  ( 7                                      ) ,\
      HID_OUTPUT       ( HID_CONSTANT                           ) ,\
  HID_COLLECTION_END

/* Settings Interface (ITF_SETTINGS) Report Descriptor Template
 * 1 byte feature report (LED visual change)
 */
#define SETTINGS_REPORT_DESC \
  HID_USAGE_PAGE_N     ( HID_USAGE_PAGE_VENDOR, 2               ) ,\
  HID_USAGE            ( 0x01                                   ) ,\
  HID_COLLECTION       ( HID_COLLECTION_APPLICATION             ) ,\
      /* Usage ID: 0x02 - Changing LED visual */ \
      HID_USAGE        ( 0x02                                   ) ,\
      /* LEDS_OFF */ \
      HID_LOGICAL_MIN  ( 1                                      ) ,\
      /* LEDS_RAINBOW_CHASE */ \
      HID_LOGICAL_MAX  ( 6                                      ) ,\
      HID_REPORT_COUNT ( 1                                      ) ,\
      HID_REPORT_SIZE  ( 8                                      ) ,\
      HID_FEATURE      ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ) ,\
  HID_COLLECTION_END

/************* TinyUSB descriptors ****************/

// Device Descriptor
tusb_desc_device_t const desc_device =
{
    .bLength            = sizeof(tusb_desc_device_t),
    .bDescriptorType    = TUSB_DESC_DEVICE,
    .bcdUSB             = 0x0200,
    .bDeviceClass       = 0x00, // defer to interface descriptor
    .bDeviceSubClass    = 0x00, // defer to interface descriptor
    .bDeviceProtocol    = 0x00, // defer to interface descriptor
    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor           = 0x1209, // pid.codes open-source VID
    .idProduct          = 0x0001, // pid.codes test PID (not unique, testing only)
    .bcdDevice          = 0x0100, // firmware 1.0.0, keep in sync with PROJECT_VER
    .iManufacturer      = STRID_MANUFACTURER,
    .iProduct           = STRID_PRODUCT,
    .iSerialNumber      = STRID_SERIAL,
    .bNumConfigurations = 0x01
};

/* Report Descriptor for the boot interface (ITF_BOOT)
 * Boot protocol is a fixed 8-byte report with no report ID,
 * and BIOS doesn't parse report descriptors
 */
static const uint8_t boot_report_descriptor[] = {
    TUD_HID_REPORT_DESC_KEYBOARD()
};

/* Report Descriptor for the bitmap interface (ITF_BITMAP)
 * Since boot protocol is fixed (no report ID, 6 keycodes),
 * a separate interface (ITF_BITMAP) was created for NKRO
 */
static const uint8_t bitmap_report_descriptor[] = {
    BITMAP_REPORT_DESC_KEYBOARD
};

/* Report Descriptor for the settings interface (ITF_SETTINGS)
 * Separate from ITF_BITMAP because macOS restricts programs from
 * opening keyboards (needs Input Monitoring permission,
 * and admin rights for exclusive access). A vendor-defined usage page
 * keeps this interface from being treated as a keyboard
 */
static const uint8_t settings_report_descriptor[] = {
    SETTINGS_REPORT_DESC
};

// String Descriptor
const char *hid_string_descriptor[] = {
    // array of pointer to string descriptors
    [STRID_LANGID] = (char[]){0x09, 0x04}, // supported language is English (0x0409)
    [STRID_MANUFACTURER] = "Armin Samaei", // Manufacturer
    [STRID_PRODUCT] = "Numpad", // Product string
    [STRID_SERIAL] = "000001", // Serial number
    [STRID_ITF_BOOT] = "Numpad (Boot interface)", // Boot interface
    [STRID_ITF_BITMAP] = "Numpad (Bitmap interface)", // Bitmap interface
    [STRID_ITF_SETTINGS] = "Numpad (Settings interface)", // Settings interface
    [STRID_CONFIG] = "Default Configuration" // Configuration string
};

// Configuration Descriptor
const uint8_t hid_configuration_descriptor[] = {
    // Configuration number, interface count, string index, total length, attribute, power in mA
    TUD_CONFIG_DESCRIPTOR(1, ITF_COUNT, STRID_CONFIG, AS_CONFIG_TOTAL_LEN, TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, 500),

    /* ITF_BOOT (interface, HID, and endpoint descriptor)
     * Interface number, string index, boot protocol, report descriptor len, EP In address, size & polling interval
     * bInterval = 1 (1ms on full speed)
     */
    TUD_HID_DESCRIPTOR(ITF_BOOT, STRID_ITF_BOOT, HID_ITF_PROTOCOL_KEYBOARD, sizeof(boot_report_descriptor), EP_ADDR_BOOT, 8, 1),

    /* ITF_BITMAP (interface, HID, and endpoint descriptor)
     * Interface number, string index, boot protocol, report descriptor len, EP In address, size & polling interval
     * bInterval = 1 (1ms on full speed)
     */
    TUD_HID_DESCRIPTOR(ITF_BITMAP, STRID_ITF_BITMAP, HID_ITF_PROTOCOL_NONE, sizeof(bitmap_report_descriptor), EP_ADDR_BITMAP, 8, 1),

    /* ITF_SETTINGS (interface, HID, and endpoint descriptor)
     * Interface number, string index, boot protocol, report descriptor len, EP In address, size & polling interval
     * bInterval = 10 since nothing is sent on this endpoint (USB HID requires an interrupt IN endpoint)
     */
    TUD_HID_DESCRIPTOR(ITF_SETTINGS, STRID_ITF_SETTINGS, HID_ITF_PROTOCOL_NONE, sizeof(settings_report_descriptor), EP_ADDR_SETTINGS, 8, 10),
};

/********* TinyUSB HID callback ***************/

// Callback for GET HID REPORT DESCRIPTOR USB request (to pass Report Descriptor to host)
uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance) {
    switch (instance) {
        case ITF_BOOT:
            return boot_report_descriptor;
        case ITF_BITMAP:
            return bitmap_report_descriptor;
        default:
            return settings_report_descriptor;
    }
}
