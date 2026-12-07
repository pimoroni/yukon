// Bluetooth Classic discovery and HID host for MicroPython, on BTstack.
//
// The bluetooth module owns the stack, so the BLE object must be active before anything here is
// called. Results and reports are collected from BTstack events as they arrive and read back from
// Python. One HID connection is active at a time. Every setting and result is cleared when the
// bluetooth module deactivates, which it also does on a soft reset.

#include "py/runtime.h"
#include "py/objstr.h"
#include "py/unicode.h"

#include "btstack.h"
#include "classic/hid_host.h"
#include "extmod/modbluetooth.h"
#include "extmod/btstack/modbluetooth_btstack.h"

#define INQUIRY_MAX_RESULTS 8
#define INQUIRY_NAME_MAX 32
#define NAME_REQUEST_ATTEMPTS 10
#define HID_DESCRIPTOR_STORAGE 512
#define HID_REPORT_MAX 80                   // Fits the 78 byte reports of DualShock 4 and DualSense pads
#define PENDING_WORK_INTERVAL_MS 10

typedef struct {
    bd_addr_t address;
    uint32_t class_of_device;
    uint8_t page_scan_repetition_mode;
    uint16_t clock_offset;
    int8_t rssi;
    bool rssi_available;
    bool name_available;
    uint8_t name_requests_refused;
    char name[INQUIRY_NAME_MAX + 1];
} inquiry_result_t;

typedef enum {
    INQUIRY_IDLE,
    INQUIRY_SCANNING,
    INQUIRY_NAMING,
} inquiry_state_t;

// Values match the Python constants below.
typedef enum {
    HID_DISCONNECTED = 0,
    HID_CONNECTING = 1,
    HID_CONNECTED = 2,
    HID_FAILED = 3,
} hid_state_t;

static inquiry_result_t results[INQUIRY_MAX_RESULTS];
static uint8_t result_count = 0;
static inquiry_state_t inquiry_state = INQUIRY_IDLE;

static bool stack_hooked = false;
static btstack_packet_callback_registration_t hci_event_callback;

static uint8_t hid_descriptor_storage[HID_DESCRIPTOR_STORAGE];
static uint16_t hid_cid = 0;
static hid_state_t hid_state = HID_DISCONNECTED;
static uint8_t hid_status = 0;
static bool hid_descriptor_available = false;

// Reports queue up so a press and release arriving between two polls are both seen. When the queue
// is full the oldest is dropped, so a slow poller sees the latest state rather than stalling.
#define HID_REPORT_QUEUE 8
static uint8_t hid_reports[HID_REPORT_QUEUE][HID_REPORT_MAX];
static uint16_t hid_report_lens[HID_REPORT_QUEUE];
static uint32_t hid_report_count = 0;   // reports received since the connection opened
static uint32_t hid_report_read = 0;    // reports handed to Python

// BTstack sends an output report from the caller's buffer once the channel is free, so it is
// copied here first. A report sent before the previous one has gone out replaces it.
#define HID_OUTPUT_MAX 80
static uint8_t hid_output[HID_OUTPUT_MAX];

// A pad only reports when something changes, so a held control looks the same as a dead link to
// anything watching reports. The baseband knows better, so the link supervision timeout is what
// tells them apart. The controller only accepts the setting from the master, and a pad that
// connected to us leaves us the slave, so the role is switched first.
#define SUPERVISION_SLOT_US 625
#define SUPERVISION_SLOTS_MAX 0xFFFF        // The HCI limit, about 41 seconds
static uint16_t supervision_slots = 0;      // 0 leaves the controller's default

// The pad's address, set by connect() or by a pad connecting to us.
static bd_addr_t connect_address;

// A pad put back into pairing mode forgets its link key while this side still holds one, so the
// first connect after that fails on security. The stale key is dropped and the connect retried once.
static bool connect_retried = false;
static bool connect_retry_pending = false;

// The pad's link, which has to drop before a retry since BTstack caches the stale key on it too.
static hci_con_handle_t connect_handle = HCI_CON_HANDLE_INVALID;
static bool connect_retry_after_disconnect = false;

// Every open link by address, so the pad's handle is known when it reached us before being paged.
// The stack allows two links, one for a page in progress and one for a pad connecting to us.
#define LINK_SLOTS 2
typedef struct {
    hci_con_handle_t handle;
    bd_addr_t address;
    bool role_switch_pending;
    bool supervision_pending;
    bool supervised;                        // Whether the controller accepted the timeout
} link_t;
static link_t links[LINK_SLOTS];

// Whether disconnect() is waiting for the HID channels to close before it closes the link.
static bool disconnect_requested = false;

// Whether page scan is on, as last set by connectable().
static bool connectable_enabled = false;

// How many link keys the stack has received since activation, so Python knows when to save them.
static uint32_t link_keys_received = 0;

// Commands are sent from a run loop timer, not from inside the event handler, since a command
// requested while BTstack is dispatching an event may find it unable to send and is not retried.
static btstack_timer_source_t pending_work_timer;
static bool names_pending = false;
static bool names_wanted = false;
static bool inquiry_mode_pending = false;

static void schedule_pending_work(void);

static void request_next_name(void) {
    names_pending = false;
    for (uint8_t i = 0; i < result_count; ++i) {
        inquiry_result_t *result = &results[i];
        if (!result->name_available) {
            inquiry_state = INQUIRY_NAMING;
            int status = gap_remote_name_request(result->address, result->page_scan_repetition_mode, result->clock_offset | 0x8000);
            if (status != 0) {
                // Check if this entry has been refused too often to keep trying
                if (++result->name_requests_refused >= NAME_REQUEST_ATTEMPTS) {
                    result->name_available = true;
                }
                names_pending = true;
            }
            return;
        }
    }
    inquiry_state = INQUIRY_IDLE;
}

