// USB host for class-compliant USB-MIDI devices.
//
// ESP-IDF has no MIDI host class driver, so this talks to usb_host directly:
// find the Audio/MIDIStreaming interface, claim it, keep one bulk IN transfer
// in flight and unpack the 4-byte USB-MIDI event packets.
//
// Uses the patched copy of the IDF usb component in components/usb: the stock
// enumeration asks for the config descriptor with wLength = 8, which the
// Keystation 49 MK3 answers with 8 bytes but then NAKs the status stage forever.
//
// All client-side work (event callback + transfer callback) runs in the
// client task, so the device state below needs no locking.

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_intr_alloc.h"
#include "usb/usb_host.h"

#include "usb_midi_host.h"
#include "usbmidi.h"
#include "midi.h"
#include "app_state.h"
#include "midi_log.h"
#include "synth.h"
#include "library.h"
#include "gui.h"

static const char *TAG = "USB_MIDI";

#define USB_CLASS_AUDIO          0x01
#define USB_SUBCLASS_MIDISTREAM  0x03
#define USB_CLASS_HUB            0x09
#define MAX_XFER_ERRORS          5       // consecutive failed IN transfers before re-enumerating
#define RETRY_EMPTY_MS           4000    // nothing enumerated
#define RETRY_STUCK_MS           8000    // something enumerated, but no MIDI device

static usb_host_client_handle_t s_client;

static struct {
    usb_device_handle_t dev;
    usb_transfer_t *xfer;
    uint8_t intf_num;
    uint8_t ep_in;
    bool open;          // interface claimed, streaming
    bool closing;       // device gone, waiting for the in-flight transfer to drain
    bool inflight;
    int errors;         // consecutive failed IN transfers
} s_midi;

// A device that is not a keyboard is kept open (unused) so that its DEV_GONE arrives
// and the "not a MIDI device" message can be cleared when it is unplugged
static usb_device_handle_t s_other_dev;
static bool s_recover;          // IN streaming broke: re-enumerate via the task loop

static bool s_close_pending;    // teardown requested from a callback, done in the task loop

// ---------------------------------------------------------------------------

static void all_notes_off(void)
{
    for (int ch = 0; ch < 16; ch++) {
        midi_post(0xB0 | ch, 64, 0);    // sustain off
        midi_post(0xB0 | ch, 123, 0);   // all notes off
        midi_post(0xB0 | ch, 121, 0);   // reset controllers: no bend or vibrato left over
    }
}

static int8_t s_on_offset[128];   // the offset each key's note-on had (its note-off uses it)

static void handle_packet(const uint8_t *p)
{
    // Any real input (not an empty packet, not active sensing): the knob's reading is disturbed for a while
    if ((p[0] | p[1] | p[2] | p[3]) && !((p[0] & 0x0F) == 0xF && p[1] == 0xFE)) {
        g_state.input_ms = (uint32_t)(esp_timer_get_time() / 1000);
    }
#if MIDI_LOG
    if (p[0] | p[1] | p[2] | p[3]) midi_log_packet(p);
#endif
#if MIDI_MONITOR
    // Everything but keys and active sensing, raw (SysEx too): what do the buttons send?
    uint8_t cin = p[0] & 0x0F;
    if (cin != 0x8 && cin != 0x9 && !(cin == 0xF && p[1] == 0xFE) && (p[0] | p[1] | p[2] | p[3])) {
        g_state.mon[g_state.mon_n % 4] = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
        g_state.mon_n++;
    }
#endif
    // Channel voice messages only, checked and masked to 7 bits (usbmidi.c)
    um_msg_t m;
    if (!um_packet(p, &m)) return;
    // The keyboard's OCTAVE shift undone where the GUI asks for it (sound and screen alike)
    if (!um_shift(&m, g_state.key_offset, s_on_offset)) return;
    // Cable 0 carries the keys, wheels, slider and pedal. The Keystation sends its
    // transport and arrow buttons on cable 1 ("Virtual Port 2", MIDI/Mackie/HUI);
    // in Mackie mode those are note-ons, so they must not reach the synth: the GUI
    // uses them for navigation.
    // The GUI needs key presses (and the buttons on cable 1), not wheel or aftertouch
    // streams that could crowd note-offs out of its queue
    // The sound first (it must never wait), then the screen
    uint8_t type = m.status & 0xF0;
    if (m.cable == 0) {
        g_state.midi_count++;
        midi_post(m.status, m.d1, m.d2);
    }
    if (m.cable != 0 || type == 0x80 || type == 0x90) gui_post_midi(m.cable, m.status, m.d1, m.d2);
}

