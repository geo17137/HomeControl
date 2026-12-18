#include "alexa.h"

#ifdef ALEXA

void initAlexa() {
  // By default, fauxmoESP creates it's own webserver on the defined port
  // The TCP port must be 80 for gen3 devices (default is 1901)
  // This has to be done before the call to enable()
  fauxmo.createServer(true); // not needed, this is the default value
  fauxmo.setPort(80); // This is required for gen3 devices
  // You have to call enable(true) once you have a WiFi connection
  // You can enable or disable the library at any moment
  // Disabling it will prevent the devices from being discovered and switched
  fauxmo.enable(true);
}

void cuisine() {
  if (_state) {
    on(O_FOUR);
    mqttPublish(TOPIC_STATUS_CUISINE, "on");
    return;
  }
  off(O_FOUR);
  mqttPublish(TOPIC_STATUS_CUISINE, "off");
}

void vmc() {
  if (_state) {
    if (_value < 130 && _value > 100) {
      // Marche forcée lente
      setVmc(CMD_VMC_SLOW);      
      return;
    }
    if (_value > 240) {
      // Marche forcée rapide
      setVmc(CMD_VMC_FAST);      
      return;
    }
    if (_value < 100) {
      setVmc(CMD_VMC_PROG);      
      return;
    }
  }
  setVmc(0);
}

void clim() {
  if (_state) {
    startPac();
#ifdef PERSISTANT_PAC
    cPersistantParam->set(PAC, 1);
#endif
  }
  else {
    stopPac();
#ifdef PERSISTANT_PAC
    cPersistantParam->set(PAC, 0);
#endif
  } 
#ifdef PERSISTANT_PAC
  filePersistantParam->writeFile(cPersistantParam->getStr(), "w");
#endif
}

void setClimTemp() {
//    static char buffer[10];
//    mqttClient.publish(TOPIC_PAC_IR_TEMP, itoa(_value, buffer, 10));  
}

void arrosage() {
  if (_state) {
    startWatering(TIMEOUT);
    wateringNoTimeOut = 0;
    return;
  }
  stopWatering();
}

void garage() {    
  if (_state && garageStatus == GARAGE_CLOSE)  {
    //Serial.println("1. mqttClient.publish(TOPIC_GARAGE_OPEN_CLOSE, \"1\")");
    mqttPublish(TOPIC_GARAGE_OPEN_CLOSE, "1");
    return;
  }
  if (!_state && (garageStatus == GARAGE_OPEN || garageStatus == GARAGE_NOT_CLOSE))  {
    // Serial.println("2. mqttClient.publish(TOPIC_GARAGE_OPEN_CLOSE, \"1\")");
    mqttPublish(TOPIC_GARAGE_OPEN_CLOSE, "1");
    return;
  }    
}

void irrigation() {
  if (_state)  
    startTankFilling();
  else
    stopTankFilling();  
} 

void arrose_citrons() {
  if (_state)  
    onVanneEst();
  else
    offVanneEst();  
}

/**
 * @brief Exécute une commande Alexa. Appelée par loop() (via runInLoop1), jamais par la
 *        tâche async_tcp : les fonctions de funcToCall[] modifient les relais, les
 *        timers, les fichiers de paramètres et publient sur MQTT.
 * @param arg (id << 16) | (value << 8) | state
 */
static void alexaDispatch(uint32_t arg) {
  unsigned id = (arg >> 16) & 0xFF;
  _value = (unsigned char)((arg >> 8) & 0xFF);
  _state = (arg & 0xFF) != 0;
  // Par prudence on vérifie l'indice
  if (id < SIZE)
    funcToCall[id]();
}

void addDevices() {
  // Ne pas modifier l'ordre
  fauxmo.addDevice(S_CUISINE);
  fauxmo.addDevice(S_VMC);
  fauxmo.addDevice(S_LANCE_ARROSAGE);
  fauxmo.addDevice(S_CLIM);
  fauxmo.addDevice(S_GARAGE);  
  fauxmo.addDevice(S_IRRIGATION);
  fauxmo.addDevice(S_CITRON);
// fauxmo.addDevice(S_PAC_TEMP);

  fauxmo.onSetState([](unsigned char device_id, const char * device_name, bool state, unsigned char value) {
      
  // Rappel lorsqu'une commande Alexa est reçue.
  // Vous pouvez utiliser device_id ou device_name pour choisir l'élément sur lequel effectuer une action (relais, LED, etc.).
  // L'état est un booléen (ON/OFF) et la valeur un nombre compris entre 0 et 255 (si vous dites « mettre l'éclairage de la cuisine à 50 % », vous recevrez un 128).
  // Attention à ne pas trop tarder : il s'agit d'un rappel. Quittez dès que possible.
  // Si vous devez effectuer une action plus complexe, définissez un indicateur et traitez-le dans votre boucle principale..
        
  // Serial.printf("[MAIN] Device #%d (%s) state: %s value: %d\n", device_id, device_name, state ? "ON" : "OFF", value);
  // La vérification de l'identifiant de l'appareil est plus simple si vous êtes certain de l'ordre dans lequel ils sont chargés et qu'il ne change pas.
  // Sinon, la comparaison du nom de l'appareil est plus sûre.

    // Ce callback s'exécute dans la tâche async_tcp, pas dans loop() : il ne touche à rien
    // (relais, MQTT, LCD, fichiers) et confie la commande à loop() par une file.
    // Si la file est pleine la commande est perdue et comptée (loopSyncDropped()).
    runInLoop1(alexaDispatch, ((uint32_t)device_id << 16) | ((uint32_t)value << 8) | (state ? 1u : 0u));
  });
}
#endif