static void store_name(inquiry_result_t *result, const uint8_t *name, size_t length) {
    if (length > INQUIRY_NAME_MAX) {
        // Shorten to the start of the character that would be cut in two.
        length = INQUIRY_NAME_MAX;
        while (length > 0 && (name[length] & 0xC0) == 0x80) {
            length--;
        }
    }
    memcpy(result->name, name, length);
    result->name[length] = '\0';
    result->name_available = true;
}

static void handle_inquiry_result(uint8_t *packet) {
    bd_addr_t address;
    gap_event_inquiry_result_get_bd_addr(packet, address);

    // One entry per address, the controller repeats them during an inquiry.
    for (uint8_t i = 0; i < result_count; ++i) {
        if (bd_addr_cmp(results[i].address, address) == 0) {
            return;
        }
    }
    if (result_count >= INQUIRY_MAX_RESULTS) {
        return;
    }

    inquiry_result_t *result = &results[result_count++];
    memcpy(result->address, address, sizeof(bd_addr_t));
    result->class_of_device = gap_event_inquiry_result_get_class_of_device(packet);
    result->page_scan_repetition_mode = gap_event_inquiry_result_get_page_scan_repetition_mode(packet);
    result->clock_offset = gap_event_inquiry_result_get_clock_offset(packet);
    result->rssi_available = gap_event_inquiry_result_get_rssi_available(packet);
    result->rssi = (int8_t)gap_event_inquiry_result_get_rssi(packet);
    result->name_available = false;
    result->name_requests_refused = 0;
    result->name[0] = '\0';
    if (gap_event_inquiry_result_get_name_available(packet)) {
        store_name(result, gap_event_inquiry_result_get_name(packet), gap_event_inquiry_result_get_name_len(packet));
    }
}

static void handle_remote_name(uint8_t *packet) {
    bd_addr_t address;
    hci_event_remote_name_request_complete_get_bd_addr(packet, address);
    for (uint8_t i = 0; i < result_count; ++i) {
        inquiry_result_t *result = &results[i];
        if (bd_addr_cmp(result->address, address) == 0) {
            if (hci_event_remote_name_request_complete_get_status(packet) == ERROR_CODE_SUCCESS) {
                // The name field is 248 bytes and carries no terminator when full.
                const char *name = hci_event_remote_name_request_complete_get_remote_name(packet);
                store_name(result, (const uint8_t *)name, strnlen(name, 248));
            } else {
                result->name_available = true;
            }
        }
    }
    // Check if this answers one of our own lookups, not one BTstack made for itself
    if (inquiry_state == INQUIRY_NAMING) {
        names_pending = true;
        schedule_pending_work();
    }
}

static link_t *link_for_address(const bd_addr_t address) {
    for (int i = 0; i < LINK_SLOTS; i++) {
        if (links[i].handle != HCI_CON_HANDLE_INVALID && bd_addr_cmp(links[i].address, address) == 0) {
            return &links[i];
        }
    }
    return NULL;
}

static link_t *link_for_handle(hci_con_handle_t handle) {
    for (int i = 0; i < LINK_SLOTS; i++) {
        if (handle != HCI_CON_HANDLE_INVALID && links[i].handle == handle) {
            return &links[i];
        }
    }
    return NULL;
}

static hci_con_handle_t link_handle_for(const bd_addr_t address) {
    link_t *link = link_for_address(address);
    return link == NULL ? HCI_CON_HANDLE_INVALID : link->handle;
}

static void links_clear(void) {
    memset(links, 0, sizeof(links));
    for (int i = 0; i < LINK_SLOTS; i++) {
        links[i].handle = HCI_CON_HANDLE_INVALID;
    }
}

static link_t *link_add(hci_con_handle_t handle, const bd_addr_t address) {
    for (int i = 0; i < LINK_SLOTS; i++) {
        if (links[i].handle == HCI_CON_HANDLE_INVALID) {
            memset(&links[i], 0, sizeof(link_t));
            links[i].handle = handle;
            bd_addr_copy(links[i].address, address);
            return &links[i];
        }
    }
    return NULL;
}

static void link_remove(hci_con_handle_t handle) {
    link_t *link = link_for_handle(handle);
    if (link != NULL) {
        link->handle = HCI_CON_HANDLE_INVALID;
    }
}

// Ask for the supervision timeout on a link, switching role first where this side is the slave.
// BTstack writes the timeout itself on a link that opens with this side as master.
static void link_request_supervision(link_t *link, bool opening) {
    link->supervised = false;
    link->role_switch_pending = false;
    link->supervision_pending = false;
    if (supervision_slots == 0) {
        return;
    }
    if (gap_get_role(link->handle) != HCI_ROLE_MASTER) {
        link->role_switch_pending = true;
    } else if (!opening) {
        link->supervision_pending = true;
    }
    schedule_pending_work();
}

