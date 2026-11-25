/* Public Wi-Fi client only. See docs/protocols for the wire format.
 * Local states describe requests, never confirmed oscilloscope RUN/STOP state.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "driver/gpio.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#if !CONFIG_IDF_TARGET_ESP32S3
#error "Select esp32s3 for the button controller, not the wireless module target."
#endif

#define WIFI_READY_BIT BIT0
#define WIFI_LOST_BIT BIT1
#define DISCOVERY_PORT 63333
#define SERVICE_PORT 8888
#define DEBOUNCE_MS 40
#define LONG_PRESS_MS 2000
#define BUTTON_POLL_INTERVAL_MS 10
#define DISCOVERY_TIMEOUT_MS 3000
#define LOGIN_TIMEOUT_MS 3000
#define HEARTBEAT_INTERVAL_MS 1000
#define HEARTBEAT_TIMEOUT_MS 3500
#define SYNC_SETTLE_MS 1000
#define PARAMETER_TIMEOUT_MS 3000
#define TRANSFER_TIMEOUT_MS 30000
#define TRANSFER_QUIET_MS 1000
#define ACK_HISTORY_COUNT 8
#define ACK_RECEIVE_IDLE_MS 200
#define ACK_RETRY_TIMEOUT_MS 100
#define CONTROL_SEND_RETRY_MS 50
#define MAX_DATAGRAM_BYTES 1472
#define MAX_CONTROL_DATAGRAM_BYTES 100
#define SESSION_TOKEN_BYTES 4
#define LOGIN_REQUEST_BYTES 24
#define LOGIN_RESPONSE_BYTES 16
#define PARAMETER_PAYLOAD_BYTES 152

static const char *TAG = "button_controller";
static const char SYNC_COMMAND[] = ":CONTROLenabled 0x0000000000000000,0x0000000000000001\n";
static const char RUN_COMMAND[] = ":Work:RUN 0x0000000000000002,0x0000000000000000\n";
static const char STOP_COMMAND[] = ":Work:STOP 0x0000000000000002,0x0000000000000000\n";

/* DS4T252 public ranges; time values below are per division in ps. */
static const uint64_t TIMEBASE_PS_PER_DIV[] = {
    5000ULL, 10000ULL, 20000ULL, 50000ULL, 100000ULL, 200000ULL, 500000ULL,
    1000000ULL, 2000000ULL, 5000000ULL, 10000000ULL, 20000000ULL, 50000000ULL,
    100000000ULL, 200000000ULL, 500000000ULL, 1000000000ULL, 2000000000ULL,
    5000000000ULL, 10000000000ULL, 20000000000ULL, 50000000000ULL,
    100000000000ULL, 200000000000ULL, 500000000000ULL,
    1000000000000ULL, 2000000000000ULL, 5000000000000ULL, 10000000000000ULL,
};
static const uint64_t VDIV_UV_PER_DIV[] = {
    1000, 2000, 5000, 10000, 20000, 50000, 100000, 200000, 500000,
    1000000, 2000000, 5000000,
};

/* Public :PROBEfactor values: physical probe ratio multiplied by 1000. */
static const uint64_t PROBE_RATIO_MILLI[] = {
    100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000,
    100000, 200000, 500000, 1000000,
};

typedef enum {
    BUTTON_STOP, /* Poll STOP before other external keys. */
    BUTTON_RUN,
    BUTTON_TIMEBASE,
    BUTTON_INVERT,
    BUTTON_VDIV,
    BUTTON_PROBE_RATIO,
    BUTTON_EXIT,
    BUTTON_COUNT,
} button_id_t;

typedef enum {
    PARAMETER_NONE,
    PARAMETER_TIMEBASE,
    PARAMETER_INVERT,
    PARAMETER_VDIV,
    PARAMETER_PROBE_RATIO,
} parameter_action_t;

static const int BUTTON_GPIOS[BUTTON_COUNT] = {
    [BUTTON_STOP] = CONFIG_BUTTON_CONTROLLER_STOP_GPIO,
    [BUTTON_RUN] = CONFIG_BUTTON_CONTROLLER_RUN_GPIO,
    [BUTTON_TIMEBASE] = CONFIG_BUTTON_CONTROLLER_TIMEBASE_GPIO,
    [BUTTON_INVERT] = CONFIG_BUTTON_CONTROLLER_INVERT_GPIO,
    [BUTTON_VDIV] = CONFIG_BUTTON_CONTROLLER_VDIV_GPIO,
    [BUTTON_PROBE_RATIO] = CONFIG_BUTTON_CONTROLLER_PROBE_RATIO_GPIO,
    [BUTTON_EXIT] = CONFIG_BUTTON_CONTROLLER_GPIO,
};

typedef enum {
    SESSION_IDLE,
    SESSION_DISCOVERING,
    SESSION_LOGIN_PENDING,
    SESSION_SYNC_PENDING,
    SESSION_READY,
    SESSION_RUN_REQUESTED,
    SESSION_STOP_PENDING,
} session_phase_t;

typedef struct {
    bool valid;
    uint32_t batch_id;
    uint32_t received_mask;
    uint32_t last_sent_mask;
    int64_t last_ack_returned_ms;
    /* Temporary ACK timing probes; duplicates must not overwrite the first full ACK. */
    int64_t first_complete_ms;
    int64_t first_full_ack_started_ms;
    int64_t first_full_ack_returned_ms;
    bool pending;
    bool immediate;
    int64_t retry_since_ms;
} ack_record_t;

typedef struct {
    int socket_fd;
    session_phase_t phase;
    struct sockaddr_in peer;
    bool logged_in;
    uint32_t session_token;
    bool device_found;
    bool multiple_devices;
    char device_id[15];
    bool exit_requested;
    bool transfer_head_seen;
    bool transfer_end_seen;
    int64_t deadline_ms;
    int64_t next_heartbeat_ms;
    int64_t last_heartbeat_ms;
    int64_t last_peer_packet_ms;
    int64_t last_fragment_ms;
    ack_record_t ack_history[ACK_HISTORY_COUNT];
    size_t next_ack_slot;
    bool newest_batch_valid;
    uint32_t newest_batch_id;
    bool ack_busy_reported;
    uint32_t transfer_fragments;
    uint32_t transfer_duplicates;
    uint32_t transfer_retired_fragments;
    uint32_t transfer_invalid_fragments;
    uint32_t transfer_acks_sent;
    uint32_t transfer_ack_send_errors;
    int64_t transfer_max_send_call_ms;
    int64_t transfer_max_send_started_ms;
    uint16_t transfer_max_send_command;
    int64_t transfer_max_receive_gap_ms;
    int64_t last_receive_call_ms;
    parameter_action_t pending_parameter;
    int64_t parameter_deadline_ms;
    uint16_t deferred_control_command;
    uint32_t deferred_control_batch_id;
    uint32_t deferred_control_section_bit;
    uint8_t deferred_parameter_payload[PARAMETER_PAYLOAD_BYTES];
} controller_session_t;

