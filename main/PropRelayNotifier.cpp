#include "PropRelayNotifier.hpp"

#include "LockManager.hpp"
#include "defaults.h"
#include "eventStructs.hpp"

#include "esp_http_client.h"
#include "esp_log.h"

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include <span>
#include <system_error>

namespace {

constexpr const char *TAG = "PropRelay";

constexpr UBaseType_t kQueueDepth = 4;
constexpr uint32_t kTaskStackBytes = 6144;
constexpr UBaseType_t kTaskPriority = 3;
constexpr int kRequestTimeoutMs = 2500;
constexpr int kMaxAttempts = 2;

/**
 * @brief Issue one GET to the relay node.
 *
 * A fresh client is constructed per attempt on purpose: after a timeout the handle can
 * still hold a half-closed connection, and reusing it makes the retry less reliable than
 * the failure it is meant to recover from.
 *
 * @return true when the node answered with a 2xx status.
 */
bool performOnce(uint8_t source, int &status) {
  esp_http_client_config_t config = {};
  config.url = PROP_RELAY_URL;
  config.method = HTTP_METHOD_GET;
  config.timeout_ms = kRequestTimeoutMs;
  config.disable_auto_redirect = true;

  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (client == nullptr) {
    ESP_LOGW(TAG, "Could not create an HTTP client for %s", PROP_RELAY_URL);
    return false;
  }
  if (PROP_RELAY_TOKEN[0] != '\0') {
    esp_http_client_set_header(client, "X-Relay-Token", PROP_RELAY_TOKEN);
  }

  const esp_err_t err = esp_http_client_perform(client);
  status = err == ESP_OK ? esp_http_client_get_status_code(client) : 0;
  esp_http_client_cleanup(client);

  if (err != ESP_OK) {
    // The error code, not esp_err_to_name(): this build disables the name lookup table,
    // so the name is "UNKNOWN ERROR" for every code.
    ESP_LOGW(TAG, "Request to %s failed (err=%d, source=%u)", PROP_RELAY_URL,
             static_cast<int>(err), source);
    return false;
  }
  return status >= 200 && status < 300;
}

}  // namespace

void PropRelayNotifier::begin() {
#if PROP_RELAY_ENABLED
  m_queue = xQueueCreate(kQueueDepth, sizeof(uint8_t));
  if (m_queue == nullptr) {
    ESP_LOGE(TAG, "Could not create the trigger queue; relay notifications disabled.");
    return;
  }

  if (xTaskCreate(&PropRelayNotifier::taskEntry, "prop_relay", kTaskStackBytes, this,
                  kTaskPriority, &m_task) != pdPASS) {
    ESP_LOGE(TAG, "Could not create the worker task; relay notifications disabled.");
    vQueueDelete(m_queue);
    m_queue = nullptr;
    return;
  }

  m_nfcSub = AppEventLoop::subscribe(
      NFC_EVENT, NFC_TAP_EVENT, [this](const uint8_t *data, size_t size) {
        if (data == nullptr || size == 0) {
          return;
        }
        std::span<const uint8_t> payload(data, size);
        std::error_code ec;
        NfcEvent tap = alpaca::deserialize<NfcEvent>(payload, ec);
        if (ec) {
          return;
        }

        bool accepted = false;
        if (tap.type == HOMEKEY_TAP) {
          EventHKTap hk = alpaca::deserialize<EventHKTap>(tap.data, ec);
          accepted = !ec && hk.status;
        } else if (tap.type == GUEST_TAP) {
          EventGuestTap guest = alpaca::deserialize<EventGuestTap>(tap.data, ec);
          accepted = !ec && guest.status;
        }
        if (!accepted) {
          return;
        }

        const uint8_t source = static_cast<uint8_t>(LockManager::NFC);
        // Non-blocking by design: this runs on the default event-loop task. A full queue
        // means the node is already being notified faster than it can answer, which is
        // exactly the moment a dropped duplicate is harmless.
        if (xQueueSend(m_queue, &source, 0) != pdTRUE) {
          ESP_LOGW(TAG, "Trigger queue full; dropping one card trigger.");
        }
      });

  if (!m_nfcSub.is_valid()) {
    ESP_LOGE(TAG, "Could not subscribe to NFC events; relay notifications disabled.");
    return;
  }
  ESP_LOGW(TAG, "Accepted card taps will be sent to %s", PROP_RELAY_URL);
#else
  ESP_LOGI(TAG, "Prop relay notifications are disabled at build time.");
#endif
}

void PropRelayNotifier::taskEntry(void *arg) {
  static_cast<PropRelayNotifier *>(arg)->run();
}

void PropRelayNotifier::run() {
  for (;;) {
    uint8_t source = 0;
    if (xQueueReceive(m_queue, &source, portMAX_DELAY) == pdTRUE) {
      sendTrigger(source);
    }
  }
}

void PropRelayNotifier::sendTrigger(uint8_t source) {
  int status = 0;
  for (int attempt = 1; attempt <= kMaxAttempts; ++attempt) {
    if (performOnce(source, status)) {
      ESP_LOGW(TAG, "Relay triggered (source=%u, HTTP %d)", source, status);
      return;
    }
    if (attempt < kMaxAttempts) {
      vTaskDelay(pdMS_TO_TICKS(200));
    }
  }
  ESP_LOGW(TAG, "Relay node %s did not accept the trigger (last HTTP %d, source=%u)",
           PROP_RELAY_URL, status, source);
}