// Send whatever the event handler left for later, one command per pass while the credit allows.
static bool run_pending_work(void) {
    bool remaining = false;
    for (int i = 0; i < LINK_SLOTS; i++) {
        link_t *link = &links[i];
        if (link->handle == HCI_CON_HANDLE_INVALID) {
            continue;
        }
        if (link->role_switch_pending) {
            link->role_switch_pending = false;
            gap_request_role(link->address, HCI_ROLE_MASTER);
        }
        if (link->supervision_pending) {
            if (hci_can_send_command_packet_now()) {
                link->supervision_pending = false;
                hci_send_cmd(&hci_write_link_supervision_timeout, link->handle, supervision_slots);
            } else {
                remaining = true;
            }
        }
    }
    if (connect_retry_pending) {
        connect_retry_pending = false;
        uint8_t status = hid_host_connect(connect_address, HID_PROTOCOL_MODE_REPORT, &hid_cid);
        if (status != ERROR_CODE_SUCCESS) {
            hid_status = status;
            hid_state = HID_FAILED;
        }
    }
    if (names_pending) {
        request_next_name();
        remaining |= names_pending;
    }
    return remaining;
}

static void pending_work_handler(btstack_timer_source_t *timer) {
    (void)timer;
    if (run_pending_work()) {
        schedule_pending_work();
    }
}

static void schedule_pending_work(void) {
    btstack_run_loop_remove_timer(&pending_work_timer);
    btstack_run_loop_set_timer_handler(&pending_work_timer, &pending_work_handler);
    btstack_run_loop_set_timer(&pending_work_timer, PENDING_WORK_INTERVAL_MS);
    btstack_run_loop_add_timer(&pending_work_timer);
}

// Forget everything about the stack's last session. Leaves the pending work timer to the caller,
// since the run loop it sits in may already be gone.
static void reset_state(void) {
    result_count = 0;
    inquiry_state = INQUIRY_IDLE;
    names_pending = false;
    names_wanted = false;
    inquiry_mode_pending = false;
    hid_cid = 0;
    hid_state = HID_DISCONNECTED;
    hid_status = 0;
    hid_descriptor_available = false;
    hid_report_count = 0;
    hid_report_read = 0;
    supervision_slots = 0;
    connect_retried = false;
    connect_retry_pending = false;
    connect_handle = HCI_CON_HANDLE_INVALID;
    connect_retry_after_disconnect = false;
    links_clear();
    disconnect_requested = false;
    connectable_enabled = false;
    link_keys_received = 0;
}

// Check if the bluetooth module has deactivated since the stack was hooked, and if so forget that
// session. The rp2 port closes the stack without reporting the power off, and frees the run loop
// and connections, so nothing here may reach into BTstack once this has happened.
static void forget_ended_session(void) {
    if (stack_hooked && !mp_bluetooth_is_active()) {
        stack_hooked = false;
        reset_state();
    }
}

static void handle_hid_event(uint8_t *packet) {
    switch (hci_event_hid_meta_get_subevent_code(packet)) {
        case HID_SUBEVENT_INCOMING_CONNECTION: {
            uint16_t incoming_cid = hid_subevent_incoming_connection_get_hid_cid(packet);
            if (hid_state == HID_CONNECTED) {
                // One pad at a time.
                hid_host_decline_connection(incoming_cid);
                break;
            }
            // A pad reaching us takes over from any page in progress, whose outcome is then ignored.
            hid_cid = incoming_cid;
            hid_subevent_incoming_connection_get_address(packet, connect_address);
            connect_handle = link_handle_for(connect_address);
            connect_retried = false;
            connect_retry_pending = false;
            connect_retry_after_disconnect = false;
            hid_state = HID_CONNECTING;
            hid_host_accept_connection(hid_cid, HID_PROTOCOL_MODE_REPORT);
            break;
        }

        case HID_SUBEVENT_CONNECTION_OPENED: {
            uint16_t opened_cid = hid_subevent_connection_opened_get_hid_cid(packet);
            uint8_t status = hid_subevent_connection_opened_get_status(packet);
            if (opened_cid != hid_cid) {
                // The page a pad took over from. Close it if it got through.
                if (status == ERROR_CODE_SUCCESS) {
                    hid_host_disconnect(opened_cid);
                }
                break;
            }
            hid_status = status;
            if (hid_status == ERROR_CODE_SUCCESS) {
                hid_state = HID_CONNECTED;
                // A fresh queue for each connection, whichever side opened it.
                hid_report_count = 0;
                hid_report_read = 0;
            } else if (hid_status == L2CAP_CONNECTION_RESPONSE_RESULT_REFUSED_SECURITY && !connect_retried) {
                gap_drop_link_key_for_bd_addr(connect_address);
                connect_retried = true;
                hid_cid = 0;
                if (connect_handle != HCI_CON_HANDLE_INVALID) {
                    connect_retry_after_disconnect = true;
                    gap_disconnect(connect_handle);
                } else {
                    connect_retry_pending = true;
                    schedule_pending_work();
                }
            } else {
                hid_cid = 0;
                hid_state = HID_FAILED;
            }
            break;
        }

        case HID_SUBEVENT_DESCRIPTOR_AVAILABLE:
            if (hid_subevent_descriptor_available_get_hid_cid(packet) != hid_cid) {
                break;
            }
            hid_descriptor_available = hid_subevent_descriptor_available_get_status(packet) == ERROR_CODE_SUCCESS;
            break;

        case HID_SUBEVENT_REPORT: {
            if (hid_subevent_report_get_hid_cid(packet) != hid_cid) {
                break;
            }
            uint16_t length = hid_subevent_report_get_report_len(packet);
            if (length > HID_REPORT_MAX) {
                length = HID_REPORT_MAX;
            }
            uint8_t slot = hid_report_count % HID_REPORT_QUEUE;
            memcpy(hid_reports[slot], hid_subevent_report_get_report(packet), length);
            hid_report_lens[slot] = length;
            hid_report_count++;
            if (hid_report_count - hid_report_read > HID_REPORT_QUEUE) {
                hid_report_read = hid_report_count - HID_REPORT_QUEUE;
            }
            break;
        }

        case HID_SUBEVENT_CONNECTION_CLOSED:
            if (hid_subevent_connection_closed_get_hid_cid(packet) != hid_cid) {
                break;
            }
            hid_cid = 0;
            hid_state = HID_DISCONNECTED;
            hid_descriptor_available = false;
            if (disconnect_requested) {
                disconnect_requested = false;
                if (connect_handle != HCI_CON_HANDLE_INVALID) {
                    gap_disconnect(connect_handle);
                }
            }
            break;

        default:
            break;
    }
}