typedef struct {
    bool raw_pressed;
    bool stable_pressed;
    bool release_seen;
    bool long_press_sent;
    int64_t raw_changed_ms;
    int64_t pressed_since_ms;
} button_state_t;

static EventGroupHandle_t s_wifi_events;
static esp_netif_t *s_station_netif;
static bool s_initial_discovery_pending = true;
/* Only app_main owns the session, socket and button. Wi-Fi callbacks set bits. */
static controller_session_t s_session = {.socket_fd = -1};
static uint8_t s_receive_buffer[MAX_DATAGRAM_BYTES + 1];

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

static uint16_t read_u16_le(const uint8_t *bytes)
{
    return (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
}

static uint32_t read_u32_le(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static uint64_t read_u64_le(const uint8_t *bytes)
{
    return (uint64_t)read_u32_le(bytes) | ((uint64_t)read_u32_le(bytes + 4) << 32);
}

static void write_u16_le(uint8_t *bytes, uint16_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
}

static void write_u32_le(uint8_t *bytes, uint32_t value)
{
    for (size_t index = 0; index < 4; ++index) {
        bytes[index] = (uint8_t)(value >> (8 * index));
    }
}

static bool transient_send_error(int send_error)
{
    return send_error == ENOMEM || send_error == ENOBUFS || send_error == EAGAIN ||
           send_error == EWOULDBLOCK || send_error == EINTR;
}

/* Zero means accepted by the local stack, not delivered to the instrument. */
static int try_send_packet(const void *packet, size_t length, const struct sockaddr_in *peer)
{
    if (length < 2 || length > MAX_CONTROL_DATAGRAM_BYTES) {
        return EMSGSIZE;
    }
    const uint8_t *wire_data = packet;
    uint8_t session_packet[MAX_CONTROL_DATAGRAM_BYTES];
    uint16_t command = read_u16_le(wire_data);
    if (command != 100 && command != 666) {
        if (!s_session.logged_in || s_session.session_token == 0) {
            return ENOTCONN;
        }
        if (length > sizeof(session_packet) - SESSION_TOKEN_BYTES) {
            return EMSGSIZE;
        }
        /* Insert token after cmd; preserve the original body and its padding.
         * The module removes these four bytes before dispatching the command.
         * ACK uses this same path so bounded retries also carry the token.
         */
        write_u16_le(session_packet, command);
        write_u32_le(session_packet + 2, s_session.session_token);
        memcpy(session_packet + 2 + SESSION_TOKEN_BYTES, wire_data + 2, length - 2);
        length += SESSION_TOKEN_BYTES;
        wire_data = session_packet;
    }
    int64_t send_started_ms = now_ms();
    ssize_t sent_bytes = sendto(s_session.socket_fd, wire_data, length, 0,
                               (const struct sockaddr *)peer, sizeof(*peer));
    int send_error = sent_bytes == (ssize_t)length ? 0 : (sent_bytes < 0 ? errno : EIO);
    int64_t send_call_ms = now_ms() - send_started_ms;
    if (s_session.phase == SESSION_STOP_PENDING && send_call_ms > s_session.transfer_max_send_call_ms) {
        s_session.transfer_max_send_call_ms = send_call_ms;
        s_session.transfer_max_send_started_ms = send_started_ms;
        s_session.transfer_max_send_command = command;
    }
    return send_error;
}

static bool send_packet(const void *packet, size_t length, const struct sockaddr_in *peer)
{
    int64_t deadline_ms = now_ms() + CONTROL_SEND_RETRY_MS;
    int send_error;
    while ((send_error = try_send_packet(packet, length, peer)) != 0) {
        if (!transient_send_error(send_error) || now_ms() >= deadline_ms) {
            unsigned command = length >= 2 ? read_u16_le((const uint8_t *)packet) : 0;
            ESP_LOGE(TAG, "UDP send failed: cmd=%u bytes=%u errno=%d (%s)",
                     command, (unsigned)length, send_error, strerror(send_error));
            return false;
        }
        /* Only retry rejected sends. ACK retries use the nonblocking main loop. */
        vTaskDelay(1);
    }
    return true;
}

static bool send_command(uint16_t command)
{
    uint8_t packet[2];
    write_u16_le(packet, command);
    return send_packet(packet, sizeof(packet), &s_session.peer);
}

static bool send_scpi(const char *command)
{
    uint8_t packet[MAX_CONTROL_DATAGRAM_BYTES - SESSION_TOKEN_BYTES];
    size_t length = strlen(command);
    if (length > sizeof(packet) - 2) {
        return false;
    }
    write_u16_le(packet, 4);
    memcpy(packet + 2, command, length);
    return send_packet(packet, length + 2, &s_session.peer);
}

static void log_transfer_summary(void)
{
    ESP_LOGI(TAG, "Transfer summary: fragments=%lu duplicates=%lu retired=%lu invalid=%lu ack_sent=%lu ack_send_errors=%lu head=%u end=%u",
             (unsigned long)s_session.transfer_fragments, (unsigned long)s_session.transfer_duplicates,
             (unsigned long)s_session.transfer_retired_fragments, (unsigned long)s_session.transfer_invalid_fragments,
             (unsigned long)s_session.transfer_acks_sent, (unsigned long)s_session.transfer_ack_send_errors,
             (unsigned)s_session.transfer_head_seen, (unsigned)s_session.transfer_end_seen);
    ESP_LOGI(TAG, "[DEBUG-s3ack] timing: max_send_call_ms=%lld cmd=%u started_ms=%lld max_receive_gap_ms=%lld",
             (long long)s_session.transfer_max_send_call_ms, (unsigned)s_session.transfer_max_send_command,
             (long long)s_session.transfer_max_send_started_ms, (long long)s_session.transfer_max_receive_gap_ms);
}

static void close_session(const char *reason)
{
    if (s_session.phase == SESSION_STOP_PENDING) {
        log_transfer_summary();
    }
    if (s_session.socket_fd >= 0) {
        if (s_session.logged_in) {
            /* LOGOUT restores local operation; there is no logout reply. */
            (void)send_command(101);
        }
        close(s_session.socket_fd);
    }
    memset(&s_session, 0, sizeof(s_session));
    s_session.socket_fd = -1;
    s_session.phase = SESSION_IDLE;
    ESP_LOGW(TAG, "%s; check DSTouch touch/collection state. Press RUN to reconnect only.", reason);
}

static bool valid_device_id(const char *device_id)
{
    if (strlen(device_id) != 12) {
        return false;
    }
    for (size_t index = 0; index < 12; ++index) {
        char digit = device_id[index];
        if (!((digit >= '0' && digit <= '9') || (digit >= 'A' && digit <= 'F'))) {
            return false;
        }
    }
    return true;
}

static void begin_discovery(void)
{
    s_initial_discovery_pending = false;
    if (!(xEventGroupGetBits(s_wifi_events) & WIFI_READY_BIT)) {
        ESP_LOGW(TAG, "Wi-Fi not ready; wait for an IP address, then short press.");
        return;
    }
    memset(&s_session, 0, sizeof(s_session));
    s_session.socket_fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in local = {.sin_family = AF_INET, .sin_port = 0,
                                .sin_addr.s_addr = htonl(INADDR_ANY)};
    int broadcast_enabled = 1;
    if (s_session.socket_fd < 0 ||
        setsockopt(s_session.socket_fd, SOL_SOCKET, SO_BROADCAST,
                   &broadcast_enabled, sizeof(broadcast_enabled)) != 0 ||
        bind(s_session.socket_fd, (const struct sockaddr *)&local, sizeof(local)) != 0) {
        close_session("Cannot open UDP socket");
        return;
    }
    int flags = fcntl(s_session.socket_fd, F_GETFL, 0);
    if (flags < 0 || fcntl(s_session.socket_fd, F_SETFL, flags | O_NONBLOCK) != 0) {
        close_session("Cannot enable nonblocking UDP");
        return;
    }
    socklen_t local_length = sizeof(local);
    esp_netif_ip_info_t address_info;
    if (getsockname(s_session.socket_fd, (struct sockaddr *)&local, &local_length) != 0 ||
        esp_netif_get_ip_info(s_station_netif, &address_info) != ESP_OK) {
        close_session("Cannot get local address");
        return;
    }
    struct sockaddr_in broadcast = {.sin_family = AF_INET, .sin_port = htons(DISCOVERY_PORT)};
    broadcast.sin_addr.s_addr = address_info.ip.addr | ~address_info.netmask.addr;
    uint8_t packet[4];
    write_u16_le(packet, 666);
    write_u16_le(packet + 2, ntohs(local.sin_port));
    if (!send_packet(packet, sizeof(packet), &broadcast)) {
        close_session("Discovery send failed");
        return;
    }
    s_session.phase = SESSION_DISCOVERING;
    s_session.deadline_ms = now_ms() + DISCOVERY_TIMEOUT_MS;
    ESP_LOGI(TAG, "Discovering modules for 3 seconds...");
}

static void handle_discovery(const uint8_t *packet, size_t length,
                             const struct sockaddr_in *source)
{
    /* Some devices append fields after the documented 68-byte prefix. */
    if (length < 68 || source->sin_port != htons(DISCOVERY_PORT) ||
        memchr(packet + 2, 0, 15) == NULL || memchr(packet + 17, 0, 15) == NULL ||
        memchr(packet + 32, 0, 20) == NULL || memchr(packet + 52, 0, 16) == NULL) {
        return;
    }
    const char *device_id = (const char *)packet + 2;
    const char *device_name = (const char *)packet + 17;
    const char *product_id = (const char *)packet + 32;
    struct in_addr address;
    if (!valid_device_id(device_id) || device_name[0] == '\0' ||
        inet_pton(AF_INET, (const char *)packet + 52, &address) != 1 ||
        address.s_addr != source->sin_addr.s_addr) {
        return;
    }
    ESP_LOGI(TAG, "Found module ID=%s name=%s product=%s", device_id, device_name, product_id);
    if (CONFIG_BUTTON_CONTROLLER_DEVICE_ID[0] != '\0' &&
        strcmp(device_id, CONFIG_BUTTON_CONTROLLER_DEVICE_ID) != 0) {
        return;
    }
    if (s_session.device_found &&
        (strcmp(s_session.device_id, device_id) != 0 ||
         s_session.peer.sin_addr.s_addr != source->sin_addr.s_addr)) {
        s_session.multiple_devices = true;
        return;
    }
    s_session.device_found = true;
    memcpy(s_session.device_id, device_id, strlen(device_id) + 1);
    s_session.peer = *source;
    s_session.peer.sin_port = htons(SERVICE_PORT);
}

static void begin_login(void)
{
    if (!s_session.device_found || s_session.multiple_devices) {
        close_session(s_session.multiple_devices ? "Multiple modules; configure target module ID" :
                      "No target module; check network and close other clients");
        return;
    }
    /* Fresh login: token at offset 16 is zero; trailing padding is also zero.
     * This demo clears tokens on exit/failure and does not resume old sessions.
     */
    const uint8_t packet[LOGIN_REQUEST_BYTES] = {100, 0, 0, 0, 0, 0, 0, 0,
                               0xBB, 0x6F, 0x5D, 0x4C, 0x3B, 0x2A, 0x19, 0x18};
    if (!send_packet(packet, sizeof(packet), &s_session.peer)) {
        close_session("Login send failed");
        return;
    }
    s_session.phase = SESSION_LOGIN_PENDING;
    s_session.deadline_ms = now_ms() + LOGIN_TIMEOUT_MS;
}

static void process_acked_control(const ack_record_t *record);

static bool flush_ack_record(ack_record_t *record)
{
    if (!record->pending) {
        return true;
    }
    int64_t current_ms = now_ms();
    /* New complete batches and control replies are marked immediate.
     * Partial and duplicate-only updates wait until peer traffic is quiet.
     */
    if (record->retry_since_ms == 0 && !record->immediate &&
        current_ms - s_session.last_peer_packet_ms < ACK_RECEIVE_IDLE_MS) {
        return true;
    }
    uint8_t ack[12] = {0};
    write_u16_le(ack, 103);
    write_u32_le(ack + 4, record->batch_id);
    write_u32_le(ack + 8, record->received_mask);
    int64_t ack_started_ms = now_ms();
    int send_error = try_send_packet(ack, sizeof(ack), &s_session.peer);
    int64_t ack_returned_ms = now_ms();
    if (send_error == 0) {
        record->last_sent_mask = record->received_mask;
        record->last_ack_returned_ms = ack_returned_ms;
        if (record->received_mask == UINT32_MAX && record->first_full_ack_returned_ms == 0) {
            record->first_full_ack_started_ms = ack_started_ms;
            record->first_full_ack_returned_ms = ack_returned_ms;
        }
        record->pending = false;
        record->immediate = false;
        record->retry_since_ms = 0;
        if (s_session.phase == SESSION_STOP_PENDING) {
            s_session.transfer_acks_sent++;
        }
        process_acked_control(record);
        return s_session.phase != SESSION_IDLE;
    }
    if (s_session.phase == SESSION_STOP_PENDING) {
        s_session.transfer_ack_send_errors++;
    }
    if (transient_send_error(send_error)) {
        if (record->retry_since_ms == 0) {
            record->retry_since_ms = current_ms;
        }
        if (current_ms - record->retry_since_ms < ACK_RETRY_TIMEOUT_MS) {
            if (!s_session.ack_busy_reported) {
                ESP_LOGW(TAG, "ACK send busy: errno=%d (%s); keeping latest bitmap for bounded retry.",
                         send_error, strerror(send_error));
                s_session.ack_busy_reported = true;
            }
            return false;
        }
    }
    ESP_LOGE(TAG, "ACK send failed: batch=%lu mask=0x%08lx errno=%d (%s)",
             (unsigned long)record->batch_id, (unsigned long)record->received_mask,
             send_error, strerror(send_error));
    close_session("ACK send failed or retry deadline expired");
    return false;
}

static void flush_pending_acks(void)
{
    if (!s_session.logged_in) {
        return;
    }
    for (size_t index = 0; index < ACK_HISTORY_COUNT; ++index) {
        if (!flush_ack_record(&s_session.ack_history[index])) {
            return; /* Congested: receive more data before retrying on the next pass. */
        }
    }
}

static bool has_pending_acks(void)
{
    for (size_t index = 0; index < ACK_HISTORY_COUNT; ++index) {
        if (s_session.ack_history[index].pending) {
            return true;
        }
    }
    return false;
}

static bool next_parameter_value(const uint64_t *values, size_t count,
                                 uint64_t current, uint64_t *next)
{
    for (size_t index = 0; index < count; ++index) {
        if (values[index] == current) {
            *next = values[(index + 1) % count];
            return true;
        }
    }
    return false;
}

static void apply_parameter_step(const uint8_t *payload)
{
    parameter_action_t action = s_session.pending_parameter;
    if (action == PARAMETER_NONE || read_u16_le(payload) != 1) {
        return;
    }
    if (now_ms() >= s_session.parameter_deadline_ms) {
        close_session("Parameter read timed out; no setting sent");
        return;
    }
    s_session.pending_parameter = PARAMETER_NONE;
    uint64_t next_value = 0;
    char command[98];
    int command_length;
    if (action == PARAMETER_TIMEBASE) {
        uint64_t total_time_ps = read_u64_le(payload + 8);
        if (total_time_ps % 10 != 0 ||
            !next_parameter_value(TIMEBASE_PS_PER_DIV,
                                  sizeof(TIMEBASE_PS_PER_DIV) / sizeof(TIMEBASE_PS_PER_DIV[0]),
                                  total_time_ps / 10, &next_value)) {
            ESP_LOGW(TAG, "Unsupported module timebase; no setting sent.");
            return;
        }
        command_length = snprintf(command, sizeof(command), ":SAMPLEtime 0x%016llX\n",
                                  (unsigned long long)(next_value * 10));
    } else if (action == PARAMETER_VDIV) {
        if (!next_parameter_value(VDIV_UV_PER_DIV,
                                  sizeof(VDIV_UV_PER_DIV) / sizeof(VDIV_UV_PER_DIV[0]),
                                  read_u64_le(payload + 56), &next_value)) {
            ESP_LOGW(TAG, "Unsupported module CH1 V/div; no setting sent.");
            return;
        }
        command_length = snprintf(command, sizeof(command),
                                  ":ANALOG:CHANNEL:Vdiv 0x0000000000000000,0x%016llX\n",
                                  (unsigned long long)next_value);
    } else if (action == PARAMETER_PROBE_RATIO) {
        if (!next_parameter_value(PROBE_RATIO_MILLI,
                                  sizeof(PROBE_RATIO_MILLI) / sizeof(PROBE_RATIO_MILLI[0]),
                                  read_u64_le(payload + 72), &next_value)) {
            ESP_LOGW(TAG, "Unsupported module CH1 probe ratio; no setting sent.");
            return;
        }
        command_length = snprintf(command, sizeof(command),
                                  ":PROBEfactor 0x0000000000000000,0x%016llX\n",
                                  (unsigned long long)next_value);
    } else {
        uint16_t current_invert = read_u16_le(payload + 42);
        if (current_invert > 1) {
            ESP_LOGW(TAG, "Invalid module CH1 Invert; no setting sent.");
            return;
        }
        next_value = current_invert == 0 ? 1 : 0;
        command_length = snprintf(command, sizeof(command),
                                  ":ANALOG:CHANNEL:Invert 0x0000000000000000,0x%016llX\n",
                                  (unsigned long long)next_value);
    }
    if (command_length < 0 || (size_t)command_length >= sizeof(command) || !send_scpi(command)) {
        close_session("Parameter setting send failed");
        return;
    }
    if (action == PARAMETER_TIMEBASE) {
        ESP_LOGI(TAG, "Timebase REQUEST sent: %llu ps/div; observe DSTouch.",
                 (unsigned long long)next_value);
    } else if (action == PARAMETER_VDIV) {
        ESP_LOGI(TAG, "CH1 V/div REQUEST sent: %llu uV/div; observe DSTouch.",
                 (unsigned long long)next_value);
    } else if (action == PARAMETER_PROBE_RATIO) {
        ESP_LOGI(TAG, "CH1 probe ratio REQUEST sent: %llu.%03llux; observe DSTouch.",
                 (unsigned long long)(next_value / 1000), (unsigned long long)(next_value % 1000));
    } else {
        ESP_LOGI(TAG, "CH1 Invert REQUEST sent: %s; observe DSTouch.", next_value ? "ON" : "OFF");
    }
}

static void request_stop(void);

static void process_acked_control(const ack_record_t *record)
{
    if (s_session.deferred_control_command == 0 ||
        record->batch_id != s_session.deferred_control_batch_id ||
        (record->last_sent_mask & s_session.deferred_control_section_bit) == 0) {
        return;
    }
    /* Consume once, only after the local stack accepted the matching ACK.
     * Retransmissions may need another ACK but must not repeat the operation.
     */
    uint16_t command = s_session.deferred_control_command;
    s_session.deferred_control_command = 0;
    if (command == 1) {
        apply_parameter_step(s_session.deferred_parameter_payload);
    } else if (command == 11) {
        if (s_session.phase == SESSION_RUN_REQUESTED) {
            request_stop();
        } else if (s_session.phase != SESSION_STOP_PENDING) {
            /* An idle exit must not wait for a waveform that may never arrive. */
            close_session("Device requested exit sync; no RUN/transfer pending");
            return;
        }
        if (s_session.phase != SESSION_IDLE) {
            ESP_LOGI(TAG, "Device requested exit sync; waiting for wave end, then LOGOUT. No automatic RUN.");
        }
    }
}

static void handle_fragment(const uint8_t *packet, size_t length)
{
    if (length < 10 || length > MAX_DATAGRAM_BYTES) {
        if (s_session.phase == SESSION_STOP_PENDING) {
            s_session.transfer_invalid_fragments++;
        }
        return;
    }
    uint16_t section_index = read_u16_le(packet + 2);
    uint32_t batch_id = read_u32_le(packet + 4);
    uint16_t user_command = read_u16_le(packet + 8);
    if (section_index >= 32 ||
        (user_command == 1 && length != 10 + PARAMETER_PAYLOAD_BYTES) ||
        (user_command == 6 && length != 50) ||
        (user_command >= 8 && user_command <= 11 && length != 10) ||
        ((user_command == 1 || user_command == 6) && read_u16_le(packet + 10) != user_command)) {
        if (s_session.phase == SESSION_STOP_PENDING) {
            s_session.transfer_invalid_fragments++;
        }
        return;
    }
    if (s_session.phase == SESSION_STOP_PENDING) {
        s_session.transfer_fragments++;
    }
    uint32_t batch_delta = batch_id - s_session.newest_batch_id;
    bool stale_batch = s_session.newest_batch_valid && batch_delta >= UINT32_C(0x80000000);
    if (stale_batch) {
        /* This module advances batches only after all previous sections were ACKed.
         * A late datagram from a retired batch needs no new ACK: an old ACK can
         * wake the module's wait for the current batch and consume its retries.
         */
        if (s_session.phase == SESSION_STOP_PENDING) {
            s_session.transfer_retired_fragments++;
        }
        return;
    }
    if (!s_session.newest_batch_valid || batch_delta != 0) {
        if (s_session.deferred_control_command != 0) {
            close_session("New batch arrived before the control response ACK was sent");
            return;
        }
        for (size_t index = 0; index < ACK_HISTORY_COUNT; ++index) {
            s_session.ack_history[index].pending = false;
            s_session.ack_history[index].immediate = false;
            s_session.ack_history[index].retry_since_ms = 0;
        }
        s_session.newest_batch_id = batch_id;
        s_session.newest_batch_valid = true;
    }
    ack_record_t *record = NULL;
    for (size_t index = 0; index < ACK_HISTORY_COUNT; ++index) {
        if (s_session.ack_history[index].valid && s_session.ack_history[index].batch_id == batch_id) {
            record = &s_session.ack_history[index];
            break;
        }
    }
    if (record == NULL) {
        record = &s_session.ack_history[s_session.next_ack_slot];
        if (record->pending) {
            close_session("ACK history full while sends are pending");
            return;
        }
        s_session.next_ack_slot = (s_session.next_ack_slot + 1) % ACK_HISTORY_COUNT;
        *record = (ack_record_t){.valid = true, .batch_id = batch_id};
    }
    uint32_t section_bit = UINT32_C(1) << section_index;
    bool duplicate = (record->received_mask & section_bit) != 0;
    record->received_mask |= section_bit;
    record->pending = true;
    s_session.last_fragment_ms = now_ms();
    if (duplicate) {
        if (s_session.phase == SESSION_STOP_PENDING) {
            s_session.transfer_duplicates++;
        }
        return;
    }
    if (record->received_mask == UINT32_MAX) {
        record->first_complete_ms = s_session.last_fragment_ms;
    }
    /* One parameter read can be outstanding. Exit supersedes that operation.
     * Keep a payload copy: the receive buffer is reused while ACK sends retry.
     */
    if (user_command == 1 && s_session.pending_parameter != PARAMETER_NONE &&
        !s_session.exit_requested && s_session.deferred_control_command == 0) {
        s_session.deferred_control_command = 1;
        s_session.deferred_control_batch_id = batch_id;
        s_session.deferred_control_section_bit = section_bit;
        memcpy(s_session.deferred_parameter_payload, packet + 10, PARAMETER_PAYLOAD_BYTES);
    } else if (user_command == 11) {
        s_session.pending_parameter = PARAMETER_NONE;
        s_session.exit_requested = true;
        if (s_session.deferred_control_command != 11) {
            s_session.deferred_control_command = 11;
            s_session.deferred_control_batch_id = batch_id;
            s_session.deferred_control_section_bit = section_bit;
        }
    }
    /* A new fragment completing the bitmap is confirmed before reading more.
     * Duplicates return above and only schedule an ACK after receive idle.
     * Parameter/exit requests are confirmed before follow-up control commands.
     */
    if (record->received_mask == UINT32_MAX || user_command == 1 || user_command == 11) {
        record->immediate = true;
        (void)flush_ack_record(record);
        if (s_session.phase == SESSION_IDLE) {
            return;
        }
    }
    if (user_command == 9 || user_command == 10) {
        ESP_LOGW(TAG, "[DEBUG-s3ack] Wave event=%u batch=%lu section=%u; recent ACK state follows.",
                 (unsigned)user_command, (unsigned long)batch_id, (unsigned)section_index);
        for (size_t index = 0; index < ACK_HISTORY_COUNT; ++index) {
            const ack_record_t *history = &s_session.ack_history[index];
            if (history->valid) {
                ESP_LOGW(TAG, "[DEBUG-s3ack] batch=%lu received=0x%08lx sent=0x%08lx pending=%u ack_age_ms=%lld ack_return_ms=%lld full_ms=%lld first_ack_start_ms=%lld first_ack_return_ms=%lld",
                         (unsigned long)history->batch_id, (unsigned long)history->received_mask,
                         (unsigned long)history->last_sent_mask, (unsigned)history->pending,
                         (long long)(history->last_sent_mask != 0 ? now_ms() - history->last_ack_returned_ms : -1),
                         (long long)history->last_ack_returned_ms, (long long)history->first_complete_ms,
                         (long long)history->first_full_ack_started_ms, (long long)history->first_full_ack_returned_ms);
            }
        }
        record->immediate = true;
        (void)flush_ack_record(record);
        if (s_session.phase == SESSION_IDLE) {
            return;
        }
        close_session("Wave transfer failed/cancelled; no automatic RUN retry");
    } else if (user_command == 6 && s_session.phase == SESSION_STOP_PENDING) {
        s_session.transfer_head_seen = true;
    } else if (user_command == 8 && s_session.phase == SESSION_STOP_PENDING) {
        s_session.transfer_end_seen = true;
        ESP_LOGI(TAG, "Wave end received; ACK queued, payload discarded (not a STOP execution receipt).");
    }
}

static void receive_packets(void)
{
    /* Bound each pass so heavy wave traffic cannot starve button/heartbeat work. */
    for (unsigned count = 0; count < 32 && s_session.socket_fd >= 0; ++count) {
        struct sockaddr_in source;
        socklen_t source_length = sizeof(source);
        if (s_session.phase == SESSION_STOP_PENDING) {
            int64_t receive_call_ms = now_ms();
            int64_t receive_gap_ms = receive_call_ms - s_session.last_receive_call_ms;
            if (receive_gap_ms > s_session.transfer_max_receive_gap_ms) {
                s_session.transfer_max_receive_gap_ms = receive_gap_ms;
            }
            s_session.last_receive_call_ms = receive_call_ms;
        }
        ssize_t length = recvfrom(s_session.socket_fd, s_receive_buffer, sizeof(s_receive_buffer),
                                  0, (struct sockaddr *)&source, &source_length);
        if (length < 0) {
            if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
                close_session("UDP receive failed");
            }
            return;
        }
        if (length < 2 || length > MAX_DATAGRAM_BYTES || source.sin_family != AF_INET) {
            continue;
        }
        uint16_t command = read_u16_le(s_receive_buffer);
        if (s_session.phase == SESSION_DISCOVERING) {
            if (command == 666) {
                handle_discovery(s_receive_buffer, (size_t)length, &source);
            }
            continue;
        }
        if (source.sin_addr.s_addr != s_session.peer.sin_addr.s_addr ||
            source.sin_port != s_session.peer.sin_port) {
            continue;
        }
        /* Heartbeats also end ACK receive-idle, but not waveform quiet time. */
        s_session.last_peer_packet_ms = now_ms();
        if (command == 100 && s_session.phase == SESSION_LOGIN_PENDING) {
            if (length != LOGIN_RESPONSE_BYTES) {
                ESP_LOGE(TAG, "Login response length=%u; expected %u for session-token firmware.",
                         (unsigned)length, (unsigned)LOGIN_RESPONSE_BYTES);
                close_session("Incompatible or malformed login response");
                return;
            }
            uint32_t login_error = read_u32_le(s_receive_buffer + 4);
            if (login_error != 0) {
                const char *reason = login_error == 1 ? "another client is online" :
                                     login_error == 2 ? "module is reserving a reconnect session" :
                                     login_error == 3 ? "session token was rejected" : "unknown login error";
                ESP_LOGW(TAG, "Login rejected: %s (code=%lu, reconnect wait=%u s).",
                         reason, (unsigned long)login_error,
                         (unsigned)read_u16_le(s_receive_buffer + 12));
                close_session("Close the other client or wait for protection to expire, then press D/RUN");
                return;
            }
            uint32_t session_token = read_u32_le(s_receive_buffer + 8);
            if (session_token == 0) {
                close_session("Invalid zero token in successful login response");
                return;
            }
            s_session.session_token = session_token;
            s_session.logged_in = true;
            ESP_LOGI(TAG, "Session-token login accepted; no automatic RUN.");
            s_session.last_heartbeat_ms = now_ms();
            s_session.next_heartbeat_ms = now_ms() + HEARTBEAT_INTERVAL_MS;
            if (!send_command(102) || !send_scpi(SYNC_COMMAND)) {
                close_session("Cannot send heartbeat/sync request");
                return;
            }
            s_session.phase = SESSION_SYNC_PENDING;
            s_session.deadline_ms = now_ms() + SYNC_SETTLE_MS;
            ESP_LOGW(TAG, "Sync REQUEST sent. Confirm DSTouch is locked before pressing external keys. No automatic RUN.");
        } else if (s_session.logged_in && command == 104 && length == 2) {
            s_session.last_heartbeat_ms = now_ms();
        } else if (s_session.logged_in && command == 500) {
            handle_fragment(s_receive_buffer, (size_t)length);
        }
    }
}

static void request_stop(void)
{
    s_session.pending_parameter = PARAMETER_NONE;
    if (s_session.deferred_control_command == 1) {
        s_session.deferred_control_command = 0;
    }
    if (!send_scpi(STOP_COMMAND)) {
        close_session("STOP send failed");
        return;
    }
    s_session.phase = SESSION_STOP_PENDING;
    s_session.transfer_fragments = 0;
    s_session.transfer_duplicates = 0;
    s_session.transfer_retired_fragments = 0;
    s_session.transfer_invalid_fragments = 0;
    s_session.transfer_acks_sent = 0;
    s_session.transfer_ack_send_errors = 0;
    s_session.transfer_max_send_call_ms = 0;
    s_session.transfer_max_send_started_ms = 0;
    s_session.transfer_max_send_command = 0;
    s_session.transfer_max_receive_gap_ms = 0;
    s_session.last_receive_call_ms = now_ms();
    s_session.ack_busy_reported = false;
    s_session.transfer_head_seen = false;
    s_session.transfer_end_seen = false;
    s_session.last_fragment_ms = now_ms();
    s_session.deadline_ms = now_ms() + TRANSFER_TIMEOUT_MS;
    ESP_LOGI(TAG, "STOP REQUEST sent; observe DSTouch. Receiving/ACKing wave traffic, sync stays enabled.");
}

static void handle_button(button_id_t button_id, bool long_press)
{
    if (s_session.deferred_control_command == 11) {
        ESP_LOGI(TAG, "Device exit ACK pending; key ignored, not queued.");
        return;
    }
    if (button_id == BUTTON_EXIT && long_press) {
        s_initial_discovery_pending = false;
        if (s_session.phase == SESSION_RUN_REQUESTED) {
            s_session.exit_requested = true;
            request_stop();
        } else if (s_session.phase == SESSION_STOP_PENDING) {
            s_session.exit_requested = true;
            ESP_LOGI(TAG, "Exit requested; waiting for transfer end, at most 30 seconds from STOP.");
        } else {
            close_session("Demo ended");
        }
        return;
    }
    if (button_id == BUTTON_EXIT) {
        return; /* BOOT is reserved for long-press exit. */
    }
    if (s_session.phase == SESSION_IDLE) {
        if (button_id == BUTTON_RUN) {
            begin_discovery();
        }
        return;
    }
    if (s_session.phase != SESSION_READY && s_session.phase != SESSION_RUN_REQUESTED) {
        ESP_LOGI(TAG, "Connecting or receiving wave traffic; key ignored, not queued.");
        return;
    }
    /* STOP must remain available during parameter reads. */
    if (button_id == BUTTON_STOP) {
        request_stop();
    } else if (s_session.pending_parameter != PARAMETER_NONE) {
        ESP_LOGI(TAG, "Button ignored: parameter read pending; not queued.");
    } else if (button_id == BUTTON_RUN && s_session.phase == SESSION_READY) {
        if (!send_scpi(RUN_COMMAND)) {
            close_session("RUN send failed");
            return;
        }
        s_session.phase = SESSION_RUN_REQUESTED;
        ESP_LOGI(TAG, "RUN REQUEST sent; observe DSTouch. Use STOP key to stop.");
    } else if (button_id == BUTTON_TIMEBASE || button_id == BUTTON_INVERT ||
               button_id == BUTTON_VDIV || button_id == BUTTON_PROBE_RATIO) {
        if (!send_command(1)) {
            close_session("Parameter read send failed");
            return;
        }
        s_session.pending_parameter = button_id == BUTTON_TIMEBASE ? PARAMETER_TIMEBASE :
                                      button_id == BUTTON_INVERT ? PARAMETER_INVERT :
                                      button_id == BUTTON_VDIV ? PARAMETER_VDIV : PARAMETER_PROBE_RATIO;
        s_session.parameter_deadline_ms = now_ms() + PARAMETER_TIMEOUT_MS;
        ESP_LOGI(TAG, "Reading module parameters before changing one setting; other parameter keys are not queued.");
    } else if (button_id == BUTTON_RUN) {
        ESP_LOGI(TAG, "RUN already requested; duplicate RUN ignored.");
    }
}

static void poll_button(button_state_t *button, button_id_t button_id)
{
    int64_t current_ms = now_ms();
    bool pressed = gpio_get_level(BUTTON_GPIOS[button_id]) == 0;
    if (pressed != button->raw_pressed) {
        button->raw_pressed = pressed;
        button->raw_changed_ms = current_ms;
    }
    if (current_ms - button->raw_changed_ms < DEBOUNCE_MS) {
        return;
    }
    if (!pressed && !button->stable_pressed) {
        button->release_seen = true;
    }
    if (pressed != button->stable_pressed) {
        button->stable_pressed = pressed;
        if (pressed) {
            button->pressed_since_ms = current_ms;
            button->long_press_sent = false;
            /* Trigger once on a debounced press, never on release or repeat.
             * A key held at boot or pressed while busy must be released before
             * it can cause a later action. BOOT remains long-press only.
             */
            if (button->release_seen && button_id != BUTTON_EXIT) {
                handle_button(button_id, false);
            }
        } else {
            button->release_seen = true;
        }
    }
    if (button_id == BUTTON_EXIT && pressed && button->release_seen && !button->long_press_sent &&
        current_ms - button->pressed_since_ms >= LONG_PRESS_MS) {
        button->long_press_sent = true;
        handle_button(button_id, true);
    }
}

static void tick_session(void)
{
    int64_t current_ms = now_ms();
    if (s_session.phase == SESSION_DISCOVERING && current_ms >= s_session.deadline_ms) {
        begin_login();
    } else if (s_session.phase == SESSION_LOGIN_PENDING && current_ms >= s_session.deadline_ms) {
        close_session("Login timed out");
    }
    if (!s_session.logged_in) {
        return;
    }
    if (s_session.pending_parameter != PARAMETER_NONE && current_ms >= s_session.parameter_deadline_ms) {
        close_session("Parameter read timed out; no setting sent");
        return;
    }
    if (current_ms - s_session.last_heartbeat_ms >= HEARTBEAT_TIMEOUT_MS) {
        close_session("Heartbeat timed out; local request state cleared");
        return;
    }
    if (current_ms >= s_session.next_heartbeat_ms) {
        if (!send_command(102)) {
            close_session("Heartbeat send failed");
            return;
        }
        s_session.next_heartbeat_ms = current_ms + HEARTBEAT_INTERVAL_MS;
    }
    if (s_session.phase == SESSION_SYNC_PENDING && current_ms >= s_session.deadline_ms) {
        s_session.phase = SESSION_READY;
        ESP_LOGI(TAG, "Ready for button input, NOT a sync confirmation. External keys enabled; hold BOOT 2s to exit.");
    } else if (s_session.phase == SESSION_STOP_PENDING) {
        if (s_session.transfer_head_seen && s_session.transfer_end_seen && !has_pending_acks() &&
            current_ms - s_session.last_fragment_ms >= TRANSFER_QUIET_MS) {
            if (s_session.exit_requested) {
                close_session("Demo ended after wave traffic");
            } else {
                log_transfer_summary();
                s_session.phase = SESSION_READY;
                ESP_LOGI(TAG, "Transfer quiet. Confirm device stopped; RUN and parameter keys are available.");
            }
        } else if (current_ms >= s_session.deadline_ms) {
            close_session("Wave transfer timed out; inspect device before reconnecting");
        }
    }
}

static void wifi_event_handler(void *argument, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    (void)argument;
    (void)event_data;
    if ((event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) ||
        (event_base == IP_EVENT && event_id == IP_EVENT_STA_LOST_IP)) {
        xEventGroupClearBits(s_wifi_events, WIFI_READY_BIT);
        xEventGroupSetBits(s_wifi_events, WIFI_LOST_BIT);
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(s_wifi_events, WIFI_READY_BIT);
    }
}

void app_main(void)
{
    size_t ssid_length = strlen(CONFIG_BUTTON_CONTROLLER_WIFI_SSID);
    size_t password_length = strlen(CONFIG_BUTTON_CONTROLLER_WIFI_PASSWORD);
    if (ssid_length == 0 || ssid_length > 32 || password_length > 64 ||
        (CONFIG_BUTTON_CONTROLLER_DEVICE_ID[0] != '\0' &&
         !valid_device_id(CONFIG_BUTTON_CONTROLLER_DEVICE_ID))) {
        ESP_LOGE(TAG, "Invalid configuration. Set Wi-Fi, module ID and button GPIO in menuconfig.");
        return;
    }
    uint64_t button_pin_mask = 0;
    for (size_t index = 0; index < BUTTON_COUNT; ++index) {
        int gpio = BUTTON_GPIOS[index];
        /* Conservative WROOM-1 N16R8 selection: preserve storage, USB, UART and straps. */
        bool reserved = gpio == 0 || gpio == 3 || gpio == 19 || gpio == 20 ||
                        (gpio >= 22 && gpio <= 37) || gpio >= 43;
        if (gpio < 0 || gpio > 48 || !GPIO_IS_VALID_GPIO(gpio) ||
            (reserved && !(index == BUTTON_EXIT && gpio == 0))) {
            ESP_LOGE(TAG, "Invalid/reserved button GPIO: %d; check menuconfig and board wiring.", gpio);
            return;
        }
        uint64_t pin_bit = UINT64_C(1) << gpio;
        if ((button_pin_mask & pin_bit) != 0) {
            ESP_LOGE(TAG, "Duplicate button GPIO: %d", gpio);
            return;
        }
        button_pin_mask |= pin_bit;
    }
    gpio_config_t button_config = {
        .pin_bit_mask = button_pin_mask,
        .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE, .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&button_config));
    /* Do not erase NVS automatically on an error. */
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    s_wifi_events = xEventGroupCreate();
    if (s_wifi_events == NULL) {
        ESP_LOGE(TAG, "Cannot allocate Wi-Fi event group");
        return;
    }
    s_station_netif = esp_netif_create_default_wifi_sta();
    if (s_station_netif == NULL) {
        ESP_LOGE(TAG, "Cannot create Wi-Fi station");
        return;
    }
    wifi_init_config_t wifi_init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wifi_init));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_LOST_IP, wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    wifi_config_t wifi_config = {0};
    memcpy(wifi_config.sta.ssid, CONFIG_BUTTON_CONTROLLER_WIFI_SSID, ssid_length);
    memcpy(wifi_config.sta.password, CONFIG_BUTTON_CONTROLLER_WIFI_PASSWORD, password_length);
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));

    bool was_wifi_ready = false;
    int64_t next_wifi_connect_ms = 0;
    button_state_t buttons[BUTTON_COUNT] = {0};
    ESP_LOGI(TAG, "Six-key controller: session-token protocol, firmware baseline=1.0.0, wave head=40 bytes.");
    ESP_LOGI(TAG, "ACK policy: new full batch immediate; partial/duplicate after 200ms peer receive idle; retired batches discarded.");
    ESP_LOGI(TAG, "UDP receive: socket-ready wakeup; button poll wait up to %dms; no fixed delay with queued packets.", BUTTON_POLL_INTERVAL_MS);
    ESP_LOGI(TAG, "[DEBUG-s3ack] Timing enabled: send call duration, receive call gap, first full ACK start/return.");
    ESP_LOGI(TAG, "Key response: on press after 40ms debounce; no fixed key gap; parameter replies ACKed immediately.");
    ESP_LOGI(TAG, "Keys: RUN=%d STOP=%d TIMEBASE=%d CH1_INVERT=%d CH1_VDIV=%d CH1_PROBE_RATIO=%d; BOOT=%d hold 2s to exit.",
             BUTTON_GPIOS[BUTTON_RUN], BUTTON_GPIOS[BUTTON_STOP], BUTTON_GPIOS[BUTTON_TIMEBASE],
             BUTTON_GPIOS[BUTTON_INVERT], BUTTON_GPIOS[BUTTON_VDIV],
             BUTTON_GPIOS[BUTTON_PROBE_RATIO], BUTTON_GPIOS[BUTTON_EXIT]);
    while (true) {
        EventBits_t wifi_bits = xEventGroupWaitBits(s_wifi_events, WIFI_LOST_BIT, pdTRUE, pdFALSE, 0);
        bool wifi_ready = (wifi_bits & WIFI_READY_BIT) != 0;
        if ((wifi_bits & WIFI_LOST_BIT) && s_session.phase != SESSION_IDLE) {
            close_session("Wi-Fi disconnected; reconnect requires a new button press");
            s_initial_discovery_pending = false;
        }
        if (!wifi_ready && now_ms() >= next_wifi_connect_ms) {
            esp_err_t result = esp_wifi_connect();
            if (result != ESP_OK) {
                ESP_LOGW(TAG, "Wi-Fi connect: %s", esp_err_to_name(result));
            }
            next_wifi_connect_ms = now_ms() + 5000;
        }
        if (wifi_ready && !was_wifi_ready) {
            ESP_LOGI(TAG, "Wi-Fi IP ready. Only use this demo with DS4T252; close DSWave first.");
            if (s_initial_discovery_pending) {
                begin_discovery();
            } else {
                ESP_LOGI(TAG, "Press RUN to establish a new session only; no automatic RUN.");
            }
        }
        was_wifi_ready = wifi_ready;
        if (wifi_ready) {
            receive_packets();
            flush_pending_acks();
            tick_session();
        }
        for (size_t index = 0; index < BUTTON_COUNT; ++index) {
            poll_button(&buttons[index], (button_id_t)index);
        }
        if (wifi_ready && s_session.socket_fd >= 0) {
            /* Wake as soon as a datagram arrives; queued traffic must not wait
             * for the next button poll. The timeout keeps idle keys responsive.
             */
            fd_set read_fds;
            FD_ZERO(&read_fds);
            FD_SET(s_session.socket_fd, &read_fds);
            struct timeval receive_wait = {.tv_sec = 0, .tv_usec = BUTTON_POLL_INTERVAL_MS * 1000};
            int ready_count = select(s_session.socket_fd + 1, &read_fds, NULL, NULL, &receive_wait);
            if (ready_count < 0 && errno != EINTR) {
                close_session("UDP receive wait failed");
            }
        } else {
            vTaskDelay(pdMS_TO_TICKS(BUTTON_POLL_INTERVAL_MS));
        }
    }
}
