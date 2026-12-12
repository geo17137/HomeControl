/**
 * @file loop_sync.cpp
 * @brief File d'évènements vers la tache loop() (voir loop_sync.h).
 */
#include "loop_sync.h"
#include <string.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>

static const uint8_t KIND_PUBLISH = 1;
static const uint8_t KIND_CALL0   = 2;
static const uint8_t KIND_CALL1   = 3;

struct LoopMsg {
  uint8_t  kind;
  LoopFn0  fn0;
  LoopFn1  fn1;
  uint32_t arg;
  char     topic[LOOP_SYNC_TOPIC_MAX];
  char     payload[LOOP_SYNC_PAYLOAD_MAX];
};

// Ecrits une seule fois par loopSyncInit(), avant la création des timers et du
// serveur Alexa : les autres taches ne font que les lire.
static QueueHandle_t s_queue    = NULL;
static TaskHandle_t  s_loopTask = NULL;
static uint32_t      s_dropped  = 0;

static inline void countDrop() {
  __atomic_fetch_add(&s_dropped, 1, __ATOMIC_RELAXED);
}

void loopSyncInit() {
  if (s_queue == NULL)
    s_queue = xQueueCreate(LOOP_SYNC_QUEUE_LEN, sizeof(LoopMsg));
  s_loopTask = xTaskGetCurrentTaskHandle();
}

bool loopSyncIsLoopTask() {
  return s_loopTask != NULL && xTaskGetCurrentTaskHandle() == s_loopTask;
}

uint32_t loopSyncDropped() {
  return __atomic_load_n(&s_dropped, __ATOMIC_RELAXED);
}

// Dépose un message sans jamais bloquer l'appelant.
static bool post(const LoopMsg& m) {
  if (s_queue == NULL || xQueueSend(s_queue, &m, 0) != pdTRUE) {
    countDrop();
    return false;
  }
  return true;
}

bool mqttPublish(const char* topic, const char* payload) {
  if (topic == NULL)
    return false;
  if (payload == NULL)
    payload = "";
  if (loopSyncIsLoopTask())
    return mqttPublishDirect(topic, payload);
  if (strlen(topic) >= LOOP_SYNC_TOPIC_MAX || strlen(payload) >= LOOP_SYNC_PAYLOAD_MAX) {
    countDrop();
    return false;
  }
  LoopMsg m;
  memset(&m, 0, sizeof(m));
  m.kind = KIND_PUBLISH;
  strcpy(m.topic, topic);
  strcpy(m.payload, payload);
  return post(m);
}

bool runInLoop(LoopFn0 fn) {
  if (fn == NULL)
    return false;
  if (loopSyncIsLoopTask()) {
    fn();
    return true;
  }
  LoopMsg m;
  memset(&m, 0, sizeof(m));
  m.kind = KIND_CALL0;
  m.fn0 = fn;
  return post(m);
}

bool runInLoop1(LoopFn1 fn, uint32_t arg) {
  if (fn == NULL)
    return false;
  if (loopSyncIsLoopTask()) {
    fn(arg);
    return true;
  }
  LoopMsg m;
  memset(&m, 0, sizeof(m));
  m.kind = KIND_CALL1;
  m.fn1 = fn;
  m.arg = arg;
  return post(m);
}

unsigned loopSyncDrain(unsigned maxMsgs) {
  if (s_queue == NULL || !loopSyncIsLoopTask())
    return 0;
  unsigned n = 0;
  LoopMsg m;
  while (n < maxMsgs && xQueueReceive(s_queue, &m, 0) == pdTRUE) {
    n++;
    switch (m.kind) {
      case KIND_PUBLISH:
        mqttPublishDirect(m.topic, m.payload);
        break;
      case KIND_CALL0:
        if (m.fn0) m.fn0();
        break;
      case KIND_CALL1:
        if (m.fn1) m.fn1(m.arg);
        break;
      default:
        break;
    }
  }
  return n;
}
