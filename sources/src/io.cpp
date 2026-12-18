
/**
 * @file io.cpp
 * @brief Implementation of I/O functions for ESP32 or ES32A08 board.
 * 
 * This file contains functions to handle input and output operations
 * either directly on an ESP32 or via shift registers on the ES32A08 board.
 * 
 * The functions include:
 * - readByteInput: Reads 8 opto-isolated inputs from the ES32A08 board.
 * - put74HC595: Writes an 8-bit field to the relay outputs.
 * - clear74HC595: Resets the shift registers.
 * - writeBitOutput: Writes a bit to a relay output.
 * - readBitsInput: Reads a specified input bit.
 * 
 * The ES32A08 board uses bits 16-23 for output values and bits 0-7 for input data.
 * 
 * @note The code is conditionally compiled with the ES32A08 macro.
 * 
 * @see io.h
 */
#include "io.h"

#ifdef ES32A08

// Les bits 16..23 contiennent les valeurs en sortie
// Les bits 0..7 contiennent les données en entrée
static unsigned fieldBitIO;

// Valeur à écrire dans les regsitres à décalage
static unsigned outputShiftedValue;

/*
 * Accès concurrents
 * -----------------
 * on()/off() sont appelés depuis plusieurs tâches FreeRTOS (loop, callbacks des timers
 * monoXxx dans Tmr Svc, éventuellement l'ISR du bouton) sur deux coeurs.
 * Sans protection :
 *  - fieldBitIO est modifié par lecture-modification-écriture dans readByteInput()
 *    (octet bas) et writeBitOutput() (octet haut) : une mise à jour peut être perdue ;
 *  - deux envois simultanés vers les 74HC595 mélangent leurs horloges : le registre
 *    matériel contient alors un état faux, alors que outputShiftedValue le croit
 *    à jour. Le relais reste dans le mauvais état jusqu'au prochain changement ;
 *  - deux lectures simultanées du 74HC165 renvoient des entrées fausses.
 * Une seule section critique (spinlock, non imbriquée, quelques dizaines de µs)
 * protège donc ces variables et les séquences d'horloge. Aucune des fonctions
 * ci-dessous n'appelle une autre fonction verrouillée.
 * Avec IO_DEBUG (Serial pendant la séquence) le verrou est désactivé.
 */
#ifdef IO_DEBUG
#define IO_LOCK()
#define IO_UNLOCK()
#else
static portMUX_TYPE ioMux = portMUX_INITIALIZER_UNLOCKED;
#define IO_LOCK()   portENTER_CRITICAL_SAFE(&ioMux)
#define IO_UNLOCK() portEXIT_CRITICAL_SAFE(&ioMux)
#endif

/**
 * @brief Lit les 8 entrées opto-isolée sur
 * la carte ES32A8. 
 * Contact fermé = 1 dans le champ de 8 bits
 * @return unsigned  
 */
unsigned readByteInput() {
  unsigned data = 0;
  unsigned result;
  IO_LOCK();
  digitalWrite(LOAD_165, LOW);
  digitalWrite(LOAD_165, HIGH);
  for (int i = 0; i < 8; i++) {
    data = (data << 1) | (digitalRead(DATA_165));
    digitalWrite(CLK_165, HIGH);
    digitalWrite(CLK_165, LOW);
  }
  fieldBitIO = fieldBitIO & 0xFFFF00;
  // Contact fermé = 0 sur la sortie de l'optocoupleur
  fieldBitIO = fieldBitIO | (~data & 0xff);
  result = fieldBitIO;
  IO_UNLOCK();
  return result;
}

/**
 * @brief Ecrit un champ de 8 bits
 * sur les sorties commandant les relais
 * Les sorties relais sont sur les les bits
 * 16..23 (trois registres à décalage en série)
 * @param value valeur sur 8 bits à ecrire
 */
void put74HC595(unsigned value) {
  unsigned mask = 0x800000;
  for (int i = 0; i < 24; i++) {
    bool bit = value & mask;
    mask >>= 1;
    digitalWrite(DATA_955, bit ? 1 : 0);
#ifdef IO_DEBUG    
    if (i % 8 == 0)
      Serial.print(' ');
    Serial.print(bit ? 1 : 0);
#endif    
    digitalWrite(CLOCK_955, 1);
    digitalWrite(CLOCK_955, 0);
  }
  digitalWrite(LATCH_955, 1);
  digitalWrite(LATCH_955, 0);
#ifdef IO_DEBUG 
  Serial.println();
#endif  
}

/**
 * @brief Reset des registres à décalage
 */
void clear74HC595() {
  IO_LOCK();
  for (int i = 0; i < 24; i++) {
    digitalWrite(DATA_955, 0);
    digitalWrite(CLOCK_955, 1);
    digitalWrite(CLOCK_955, 0);
  }
  digitalWrite(LATCH_955, 1);
  digitalWrite(LATCH_955, 0);
  IO_UNLOCK();
}

/**
 * @brief Ecrit un bit sur une sortie
 * commandant les relais
 * Le masque isole le bit 
 * Exemple 
 * 0x010000 = bit 0 (relais 1)
 * 0x800000 = bit 7 (relais 8)
 * @param mask  spécifie le bit 
 * @param value 0 ou 1
 */
void writeBitOutput(unsigned mask, int value) {
  unsigned outputShiftedValue_1;
  IO_LOCK();
  if (value != 0)
    fieldBitIO = fieldBitIO | mask;
  else
    fieldBitIO = fieldBitIO & ~mask;
  // Isoler les 8 bits de poids forts
  // Les 8 bits de poids faible contient l'état des entrées
  outputShiftedValue_1 = fieldBitIO & 0x0FF0000;
  if (outputShiftedValue_1 != outputShiftedValue) {
    outputShiftedValue = outputShiftedValue_1;
    put74HC595(outputShiftedValue);
  }
  IO_UNLOCK();
}
/**
 * @brief Lit un bit d'entrée spécifiée 
 * par son masque. Exemple :
 * Bit 0 masque 0x01
 * Bit 7 masque 0x80
 * @param mask 
 * @return boolean valeur du bit
 */
boolean readBitsInput(unsigned mask) {
  return (mask <= 0x80) ? readByteInput() & mask : fieldBitIO & mask;
}
#endif