static void hci_event_handler(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size) {
    (void)channel;
    (void)size;
    if (packet_type != HCI_EVENT_PACKET) {
        return;
    }

    switch (hci_event_packet_get_type(packet)) {
        case BTSTACK_EVENT_STATE:
            // The bluetooth module rebuilds the stack on deactivate and soft reset, dropping every
            // handler and setting, while these statics survive. A port that reports the power off
            // is forgotten here, and forget_ended_session() covers one that does not.
            if (btstack_event_state_get_state(packet) == HCI_STATE_OFF) {
                btstack_run_loop_remove_timer(&pending_work_timer);
                stack_hooked = false;
                reset_state();
            }
            break;

        case GAP_EVENT_INQUIRY_RESULT:
            handle_inquiry_result(packet);
            break;

        case GAP_EVENT_INQUIRY_COMPLETE:
            if (names_wanted) {
                inquiry_state = INQUIRY_NAMING;
                names_pending = true;
                schedule_pending_work();
            } else {
                inquiry_state = INQUIRY_IDLE;
            }
            break;

        case HCI_EVENT_REMOTE_NAME_REQUEST_COMPLETE:
            handle_remote_name(packet);
            break;

        case HCI_EVENT_LINK_KEY_NOTIFICATION:
            link_keys_received++;
            break;

        case HCI_EVENT_ROLE_CHANGE: {
            // Check if a pad accepted the switch, which lets the supervision timeout be written
            if (hci_event_role_change_get_status(packet) == ERROR_CODE_SUCCESS
                && hci_event_role_change_get_role(packet) == HCI_ROLE_MASTER
                && supervision_slots != 0) {
                bd_addr_t address;
                hci_event_role_change_get_bd_addr(packet, address);
                link_t *link = link_for_address(address);
                if (link != NULL) {
                    link->supervision_pending = true;
                    schedule_pending_work();
                }
            }
            break;
        }

        case HCI_EVENT_COMMAND_COMPLETE:
            // Return parameters are the status, then the handle the timeout was written to.
            if (hci_event_command_complete_get_command_opcode(packet) == HCI_OPCODE_HCI_WRITE_LINK_SUPERVISION_TIMEOUT) {
                const uint8_t *returned = hci_event_command_complete_get_return_parameters(packet);
                link_t *link = link_for_handle(little_endian_read_16(returned, 1));
                if (link != NULL) {
                    link->supervised = returned[0] == ERROR_CODE_SUCCESS;
                }
            }
            break;

        case HCI_EVENT_CONNECTION_COMPLETE:
            // Every link is a HID device, whichever side opened it, so each is supervised.
            if (hci_event_connection_complete_get_status(packet) == ERROR_CODE_SUCCESS) {
                hci_con_handle_t handle = hci_event_connection_complete_get_connection_handle(packet);
                bd_addr_t address;
                hci_event_connection_complete_get_bd_addr(packet, address);
                link_t *link = link_add(handle, address);
                if (link != NULL) {
                    link_request_supervision(link, true);
                }
                if (bd_addr_cmp(address, connect_address) == 0) {
                    connect_handle = handle;
                }
            }
            break;

        case HCI_EVENT_DISCONNECTION_COMPLETE:
            link_remove(hci_event_disconnection_complete_get_connection_handle(packet));
            if (hci_event_disconnection_complete_get_connection_handle(packet) == connect_handle) {
                connect_handle = HCI_CON_HANDLE_INVALID;
                if (connect_retry_after_disconnect) {
                    connect_retry_after_disconnect = false;
                    connect_retry_pending = true;
                    schedule_pending_work();
                }
            }
            break;

        case HCI_EVENT_PIN_CODE_REQUEST: {
            // Legacy pairing, for devices without Secure Simple Pairing.
            bd_addr_t address;
            hci_event_pin_code_request_get_bd_addr(packet, address);
            gap_pin_code_response(address, "0000");
            break;
        }

        case HCI_EVENT_HID_META:
            handle_hid_event(packet);
            break;

        default:
            break;
    }
}

// The link key store BTstack asks for a key from, and tells about new ones. A fixed array, cleared
// when the stack opens it on each activation. BTstack's own in-memory store keeps a static list
// across the bluetooth module's re-initialisation while the pool under it is rebuilt, and corrupts.
#define LINK_KEY_SLOTS 8

typedef struct {
    bool used;
    bd_addr_t address;
    link_key_t key;
    link_key_type_t type;
} link_key_slot_t;

static link_key_slot_t link_key_slots[LINK_KEY_SLOTS];

static link_key_slot_t *link_key_slot_for(bd_addr_t address) {
    for (int i = 0; i < LINK_KEY_SLOTS; ++i) {
        if (link_key_slots[i].used && bd_addr_cmp(link_key_slots[i].address, address) == 0) {
            return &link_key_slots[i];
        }
    }
    return NULL;
}