static void submit_in(void)
{
    s_midi.xfer->num_bytes = s_midi.xfer->data_buffer_size;
    esp_err_t err = usb_host_transfer_submit(s_midi.xfer);
    if (err == ESP_OK) {
        s_midi.inflight = true;
    } else {
        // e.g. the pipe is halted after a STALL: start over with a fresh enumeration
        ESP_LOGE(TAG, "transfer submit failed: %s", esp_err_to_name(err));
        s_recover = true;
    }
}

static void close_midi_device(void)
{
    if (s_midi.dev == NULL) return;
    if (s_midi.open) {
        usb_host_interface_release(s_client, s_midi.dev, s_midi.intf_num);
    }
    if (s_midi.xfer) {
        usb_host_transfer_free(s_midi.xfer);
    }
    usb_host_device_close(s_client, s_midi.dev);
    memset(&s_midi, 0, sizeof(s_midi));
    g_state.usb_state = USB_STATE_WAITING;
    ESP_LOGI(TAG, "MIDI device closed");
}

static void in_xfer_cb(usb_transfer_t *xfer)
{
    s_midi.inflight = false;

    bool ok = xfer->status == USB_TRANSFER_STATUS_COMPLETED || xfer->status == USB_TRANSFER_STATUS_TIMED_OUT;
    bool gone = xfer->status == USB_TRANSFER_STATUS_CANCELED || xfer->status == USB_TRANSFER_STATUS_NO_DEVICE;

    if (xfer->status == USB_TRANSFER_STATUS_COMPLETED) {
        for (int i = 0; i + 3 < xfer->actual_num_bytes; i += 4) {
            handle_packet(&xfer->data_buffer[i]);
        }
    } else if (!gone) {
        ESP_LOGW(TAG, "IN transfer status %d", xfer->status);
    }

    if (s_midi.closing) {
        s_close_pending = true;   // don't free the transfer from inside its own callback
    } else if (ok) {
        s_midi.errors = 0;
        submit_in();
    } else if (!gone) {
        // A bus error (long cable, a tug on it) must not leave the keyboard mute:
        // retry a few times, then re-enumerate
        if (++s_midi.errors < MAX_XFER_ERRORS) submit_in();
        else s_recover = true;
    }
}

static void copy_product_name(usb_device_handle_t dev)
{
    usb_device_info_t info;
    strcpy(g_state.device_name, "USB MIDI");
    if (usb_host_device_info(dev, &info) != ESP_OK || info.str_desc_product == NULL) return;

    const usb_str_desc_t *s = info.str_desc_product;
    um_product_name((const uint8_t *)s, s->bLength, g_state.device_name, sizeof(g_state.device_name));
    if (!g_state.device_name[0]) strcpy(g_state.device_name, "USB MIDI");
}

// Walk the configuration descriptor looking for a MIDIStreaming interface with a bulk IN endpoint.
static bool find_midi_interface(const usb_config_desc_t *cfg, uint8_t *intf_num, uint8_t *alt,
                                uint8_t *ep_addr, uint16_t *ep_mps)
{
    return um_find_midi_in((const uint8_t *)cfg, cfg->wTotalLength, intf_num, alt, ep_addr, ep_mps);
}

