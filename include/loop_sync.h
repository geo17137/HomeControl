#ifndef LOOP_SYNC_H
#define LOOP_SYNC_H
/*
  Communication sure entre les taches FreeRTOS et la tache loop() d'Arduino.

  Probleme traite
  ---------------
  Plusieurs contextes d'execution touchent aux memes objets non protégés :
    - loop()            : boucle Arduino, MQTT (PubSubCallback), LCD, fichiers
    - Tmr Svc           : callbacks des timers monoXxx (t_cree / t_start)
    - async_tcp         : callback FauxmoESP (commandes Alexa)
  Le client PubSubClient, le LCD (I2C) et les objets FileLittleFS ne sont pas
  prévus pour etre utilisés par plusieurs taches en meme temps.

  Principe
  --------
  Les autres taches ne touchent plus à ces objets : elles deposent un petit
  message dans une file FreeRTOS, que loop() vide à chaque passage.
    - mqttPublish()  : publie directement si appelé depuis loop(), sinon file.
    - runInLoop()    : fait exécuter fn() par loop().
    - runInLoop1()   : idem avec un argument 32 bits.

  Regles
  ------
  - Ne jamais appeler depuis une ISR.
  - Aucun appel bloquant : si la file est pleine le message est perdu et compté
    (loopSyncDropped()), la tache appelante n'est jamais bloquée.
  - Les commandes de sécurité (couper un relais) ne doivent PAS passer par la
    file : loop() peut etre occupée plusieurs secondes (reconnexion WiFi/MQTT).
    Elles restent directes, protégées par le verrou de io.cpp.
  - Les fonctions passées à runInLoop() s'exécutent dans loop() : elles peuvent
    donc utiliser mqttClient, le LCD et les fichiers sans precaution.
*/
#include <Arduino.h>
#include <stdint.h>

#define LOOP_SYNC_QUEUE_LEN    16   // messages en attente
#define LOOP_SYNC_TOPIC_MAX    48   // NUL compris
#define LOOP_SYNC_PAYLOAD_MAX  32   // NUL compris

typedef void (*LoopFn0)();
typedef void (*LoopFn1)(uint32_t);

// A appeler en tout premier dans setup() (la tache appelante devient "la tache loop")
void loopSyncInit();

// true si la tache courante est celle qui a appelé loopSyncInit()
bool loopSyncIsLoopTask();

// Publication MQTT utilisable depuis n'importe quelle tache (sauf ISR).
// Retourne false si le message est rejeté (file pleine, topic/payload trop longs)
// ou, depuis loop(), si PubSubClient::publish a échoué.
bool mqttPublish(const char* topic, const char* payload);

// Fait exécuter fn par loop(). Depuis loop() : exécution immédiate.
bool runInLoop(LoopFn0 fn);
bool runInLoop1(LoopFn1 fn, uint32_t arg);

// A appeler depuis loop() : exécute au plus maxMsgs messages. Retourne le nombre traité.
unsigned loopSyncDrain(unsigned maxMsgs);

// Nombre cumulé de messages perdus (file pleine, message trop long, file non initialisée)
uint32_t loopSyncDropped();

// A fournir par l'application (main.cpp) : appel direct à mqttClient.publish().
// Ne doit etre appelée que depuis loop().
extern bool mqttPublishDirect(const char* topic, const char* payload);

#endif