static void link_key_store_open(void) {
    memset(link_key_slots, 0, sizeof(link_key_slots));
}

static void link_key_store_set_local_bd_addr(bd_addr_t address) {
    (void)address;
}

static void link_key_store_close(void) {
}

static int link_key_store_get(bd_addr_t address, link_key_t key, link_key_type_t *type) {
    link_key_slot_t *slot = link_key_slot_for(address);
    if (slot == NULL) {
        return 0;
    }
    memcpy(key, slot->key, LINK_KEY_LEN);
    if (type != NULL) {
        *type = slot->type;
    }
    return 1;
}

// Replaces an entry for the same address, else takes a free slot. With every slot used, the first
// slot's key is overwritten.
static void link_key_store_put(bd_addr_t address, link_key_t key, link_key_type_t type) {
    link_key_slot_t *slot = link_key_slot_for(address);
    for (int i = 0; slot == NULL && i < LINK_KEY_SLOTS; ++i) {
        if (!link_key_slots[i].used) {
            slot = &link_key_slots[i];
        }
    }
    if (slot == NULL) {
        slot = &link_key_slots[0];
    }
    slot->used = true;
    memcpy(slot->address, address, sizeof(bd_addr_t));
    memcpy(slot->key, key, LINK_KEY_LEN);
    slot->type = type;
}

static void link_key_store_delete(bd_addr_t address) {
    link_key_slot_t *slot = link_key_slot_for(address);
    if (slot != NULL) {
        slot->used = false;
    }
}

// The iterator context is the index of the next slot to look at.
static int link_key_store_iterator_init(btstack_link_key_iterator_t *it) {
    it->context = (void *)0;
    return 1;
}

static int link_key_store_iterator_get_next(btstack_link_key_iterator_t *it, bd_addr_t address, link_key_t key, link_key_type_t *type) {
    for (uintptr_t i = (uintptr_t)it->context; i < LINK_KEY_SLOTS; ++i) {
        if (link_key_slots[i].used) {
            memcpy(address, link_key_slots[i].address, sizeof(bd_addr_t));
            memcpy(key, link_key_slots[i].key, LINK_KEY_LEN);
            *type = link_key_slots[i].type;
            it->context = (void *)(i + 1);
            return 1;
        }
    }
    it->context = (void *)(uintptr_t)LINK_KEY_SLOTS;
    return 0;
}

static void link_key_store_iterator_done(btstack_link_key_iterator_t *it) {
    (void)it;
}

static const btstack_link_key_db_t link_key_store = {
    &link_key_store_open,
    &link_key_store_set_local_bd_addr,
    &link_key_store_close,
    &link_key_store_get,
    &link_key_store_put,
    &link_key_store_delete,
    &link_key_store_iterator_init,
    &link_key_store_iterator_get_next,
    &link_key_store_iterator_done,
};

// Hook the stack. The bluetooth module calls this on every activation, after l2cap_init and before
// the controller powers on, so the HID service and page scan are up from the start.
void mp_bluetooth_btstack_classic_init(void) {
    stack_hooked = true;
    btstack_run_loop_remove_timer(&pending_work_timer);
    reset_state();

    // Results then carry RSSI and the extended inquiry response, which usually holds the name.
    // Before power on this goes out with the init sequence. On a running stack it needs the single
    // command credit, so it is sent when free, from inquiry_start.
    if (hci_get_state() == HCI_STATE_WORKING) {
        inquiry_mode_pending = hci_send_cmd(&hci_write_inquiry_mode, INQUIRY_MODE_RSSI_AND_EIR) != ERROR_CODE_SUCCESS;
    } else {
        hci_set_inquiry_mode(INQUIRY_MODE_RSSI_AND_EIR);
        inquiry_mode_pending = false;
    }

    hci_set_link_key_db(&link_key_store);
    gap_ssp_set_io_capability(SSP_IO_CAPABILITY_NO_INPUT_NO_OUTPUT);
    gap_ssp_set_auto_accept(1);
    gap_set_bondable_mode(1);

    // BTstack's HID host keeps its connection list across a rebuild of the pools under it.
    hid_host_deinit();
    hid_host_init(hid_descriptor_storage, sizeof(hid_descriptor_storage));
    hid_host_register_packet_handler(&hci_event_handler);

    // Registering the service turns page scan on. Stay unreachable until Python has loaded the
    // link keys and calls connectable(True), or a pad reconnecting early finds no key and re-pairs.
    gap_connectable_control(0);

    // Pads ask for sniff mode and may want to be master.
    gap_set_default_link_policy_settings(LM_LINK_POLICY_ENABLE_SNIFF_MODE | LM_LINK_POLICY_ENABLE_ROLE_SWITCH);
    hci_set_master_slave_policy(HCI_ROLE_MASTER);

    hci_event_callback.callback = &hci_event_handler;
    hci_add_event_handler(&hci_event_callback);
}

// BTstack's state lives in memory that only exists while the bluetooth module is active, so that is
// checked before asking BTstack anything.
static void require_stack_working(void) {
    forget_ended_session();
    if (!mp_bluetooth_is_active() || hci_get_state() != HCI_STATE_WORKING) {
        mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("Bluetooth is not active"));
    }
    if (!stack_hooked) {
        // The stack came up without calling the hook, so the HID host is set up late
        mp_bluetooth_btstack_classic_init();
    }
}