static void open_new_device(uint8_t addr)
{
    usb_device_handle_t dev;
    if (usb_host_device_open(s_client, addr, &dev) != ESP_OK) {
        ESP_LOGE(TAG, "failed to open device at address %d", addr);
        return;
    }

    const usb_device_desc_t *dd;
    usb_host_get_device_descriptor(dev, &dd);
    ESP_LOGI(TAG, "device %04x:%04x at address %d", dd->idVendor, dd->idProduct, addr);
#if MIDI_LOG
    {
        char t[48];
        snprintf(t, sizeof(t), "device %04x:%04x connected", dd->idVendor, dd->idProduct);
        midi_log_note(t);
    }
#endif

    // Hubs are handled by the host library; a keyboard behind one arrives separately
    if (dd->bDeviceClass == USB_CLASS_HUB) {
        usb_host_device_close(s_client, dev);
        return;
    }

    if (s_midi.dev != NULL) {
        ESP_LOGW(TAG, "already have a MIDI device, ignoring the new one");
        usb_host_device_close(s_client, dev);
        return;
    }

    const usb_config_desc_t *cfg;
    uint8_t intf_num = 0, alt = 0, ep_addr = 0;
    uint16_t mps = 0;
    if (usb_host_get_active_config_descriptor(dev, &cfg) != ESP_OK ||
        !find_midi_interface(cfg, &intf_num, &alt, &ep_addr, &mps)) {
        ESP_LOGW(TAG, "no USB-MIDI interface on this device");
        if (s_other_dev == NULL) {
            s_other_dev = dev;   // keep it open to learn when it is unplugged
        } else {
            usb_host_device_close(s_client, dev);
        }
        g_state.usb_state = USB_STATE_NOT_MIDI;
        return;
    }

    esp_err_t err = usb_host_interface_claim(s_client, dev, intf_num, alt);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "interface claim failed: %s", esp_err_to_name(err));
        usb_host_device_close(s_client, dev);
        g_state.usb_state = USB_STATE_ERROR;
        return;
    }

    s_midi.dev = dev;
    s_midi.intf_num = intf_num;
    s_midi.ep_in = ep_addr;
    s_midi.open = true;

    if (usb_host_transfer_alloc(mps, 0, &s_midi.xfer) != ESP_OK) {
        ESP_LOGE(TAG, "transfer alloc failed");
        close_midi_device();
        g_state.usb_state = USB_STATE_ERROR;
        return;
    }
    s_midi.xfer->device_handle = dev;
    s_midi.xfer->bEndpointAddress = ep_addr;
    s_midi.xfer->callback = in_xfer_cb;
    s_midi.xfer->context = NULL;

    copy_product_name(dev);
    ESP_LOGI(TAG, "MIDI interface %d alt %d, IN ep 0x%02x mps %d: \"%s\"",
             intf_num, alt, ep_addr, mps, g_state.device_name);
    synth_guess_slider(library_slider());     // (it says nothing until moved: as it was last)
    g_state.usb_state = USB_STATE_CONNECTED;
    submit_in();
}

static TickType_t s_last_event;      // client task only (the callback runs in it)

static void client_event_cb(const usb_host_client_event_msg_t *msg, void *arg)
{
    s_last_event = xTaskGetTickCount();   // something is happening: no re-arm right now
    switch (msg->event) {
    case USB_HOST_CLIENT_EVENT_NEW_DEV:
        open_new_device(msg->new_dev.address);
        break;

    case USB_HOST_CLIENT_EVENT_DEV_GONE:
        if (s_other_dev != NULL && msg->dev_gone.dev_hdl == s_other_dev) {
            usb_host_device_close(s_client, s_other_dev);
            s_other_dev = NULL;
            if (s_midi.dev == NULL) g_state.usb_state = USB_STATE_WAITING;
            break;
        }
        if (msg->dev_gone.dev_hdl != s_midi.dev) break;
        ESP_LOGI(TAG, "MIDI device disconnected");
#if MIDI_LOG
        midi_log_note("disconnected");
#endif
        all_notes_off();
        memset(s_on_offset, 0, sizeof(s_on_offset));   // (the keys are up)
        if (s_midi.inflight) {
            // Cancel the pending IN transfer; its callback finishes the teardown
            s_midi.closing = true;
            usb_host_endpoint_halt(s_midi.dev, s_midi.ep_in);
            usb_host_endpoint_flush(s_midi.dev, s_midi.ep_in);
        } else {
            close_midi_device();
        }
        break;

    default:
        break;
    }
}

