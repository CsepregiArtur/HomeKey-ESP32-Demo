#pragma once

#include <cstddef>
#include <cstdint>

#include "app_event_loop.hpp"

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

/**
 * @class PropRelayNotifier
 * @brief Tells an external relay node (a Wemos D1 mini) that the lock just opened.
 *
 * The D1 mini runs `d1_relay/d1_relay.ino`, hosts the access point the
 * HomeKey device is joined to, and exposes `GET /unlock` on 192.168.4.1. This class
 * subscribes to NFC tap events and issues that request once per **accepted** card tap,
 * whether the tap unlocked the lock or it was already unlocked.
 *
 * Triggering on the card tap instead of the lock state is deliberate: the lock is in
 * toggle mode by default (tap 1 unlocks, tap 2 locks, tap 3 unlocks...), so a
 * lock-state trigger would pulse the relay only on every other tap. The presentation
 * needs the relay to fire for every card.
 *
 * The request runs on its own task: event handlers execute on the default event-loop
 * task, and an HTTP round trip there would delay every other subscriber (MQTT, audit,
 * HomeKit) when the relay node is slow or missing.
 *
 * Enabled and configured at build time by the PROP_RELAY_* macros in defaults.h.
 */
class PropRelayNotifier {
 public:
  void begin();

 private:
  static void taskEntry(void *arg);
  void run();
  void sendTrigger(uint8_t source);

  AppEventLoop::SubscriptionHandle m_nfcSub;
  QueueHandle_t m_queue = nullptr;
  TaskHandle_t m_task = nullptr;
};