static void address_from_obj(mp_obj_t obj, bd_addr_t address) {
    mp_buffer_info_t buffer;
    mp_get_buffer_raise(obj, &buffer, MP_BUFFER_READ);
    if (buffer.len != sizeof(bd_addr_t)) {
        mp_raise_ValueError(MP_ERROR_TEXT("address must be 6 bytes"));
    }
    memcpy(address, buffer.buf, sizeof(bd_addr_t));
}

// Start an inquiry lasting duration_s seconds. With names true, a remote name request follows for
// anything found without one, which pages the device and can take seconds per entry.
static mp_obj_t btclassic_inquiry_start(size_t n_args, const mp_obj_t *args) {
    require_stack_working();
    if (inquiry_state != INQUIRY_IDLE) {
        mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("inquiry already running"));
    }

    // An inquiry is counted in units of 1.28 seconds, so the duration is rounded to the nearest.
    mp_int_t duration_ms = n_args > 0 ? mp_obj_get_int(args[0]) : 5120;
    names_wanted = n_args > 1 ? mp_obj_is_true(args[1]) : false;
    if (duration_ms < 640 || duration_ms >= 62080) {
        mp_raise_ValueError(MP_ERROR_TEXT("duration must be 1280 to 61440 ms"));
    }
    int duration_units = (int)((duration_ms + 640) / 1280);

    // The bluetooth module still has commands in flight just after activation, so give the credit
    // up to half a second to come free. The inquiry then queues behind this command.
    for (int waited_ms = 0; inquiry_mode_pending && waited_ms < 500; waited_ms += 5) {
        if (hci_can_send_command_packet_now()) {
            hci_send_cmd(&hci_write_inquiry_mode, INQUIRY_MODE_RSSI_AND_EIR);
            inquiry_mode_pending = false;
        } else {
            mp_event_wait_ms(5);
        }
    }

    result_count = 0;
    inquiry_state = INQUIRY_SCANNING;
    int status = gap_inquiry_start((uint8_t)duration_units);
    if (status != ERROR_CODE_SUCCESS) {
        inquiry_state = INQUIRY_IDLE;
        mp_raise_msg_varg(&mp_type_RuntimeError, MP_ERROR_TEXT("inquiry failed to start, status %d"), status);
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(btclassic_inquiry_start_obj, 0, 2, btclassic_inquiry_start);

// Whether an inquiry, or the name lookups that follow it, is still in progress.
static mp_obj_t btclassic_inquiry_active(void) {
    forget_ended_session();
    return mp_obj_new_bool(inquiry_state != INQUIRY_IDLE);
}
static MP_DEFINE_CONST_FUN_OBJ_0(btclassic_inquiry_active_obj, btclassic_inquiry_active);

// The devices found so far, as (address, class_of_device, rssi, name) tuples. A name that is not
// valid UTF-8 is given as None, like a missing one.
static mp_obj_t btclassic_inquiry_results(void) {
    forget_ended_session();
    mp_obj_t list = mp_obj_new_list(0, NULL);
    for (uint8_t i = 0; i < result_count; ++i) {
        inquiry_result_t *result = &results[i];
        size_t name_length = strlen(result->name);
        bool name_valid = name_length > 0;
        #if MICROPY_PY_BUILTINS_STR_UNICODE && MICROPY_PY_BUILTINS_STR_UNICODE_CHECK
        // mp_obj_new_str() raises on invalid UTF-8 under the same switches.
        name_valid = name_valid && unicode_encoding_check(MP_ENCODING_UTF8, (const byte *)result->name, name_length);
        #endif
        mp_obj_t items[4] = {
            mp_obj_new_bytes(result->address, sizeof(bd_addr_t)),
            mp_obj_new_int_from_uint(result->class_of_device),
            result->rssi_available ? mp_obj_new_int(result->rssi) : mp_const_none,
            name_valid ? mp_obj_new_str(result->name, name_length) : mp_const_none,
        };
        mp_obj_list_append(list, mp_obj_new_tuple(4, items));
    }
    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_0(btclassic_inquiry_results_obj, btclassic_inquiry_results);

// Open a HID connection to the device at address, pairing on the way if the device asks.
static mp_obj_t btclassic_connect(mp_obj_t address_obj) {
    require_stack_working();
    if (hid_state == HID_CONNECTING || hid_state == HID_CONNECTED) {
        mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("already connecting or connected"));
    }

    address_from_obj(address_obj, connect_address);
    connect_retried = false;
    connect_retry_pending = false;
    connect_retry_after_disconnect = false;
    connect_handle = link_handle_for(connect_address);

    hid_state = HID_CONNECTING;
    hid_status = 0;
    hid_descriptor_available = false;
    hid_report_count = 0;
    hid_report_read = 0;
    uint8_t status = hid_host_connect(connect_address, HID_PROTOCOL_MODE_REPORT, &hid_cid);
    if (status != ERROR_CODE_SUCCESS) {
        hid_state = HID_FAILED;
        hid_status = status;
        mp_raise_msg_varg(&mp_type_RuntimeError, MP_ERROR_TEXT("connect failed to start, status %d"), status);
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(btclassic_connect_obj, btclassic_connect);

// Close the HID connection and then the link beneath it.
static mp_obj_t btclassic_disconnect(void) {
    forget_ended_session();
    if (hid_cid != 0) {
        disconnect_requested = true;
        hid_host_disconnect(hid_cid);
    } else if (connect_handle != HCI_CON_HANDLE_INVALID) {
        gap_disconnect(connect_handle);
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(btclassic_disconnect_obj, btclassic_disconnect);

// The connection state, one of the STATE_ constants, and the last BTstack status code.
static mp_obj_t btclassic_state(void) {
    forget_ended_session();
    mp_obj_t items[2] = { mp_obj_new_int(hid_state), mp_obj_new_int(hid_status) };
    return mp_obj_new_tuple(2, items);
}
static MP_DEFINE_CONST_FUN_OBJ_0(btclassic_state_obj, btclassic_state);

// The next unread input report as (sequence number, raw bytes), or None when none is waiting.
static mp_obj_t btclassic_report(void) {
    forget_ended_session();
    if (hid_report_read == hid_report_count) {
        return mp_const_none;
    }
    uint8_t slot = hid_report_read % HID_REPORT_QUEUE;
    hid_report_read++;
    mp_obj_t items[2] = { mp_obj_new_int_from_uint(hid_report_read), mp_obj_new_bytes(hid_reports[slot], hid_report_lens[slot]) };
    return mp_obj_new_tuple(2, items);
}
static MP_DEFINE_CONST_FUN_OBJ_0(btclassic_report_obj, btclassic_report);

// How long the controller waits before declaring a silent link lost, in milliseconds. With an
// argument, sets it for every open and later connection, and 0 leaves later connections on the
// controller's default of 20 seconds. Without one, returns the setting, or 0 if none was made.
static mp_obj_t btclassic_supervision_timeout(size_t n_args, const mp_obj_t *args) {
    forget_ended_session();
    if (n_args == 0) {
        return mp_obj_new_int(supervision_slots * SUPERVISION_SLOT_US / 1000);
    }
    require_stack_working();
    mp_int_t timeout_ms = mp_obj_get_int(args[0]);
    if (timeout_ms < 0 || timeout_ms > SUPERVISION_SLOTS_MAX * SUPERVISION_SLOT_US / 1000) {
        mp_raise_ValueError(MP_ERROR_TEXT("timeout out of range"));
    }
    supervision_slots = (uint16_t)(timeout_ms * 1000 / SUPERVISION_SLOT_US);

    // BTstack writes its setting to a link that opens with this side as master, unless it is the
    // default. Writing 0 would turn supervision off altogether.
    gap_set_link_supervision_timeout(supervision_slots != 0 ? supervision_slots : HCI_LINK_SUPERVISION_TIMEOUT_DEFAULT);

    for (int i = 0; i < LINK_SLOTS; i++) {
        if (links[i].handle != HCI_CON_HANDLE_INVALID) {
            link_request_supervision(&links[i], false);
        }
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(btclassic_supervision_timeout_obj, 0, 1, btclassic_supervision_timeout);

// Whether the controller accepted the supervision timeout for the pad's link. A pad that refuses
// the role switch keeps the controller's default.
static mp_obj_t btclassic_supervised(void) {
    forget_ended_session();
    link_t *link = link_for_handle(connect_handle);
    return mp_obj_new_bool(link != NULL && link->supervised);
}
static MP_DEFINE_CONST_FUN_OBJ_0(btclassic_supervised_obj, btclassic_supervised);

// Send an output report over the interrupt channel, report_id then up to 80 bytes of data.
static mp_obj_t btclassic_send_report(mp_obj_t report_id_obj, mp_obj_t data_obj) {
    forget_ended_session();
    if (hid_state != HID_CONNECTED) {
        mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("not connected"));
    }
    mp_int_t report_id = mp_obj_get_int(report_id_obj);
    if (report_id < 0 || report_id > 255) {
        mp_raise_ValueError(MP_ERROR_TEXT("report_id must be 0 to 255"));
    }
    mp_buffer_info_t data;
    mp_get_buffer_raise(data_obj, &data, MP_BUFFER_READ);
    if (data.len > HID_OUTPUT_MAX) {
        mp_raise_ValueError(MP_ERROR_TEXT("report too long"));
    }
    memcpy(hid_output, data.buf, data.len);
    uint8_t status = hid_host_send_report(hid_cid, (uint8_t)report_id, hid_output, data.len);
    if (status != ERROR_CODE_SUCCESS) {
        mp_raise_msg_varg(&mp_type_RuntimeError, MP_ERROR_TEXT("send failed, status %d"), status);
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_2(btclassic_send_report_obj, btclassic_send_report);

// The device's HID report descriptor, or None until the connection has fetched it.
static mp_obj_t btclassic_report_descriptor(void) {
    forget_ended_session();
    if (!hid_descriptor_available || hid_cid == 0) {
        return mp_const_none;
    }
    return mp_obj_new_bytes(hid_descriptor_storage_get_descriptor_data(hid_cid), hid_descriptor_storage_get_descriptor_len(hid_cid));
}
static MP_DEFINE_CONST_FUN_OBJ_0(btclassic_report_descriptor_obj, btclassic_report_descriptor);

// Whether pads may connect to this board. Off until set, so keys can be loaded first. With an
// argument, sets it. Without one, returns it.
static mp_obj_t btclassic_connectable(size_t n_args, const mp_obj_t *args) {
    forget_ended_session();
    if (n_args == 0) {
        return mp_obj_new_bool(connectable_enabled);
    }
    require_stack_working();
    connectable_enabled = mp_obj_is_true(args[0]);
    gap_connectable_control(connectable_enabled);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(btclassic_connectable_obj, 0, 1, btclassic_connectable);

// How many link keys the stack has received since activation. A rise means a pairing to save.
static mp_obj_t btclassic_link_keys_received(void) {
    forget_ended_session();
    return mp_obj_new_int_from_uint(link_keys_received);
}
static MP_DEFINE_CONST_FUN_OBJ_0(btclassic_link_keys_received_obj, btclassic_link_keys_received);

// The stored link keys as (address, key, type) tuples.
static mp_obj_t btclassic_link_keys(void) {
    require_stack_working();
    mp_obj_t list = mp_obj_new_list(0, NULL);
    btstack_link_key_iterator_t it;
    if (gap_link_key_iterator_init(&it)) {
        bd_addr_t address;
        link_key_t key;
        link_key_type_t type;
        while (gap_link_key_iterator_get_next(&it, address, key, &type)) {
            mp_obj_t items[3] = {
                mp_obj_new_bytes(address, sizeof(bd_addr_t)),
                mp_obj_new_bytes(key, LINK_KEY_LEN),
                mp_obj_new_int(type),
            };
            mp_obj_list_append(list, mp_obj_new_tuple(3, items));
        }
        gap_link_key_iterator_done(&it);
    }
    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_0(btclassic_link_keys_obj, btclassic_link_keys);

// Store a link key for address, as returned by link_keys() on an earlier run.
static mp_obj_t btclassic_add_link_key(mp_obj_t address_obj, mp_obj_t key_obj, mp_obj_t type_obj) {
    require_stack_working();
    bd_addr_t address;
    address_from_obj(address_obj, address);
    mp_buffer_info_t key;
    mp_get_buffer_raise(key_obj, &key, MP_BUFFER_READ);
    if (key.len != LINK_KEY_LEN) {
        mp_raise_ValueError(MP_ERROR_TEXT("key must be 16 bytes"));
    }
    mp_int_t type = mp_obj_get_int(type_obj);
    if (type < COMBINATION_KEY || type > AUTHENTICATED_COMBINATION_KEY_GENERATED_FROM_P256) {
        mp_raise_ValueError(MP_ERROR_TEXT("unknown key type"));
    }
    link_key_t link_key;
    memcpy(link_key, key.buf, LINK_KEY_LEN);
    gap_store_link_key_for_bd_addr(address, link_key, (link_key_type_t)type);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_3(btclassic_add_link_key_obj, btclassic_add_link_key);

// Forget the link key for address, so the next connect pairs afresh.
static mp_obj_t btclassic_remove_link_key(mp_obj_t address_obj) {
    require_stack_working();
    bd_addr_t address;
    address_from_obj(address_obj, address);
    gap_drop_link_key_for_bd_addr(address);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(btclassic_remove_link_key_obj, btclassic_remove_link_key);

static const mp_rom_map_elem_t btclassic_module_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR_connectable), MP_ROM_PTR(&btclassic_connectable_obj) },
    { MP_ROM_QSTR(MP_QSTR_link_keys), MP_ROM_PTR(&btclassic_link_keys_obj) },
    { MP_ROM_QSTR(MP_QSTR_link_keys_received), MP_ROM_PTR(&btclassic_link_keys_received_obj) },
    { MP_ROM_QSTR(MP_QSTR_add_link_key), MP_ROM_PTR(&btclassic_add_link_key_obj) },
    { MP_ROM_QSTR(MP_QSTR_remove_link_key), MP_ROM_PTR(&btclassic_remove_link_key_obj) },
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_btclassic) },
    { MP_ROM_QSTR(MP_QSTR_inquiry_start), MP_ROM_PTR(&btclassic_inquiry_start_obj) },
    { MP_ROM_QSTR(MP_QSTR_inquiry_active), MP_ROM_PTR(&btclassic_inquiry_active_obj) },
    { MP_ROM_QSTR(MP_QSTR_inquiry_results), MP_ROM_PTR(&btclassic_inquiry_results_obj) },
    { MP_ROM_QSTR(MP_QSTR_connect), MP_ROM_PTR(&btclassic_connect_obj) },
    { MP_ROM_QSTR(MP_QSTR_disconnect), MP_ROM_PTR(&btclassic_disconnect_obj) },
    { MP_ROM_QSTR(MP_QSTR_state), MP_ROM_PTR(&btclassic_state_obj) },
    { MP_ROM_QSTR(MP_QSTR_report), MP_ROM_PTR(&btclassic_report_obj) },
    { MP_ROM_QSTR(MP_QSTR_report_descriptor), MP_ROM_PTR(&btclassic_report_descriptor_obj) },
    { MP_ROM_QSTR(MP_QSTR_send_report), MP_ROM_PTR(&btclassic_send_report_obj) },
    { MP_ROM_QSTR(MP_QSTR_supervision_timeout), MP_ROM_PTR(&btclassic_supervision_timeout_obj) },
    { MP_ROM_QSTR(MP_QSTR_supervised), MP_ROM_PTR(&btclassic_supervised_obj) },
    { MP_ROM_QSTR(MP_QSTR_STATE_DISCONNECTED), MP_ROM_INT(HID_DISCONNECTED) },
    { MP_ROM_QSTR(MP_QSTR_STATE_CONNECTING), MP_ROM_INT(HID_CONNECTING) },
    { MP_ROM_QSTR(MP_QSTR_STATE_CONNECTED), MP_ROM_INT(HID_CONNECTED) },
    { MP_ROM_QSTR(MP_QSTR_STATE_FAILED), MP_ROM_INT(HID_FAILED) },
};
static MP_DEFINE_CONST_DICT(btclassic_module_globals, btclassic_module_globals_table);

const mp_obj_module_t btclassic_user_cmodule = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&btclassic_module_globals,
};

MP_REGISTER_MODULE(MP_QSTR_btclassic, btclassic_user_cmodule);
