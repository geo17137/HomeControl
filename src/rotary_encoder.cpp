#include "rotary_encoder.h"

/*
  Gestion de codeur rotatif et de son bouton poussoir
*/
void rotary_loop() {
  // dont print anything unless value changed
  if (rotaryEncoder.encoderChanged()) {
    on_rotary(rotaryEncoder.readEncoder());
  }
}

void IRAM_ATTR readEncoderISR() {
  rotaryEncoder.readEncoder_ISR();
}

unsigned long pressStartTime;

// Le bouton est géré par scrutation
//ICACHE_RAM_ATTR void checkTicks() {
  //button.tick(); // just call tick() to check the state.
//}

// this function will be called when the button was pressed 1 time only.
// Appelée par button.tick() depuis loop (pas d'ISR) : la fonction affectée à onSingleClick
// peut donc afficher sur le LCD, commander les relais et écrire en flash.
void singleClick() {
  // Serial.println("singleClick() detected.");
  resetDlyDefaultDisplay();
  onSingleClick();
} 

// this function will be called when the button was pressed 2 times in a short timeframe.
// Même contexte que singleClick (loop).
void doubleClick() {
  // Serial.println("doubleClick() detected.");
  resetDlyDefaultDisplay();
  onDoubleClick();
} // doubleClick

// this function will be called when the button was pressed multiple times in a short timeframe.
// void multiClick() {
//   Serial.print("multiClick(");
//   Serial.print(button.getNumberClicks());
//   Serial.println(") detected.");
// } // multiClick

// this function will be called when the button was held down for 1 second or more.
// void pressStart() {
//   pressStartTime = millis() - 1000; // as set in setPressTicks()
// } // pressStart()

// this function will be called when the button was released after a long hold.
// void pressStop() {
//   Serial.print("pressStop(");
//   Serial.print(millis() - pressStartTime);
//   Serial.println(") detected.");
// } // pressStop()


void initRotary() {
  rotaryEncoder.begin();
  rotaryEncoder.setup(readEncoderISR);
  // Initialisation du bouton de l'encodeur rotatif
  // C'est OneButton qui gère ce bouton
  // OneButton button(ROTARY_ENCODER_BUTTON_PIN, true);
  // Le bouton est géré par scrutation
  //attachInterrupt(digitalPinToInterrupt(ROTARY_ENCODER_BUTTON_PIN), checkTicks, CHANGE);
  button.attachClick(singleClick);
  button.attachDoubleClick(doubleClick);
  // button.attachMultiClick(multiClick);
  // button.setPressTicks(1000); // that is the time when LongPressStart is called
  // button.attachLongPressStart(pressStart);
  // button.attachLongPressStop(pressStop);
}

/**
 * @brief Sets the boundaries for the rotary encoder values.
 * 
 * This function configures the minimum and maximum values for the rotary encoder.
 * The values will wrap around if the encoder is rotated beyond these boundaries.
 * 
 * @param min The minimum value for the encoder.
 * @param max The maximum value for the encoder.
 */
void setBoundaries(int min,int max) {
  rotaryEncoder.setBoundaries(min,max,true);
}
/**
 * @brief Sets the current value of the rotary encoder.
 * 
 * This function allows you to set the current position of the rotary encoder to a specific value.
 * It is useful for initializing the encoder to a known state or resetting it during operation.
 * 
 * @param val The value to set the encoder to.
 */
void setEncoder(int val) {
  rotaryEncoder.setEncoderValue(val);
}