// ---------------------------------------------------------------------------

static void host_lib_task(void *arg)
{
    while (1) {
        uint32_t flags;
        usb_host_lib_handle_events(portMAX_DELAY, &flags);
        if (flags & USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS) {
            usb_host_device_free_all();
        }
    }
}

static void client_task(void *arg)
{
    usb_host_client_config_t cfg = {
        .is_synchronous = false,
        .max_num_event_msg = 16,        // a lost "device gone" would leave the keyboard dead
        .async = {
            .client_event_callback = client_event_cb,
            .callback_arg = NULL,
        },
    };
    ESP_ERROR_CHECK(usb_host_client_register(&cfg, &s_client));

    TickType_t last_retry = xTaskGetTickCount();
    while (1) {
        usb_host_client_handle_events(s_client, pdMS_TO_TICKS(500));
        if (s_close_pending) {
            s_close_pending = false;
            close_midi_device();
        }
        if (s_recover) {
            // Power-cycling the root port makes the keyboard go away (DEV_GONE tears it
            // down) and come back through a fresh enumeration
            s_recover = false;
            ESP_LOGW(TAG, "MIDI input stalled, re-enumerating");
            if (usb_host_lib_set_root_port_power(false) == ESP_OK) {
                vTaskDelay(pdMS_TO_TICKS(100));
                usb_host_lib_set_root_port_power(true);
            }
            last_retry = xTaskGetTickCount();
        }

        // If enumeration fails (e.g. a bus error while reading descriptors), the port stays
        // stuck and ignores later plug events. While no keyboard is open, re-arm the root
        // port so a connected keyboard gets another attempt: every few seconds when nothing
        // enumerated, or less often when something did (a hub that may be slow to report
        // its ports, or a keyboard behind a hub whose enumeration failed).
        // A device that just arrived or left is still enumerating: wait a full period
        if ((int32_t)(s_last_event - last_retry) > 0) last_retry = s_last_event;
        usb_host_lib_info_t info;
        TickType_t since = xTaskGetTickCount() - last_retry;
        if (s_midi.dev == NULL && s_other_dev == NULL &&
            usb_host_lib_info(&info) == ESP_OK &&
            since > pdMS_TO_TICKS(info.num_devices == 0 ? RETRY_EMPTY_MS : RETRY_STUCK_MS)) {
            last_retry = xTaskGetTickCount();
            ESP_LOGD(TAG, "no MIDI device (%d USB device(s) present), re-arming the USB port",
                     info.num_devices);
            if (usb_host_lib_set_root_port_power(false) == ESP_OK) {
                vTaskDelay(pdMS_TO_TICKS(100));
                usb_host_lib_set_root_port_power(true);
            }
        }
    }
}

esp_err_t usb_midi_host_start(void)
{
    usb_host_config_t host_cfg = {
        .skip_phy_setup = false,
        .intr_flags = ESP_INTR_FLAG_LEVEL1,
    };
    esp_err_t err = usb_host_install(&host_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "usb_host_install failed: %s", esp_err_to_name(err));
        g_state.usb_state = USB_STATE_ERROR;
        return err;
    }

    // Core 0: keep core 1 for audio rendering
    xTaskCreatePinnedToCore(host_lib_task, "usb_host", 4096, NULL, 10, NULL, 0);
    xTaskCreatePinnedToCore(client_task, "usb_midi", 4096, NULL, 9, NULL, 0);
    ESP_LOGI(TAG, "USB host started, waiting for a MIDI keyboard");
    return ESP_OK;
}
