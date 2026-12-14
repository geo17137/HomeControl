/**
 * @file loop_prog.cpp
 * @brief Implementation of the main loop program for the ESP32 Home Control Display.
 *
 * Revue de code :
 * - Menu "Daylight timeOffset" : rotary prenait la valeur 2 (msgOnOff[2], hors tableau) en hiver ;
 *   indice ramené à 0/1, et valeurs de fichier hors plage ramenées à 0/1 dans prepareOnOff.
 * - Réglage des durées : unité connue avant le premier affichage, double clic immédiat = validation
 *   (et non plus sortie), valeur du fichier ramenée dans les butées, double clic traité hors
 *   contexte du bouton, plus d'écriture flash en quittant sans changement.
 * - Arrosage agrumes local : durée du monostable relue, arrêt par offVanneEst() (arrête monoDebit).
 * - Heure d'été/hiver : ni écriture ni redémarrage si la valeur ne change pas.
 * - Menus à tables (menuTask), modèles logSet / schedSet, variables internes sorties de l'en-tête.
 *   Les six menus à switch sont devenus des tables, avec un static_assert qui vérifie leur taille / messages.
 *   Les 10 fonctions de programmation et les 2 de log sont devenues deux modèles (templates).
 * - Plus d'interruption sur le bouton (rotary_encoder.cpp) : les clics sont traités dans loop, par button.tick().
 * - Les variables statiques de l'en-tête (une copie par fichier) sont passées dans le .cpp, et les macros sont parenthésées.
 
 * Description:
 * This file contains the implementation of the main loop program for the ESP32 Home Control Display.
 * It includes functions for handling the local human-machine interface (HMI) using a 20x4 LCD display
 * with an I2C interface and a rotary encoder with a vertical axis that has an on/off contact for single
 * and double click commands. The clicks are detected by polling: loop() calls button.tick() every
 * INTERVAL_ROTATARY_SCHEDULE ms (there is no interrupt on the button any more, see rotary_encoder.cpp).
 * 
 * The LCD interface and rotary button allow performing all actions that can be done from a smartphone,
 * except for scheduling tasks.
 * 
 * General Remarks:
 * - Each rotation of the rotary button calls the function pointed to by the onRotary function pointer.
 * - Each press on the axis of the button calls the functions pointed to by onSingleClick and onDoubleClick
 *   function pointers.
 * - Functions called by the onRotary function pointer are outside the ISR context.
 * - Functions called by the onSingleClick and onDoubleClick function pointers are called by button.tick(),
 *   i.e. from loop() (task context, not ISR).
 * 
 * Displaying Operations and States on the LCD:
 * - Displaying on the LCD screen must be done outside the ISR context due to the I2C protocol used for
 *   communication with the screen interface.
 * - The click callbacks used to run in an ISR, which prohibited using the LCD in them; this was circumvented
 *   by a context switch (see below). The mechanism is kept: the action now runs at the next hook call, right
 *   after button.tick() in the same loop() pass.
 * 
 * Choosing Operations to Execute Displayed on the LCD:
 * - Operations are chosen by a rotary encoder.
 * - Each rotation (change in encoder value) calls the on_rotary function with the encoded value within
 *   the range set by setBoundaries(min, max).
 * - This value is stored in a global variable rotary, and the display is updated via a function called
 *   by the onRotary function pointer initialized to the function to execute.
 * - The execution context is outside the ISR (part of the loop).
 * 
 * Triggering Operations to Execute:
 * - Operations are triggered by pressing the rotary button.
 * - Two types of presses are considered: single click and double click.
 * - Depending on the type of press, the functions pointed to by onSingleClick or onDoubleClick are called.
 * - These functions are called by button.tick() from loop(). They must stay short and only prepare the work:
 *   the action itself (LCD, relays, flash) is run by the hooks of loop(), as follows:
 *   - The called functions initialize function pointers to the task to execute, then set up a hook called
 *     in the loop.
 *   - This hook calls the desired function(s) via the function pointers initialized by the click callback.
 * 
 * Example:
 * - The function pointer onDoubleClick receives the function to call on a double click as a parameter.
 * - onDoubleClick = loopTicParam; // loopTicParam() will be called on doubleClick
 * 
 * - Declaration of the function pointer used by loopTicParam:
 *   void (*funcToCall)();
 * 
 * - Called by onDoubleClick:
 *   void loopTicParam() {
 *     resetDlyDefaultDisplay();
 *     loopTic(funcToCall);
 *   }
 * 
 * - loopTic only stores the function pointer in the hook: onLoopTic = function
 * - A second hook exists (onLoopTic2, loopTicParam2, funcToCall2) so that a single click and a
 *   double click can each run their own function (see encoderOutputTask2 and encoderSetTime).
 * - Hook discipline: a function run by onLoopTic must reset onLoopTic itself (usually through
 *   buttonFuncParam -> encoderXxx which starts with onLoopTic = nullFunc); onLoopTic2 is only
 *   cleared by _ioDisplay, so the function bound to a hook-2 click must end with _ioDisplay.
 * 
 * Example:
 * - funcToCall = myFunc;
 * - onDoubleClick = loopTicParam;
 * - doubleClick on the rotary button
 * - loopTicParam() -> loopTic(func) => sets up the hook
 * - In the loop:
 *   void loop {
 *     ...
 *     onLoopTic(); // calls myFunc
 *     ...
 *   }
 * 
 * - Once used, the hook is nullified by pointing onLoopTic to an empty function:
 *   onLoopTic = nullFunc;
 * 
 *   void nullFunc() {
 *   }
 * 
 * Note:
 * - To execute various functions (with parameter passing) on the same onRotary function call,
 *   the same mechanism is used without requiring a hook in the loop [onRotary is outside ISR].
 * - It is sufficient to point onRotary to different functions as needed.
 * 
 * Functions:
 * - nullFunc: Used to nullify hooks in the loop.
 * - readPortIo_O: Concatenates output ports into a string for display on the first line of the LCD.
 * - readPortIo_I: Reads the status of three GPIO inputs and formats them into a string.
 * - resetDlyDefaultDisplay: Resets the default display delay.
 * - loopTicParam: Resets the default display delay and stores funcToCall in hook 1 (onLoopTic).
 * - loopTicParam2: Same for hook 2 (onLoopTic2, funcToCall2).
 * - commun2_1: Common function called by buttonFuncLevel2_1_X functions.
 * - _startWatering, _stopWatering, _startIrrigation, _stopIrrigation, _startPowerCooking, _stopPowerCooking,
 *   _startVMC, _stopVMC, _startWateringLemon, _stopWateringLemon, _startPowerPac, _stopPowerPac: Functions
 *   called by buttonFuncLevel2_1_X functions.
 * - _ioDisplay: Returns to the default display.
 * - reboot: Reboots the ESP32.
 * - _reboot: Sets onLoopTic to reboot.
 * - _summerTimeOn, _summerTimeOff: Functions called by buttonFuncLevel2_3_X functions.
 * - logSet<VAL>: Template called by buttonFuncLevel2_4_X (log on / off).
 * - updateScheduledGlobalParam: Updates scheduled global parameters.
 * - schedSet<DEVICE, VAL>: Template called by buttonFuncLevel2_5_X (enable / disable the schedule of a device).
 * - apply: Common function called by buttonFuncLevel2_2_X functions.
 * - setParamWatering, setParamTankFilling, setParamLemonWaterring, setParamSuppressorFilling: Functions
 *   called by buttonFuncLevel2_2_X functions.
 * - encoderSetTime: Sets up the encoder to handle time setting with single and double click actions.
 * - encoderOutputTask2: Handles the encoder output task with specified functions for on and off states.
 * - menuTask: Generic scrolling menu entry (tables outputFuncs, scheduledFuncs, logFuncs, summerFuncs, timerFuncs, level0Funcs).
 * - encoderOutputTask: Task to handle encoder output and update display accordingly.
 * - encoderScheduledActionTask: Handles the encoder scheduled action task.
 * - encoderLogSettingsTask: Handles the encoder log settings task.
 * - encoderTimeSummerTask: Task function to handle the encoder time summer logic.
 * - encoderTimerTask: Task function to handle the encoder timer logic.
 * - encoderLevel0Task: Handles the encoder level 0 task.
 * - on_rotary: Updates the encoded value and calls the function pointed to by onRotary.
 * - loopTic: Prepares the context switch by setting up a function pointer used in the loop.
 * - loopTic2: Prepares the context switch by setting up a function pointer used in the loop.
 * - buttonFuncLevel0: Entry point called by displayPrint1 on rotary button press.
 * - communFuncLevel1: Executes a function within specified boundaries and sets up rotary encoder handling.
 * - buttonFuncLevel1_1, buttonFuncLevel1_2, buttonFuncLevel1_3, buttonFuncLevel1_4, buttonFuncLevel1_5:
 *   Functions called by the main menu.
 * - buttonFuncParam: Allows passing two parameters to a function pointer.
 * - prepareOnOff: Prepares the on/off functions and initializes the encoder.
 * - buttonFuncLevel2_1_0, buttonFuncLevel2_1_1, buttonFuncLevel2_1_2, buttonFuncLevel2_1_3, buttonFuncLevel2_1_4,
 *   buttonFuncLevel2_1_5: Functions called by the second level menu for on/off commands.
 * - prepareTimerSet: Prepares the timer settings and initializes the encoder.
 * - buttonFuncLevel2_2_0, buttonFuncLevel2_2_1, buttonFuncLevel2_2_2, buttonFuncLevel2_2_3: Functions called by
 *   the second level menu for timer settings.
 * - buttonFuncLevel2_3_0: Function called by the second level menu for summer/winter time settings.
 * - buttonFuncLevel2_4_0: Function called by the second level menu for log settings.
 * - buttonFuncLevel2_5_0, buttonFuncLevel2_5_1, buttonFuncLevel2_5_2, buttonFuncLevel2_5_3, buttonFuncLevel2_5_4:
 *   Functions called by the second level menu for scheduled actions.
 */
#include "loop_prog.h"
#include "io.h"

// Valeur de l'encodeur rotatif : indice dans le menu courant ou valeur à régler
static int rotary;
// Message de confirmation affiché en ligne 3 ("" ou MSG_OK)
static const char* msgOk = "";
// Unité affichée par le réglage des durées
static const char* unit = "";

// Invites affichées par les menus
static const char* const Push_to_validate = "Push to validate";
static const char* const Dbl_Push_to_validate = "Dbl Push to validate";
static const char* const Push_to_Quit = "Push to Quit";
static const char* const Select_function = "Select function";

typedef void (*Func)();
#define NB_ELEM(t) (sizeof(t) / sizeof((t)[0]))

/*
  L'IHM locale est réalisée à l'aide d'un afficheur LCD 20x4
  https://fr.aliexpress.com/w/wholesale-20x4-lcd-arduino.html
  équipé d'un interface I2C et d'un encodeur rotatif dont l'axe
  vertical est possède un contact on/off permettant des commandes
  de type single clic ou double clic. 
  La détection des clics est faite par scrutation : loop() appelle button.tick() toutes les
  INTERVAL_ROTATARY_SCHEDULE ms (plus d'interruption sur le bouton, voir rotary_encoder.cpp)

  L'interface lcd et le bouton rotary permettent de réaliser toutes les actions faites depuis
  un smartphone exepté la programmation des tâches horaires.

  Remarques générales :
  A chaque rotation du bouton rotary la fonction affectée au pointeur de fonction onRotary est appelé.
  A chaque appuy sur l'axe du bouton, les fonctions affectées pointeurs de fonctions onSingleClick et 
  onDoubleClic sont appelées
  - les fonctions appelées par le pointeur de fonction onRotary sont hors contexte ISR
  - les fonctions appelées par les pointeurs de fonction onSingleClick et onDoubleClic sont appelées par
    button.tick(), donc depuis loop (plus de contexte ISR)

  Affichage des opérations et des états sur lcd display
  -----------------------------------------------------
  L'affichage sur l'écran LCD doit se faire dans un contexte d'execution hors ISR
  du fait de la communication avec l'interface de l'écran utilisant le protocole I2C.
  Les échanges avec ce protoloce sont sous interruptions.
  Les fonctions de clic s'exécutaient dans une ISR, ce qui interdisait d'y utiliser l'afficheur LCD ;
  ce problème était contourné par un changement de contexte (voir plus loin). Le mécanisme est conservé :
  l'action s'exécute à l'appel suivant du crochet, juste après button.tick() dans le même passage de loop.

  Choix des opérations à exécuter affichées sur l'écran LCD
  ---------------------------------------------------------
  Les opérations sont choisies par un encodeur rotatif.
  A chaque rotation (changement de valeur de l'encodeur), la fonction on_rotary est appelé
  avec pour paramètre la valeur encodée située dans la gamme setBoundaries(min, max).
  Cette valeur est mémorisée dans une variable globale rotary,
  puis l'affichage est mis à jour via une fonction appelée par le pointeur de fonction onRotary
  initialisé sur la fonction à exécuter. 
  Le contexte d'exécution est hors ISR (il fait parti de loop).

  Déclenchement des opérations à exécuter
  ---------------------------------------
  Les opérations sont déclenchées par appuy sur le bouton de l'encodeur.
  Deux type d'appuy sont pris en compte : single clic et double clic.
  Suivant le type d'appuy, les fonctions pointées par onSingleClick ou onDoubleClick sont appelées.
  Ces fonctions sont appelées par button.tick() depuis loop. Elles doivent rester brèves et préparer le travail :
  l'action elle-même (LCD, relais, flash) est exécutée par les crochets de loop, de la façon suivante :
  Les fonctions appelées initialisent des pointeurs de fonction sur la tâche à exécuter, puis mettent en place
  un crochet appelé dans la boucle loop. 
  Ce crochet appele la (les) fonction(s) souhaitées via les pointeurs de fonctions initialisés par le callback du clic.
  
  // Dans loop
      onLoopTic();  // le crochet 

  Déclaration de onLoopTic
  onLoopTic est un pointeur de fonction initialisé sur la fonction à exécuter

  void (*onLoopTic)();

  Exemple : le pointeur de fonction onDoubleClick reçoit en paramètre la fonction à appeler
  lors du double clic (voir ci dessous le mécanisme permettant de passer un paramètre à un pointeur de fonction).
  onDoubleClick = loopTicParam; // loopTicParam() sera appelé sur le doubleClick

  // Déclaration du pointeur de fonction utilisé par loopTicParam
  void (*funcToCall)();

  //Appelé par onDoubleClick
  void loopTicParam() {
    // Déclaration d'un pointeur de fonction
    void (*myFunctionPtr)(void (*function)());
    myFunctionPtr = &loopTic;
    (*myFunctionPtr)(funcToCall);
  }

  Cette fonction déclare un pointeur de fonction *myFunctionPtr
    void (*myFunctionPtr)(void (*function)());
  recevant en paramètre un pointeur de fonction *function
    void (*function)();

  puis myFunctionPtr est initialisé avec l'adresse de loopTic
  Nota : loopTic doit être une fonction recevant comme paramêtre 
  un pointeur de fonction :

  void loopTic(void (*function)())

  Conformément à la déclaration void (*myFunctionPtr)(void (*function)());
  lopTic est ensuite appelé par (*myFunctionPtr)(funcToCall) avec comme
  paramètre l'adresse d'une fonction funcToCall (voir plus haut).
  loopTic affecte cette valeur au crochet : onLoopTic = function

  void loopTic(void (*function)()) {
     onLoopTic = function;
  }

  // Puis dans loop le crochet onLoopTic() appele funcToCall

  Exemple :
  funcToCall = myFunc;
  onDoubleClick = loopTicParam;
  // doubleClick sur le bouton rotaty
  // loopTicParam() -> loopTic(func) => met en place le crochet
  // Dans loop
   void loop {
     ...
     onLoopTic(); // appel de myFunc
     ...
   }

  Une fois utilisé, le crochet est annihilé
   en faisant pointer onLoopTic
  sur une fonction vide :
    onLoopTic = nullFunc

    void nullFunc() {
    }

  Nota :
  Pour exécuter des fonctions diverses (avec passage de paramètre) sur le même appel de fonction onRotary,
  on utilise le même mécanisme sans necessiter de crochet dans loop [onRotary est hors isr].
  Il suffit de faire pointer onRotary sur différentes fonctions suivant les besoins.

*/

// Utilisé pour annihiler les crochets dans loop()
void nullFunc() {
}

// Affiché par défaut de la première ligne
// Etat des relais L1..K8
// Note K6, K6, K8 sont associés a K5 (alimentation primaire transfo)
// Exemple S6 = K6 & K5

// Appelé dans dans loop via display()
// Concatène les ports de sortie ds une chaine
// Valeur affichée sur la première ligne lcd
char* readPortIo_O() {
  static char str[25];
  if (!vmcFast)
    strcpy(str, n1gpioRead(O_VMC));
  else
    strcpy(str, " 2");  // mode fast
  strcat(str, ngpioRead(O_PAC));
  strcat(str, ngpioRead(O_FOUR));
  strcat(str, ngpioRead(O_POMPE));
  strcat(str, gpioSRead(O_EV_ARROSAGE));
  strcat(str, gpioSRead(O_EV_IRRIGATION));
  strcat(str, gpioSRead(O_EV_EST));
  return str;
}

/**
 * @brief Utilisé pour détecter les changements d'état sur les ports de sortie
 *        afin de déclencher l'affichage. Plus utilisé. 
 *        Le changement d'état est maintenant signalé par la variable globale ioChange mise à true
 *        dans les fonctions on(port) et off(port).
 * @return unsigned 
 */
/*
unsigned testPortIO_O() {
  return 
  (vmcFast) ? 2 :  ugpioRead(O_VMC) + 
  (ugpioRead(O_PAC) << 1) + 
  (ugpioRead(O_FOUR) << 2) + 
  (ugpioRead(O_POMPE) << 3) +
  (ugpioRead(O_EV_ARROSAGE) << 4) +
  (ugpioRead(O_EV_IRRIGATION) << 5) +
  (ugpioRead(O_EV_EST) << 6);
}
*/

/**
 * @brief Reads the status of three GPIO inputs and formats them into a string.
 *
 * This function reads the status of three GPIO inputs (I_ARROSAGE, I_IRRIGATION, I_SURPRESSEUR)
 * and formats their values into a single string. The formatted string contains the values
 * of the three inputs in the format "E1:<value> E2:<value> E3:<value>".
 * Appelé dans dans loop via display()
 *  Nota l'entrée E4 de l'interface opto est utilisée
 * pour autoriser l'affichage (non affichée)
 * @return A pointer to a static character array containing the formatted string.
 */
char* readPortIo_I() {
  static char str[31];
  sprintf(str, "E1:%s E2:%s E3:%s", n0gpioRead(I_ARROSAGE), n0gpioRead(I_IRRIGATION), n0gpioRead(I_SURPRESSEUR));
  return str;
}

/**
 * @brief Reads the state of three GPIO pins and combines their values into a single unsigned integer.
 *
 * This function reads the state of three specific GPIO pins (I_ARROSAGE, I_IRRIGATION, and I_SURPRESSEUR)
 * and combines their values into a single unsigned integer. Each pin's state is represented by a single bit
 * in the returned integer:
 * - Bit 0: State of I_ARROSAGE
 * - Bit 1: State of I_IRRIGATION
 * - Bit 2: State of I_SURPRESSEUR
 * Plus utilisé. Le changement d'état est maintenant signalé par la variable globale ioChange mise à true
 * @return An unsigned integer representing the combined state of the three GPIO pins.
 */
/*
unsigned testPortIO_I() {
  return ugpioRead(I_ARROSAGE) + (ugpioRead(I_IRRIGATION) << 1) + (ugpioRead(I_SURPRESSEUR) << 2);
}
*/

/**
 * @brief Relance la temporisation de retour à l'affichage par défaut (delay DLY_DEFAULT_SCREEN) (appelé à chaque clic,
 *        donc depuis la tâche loop : le bouton n'est plus lu par interruption).
 */
inline void resetDlyDefaultDisplay() {
  t_stop(tache_t_defaultDisplay);
  t_start(tache_t_defaultDisplay);
}

/**
 * @brief Appelé par onSingleClick / onDoubleClick.
 *        Mémorise funcToCall dans le crochet 1 de loop() (onLoopTic) : elle sera
 *        exécutée hors du contexte du bouton.
 */
void loopTicParam() {
  resetDlyDefaultDisplay();
  loopTic(funcToCall);
}

/**
 * @brief Idem avec le crochet 2 (onLoopTic2) et funcToCall2.
 *        Permet d'associer une fonction au clic simple et une autre au double clic
 *        (voir encoderOutputTask2).
 */
void loopTicParam2() {
  resetDlyDefaultDisplay();
  loopTic2(funcToCall2);
}

//-------------------------------------------
// Fonctions appelées par un double click
// Ces fonctions sont mises hors ISR par un 
// crochet dans loop
//-------------------------------------------

//-------------------------------------------
// Fonctions appelées par buttonFuncLevel2_1_X
//-------------------------------------------
void commun2_1() {
  display = nullFunc;
  msgOk = MSG_OK;
  onLoopTic = buttonFuncParam;
}

void _startWatering() {
  commun2_1();
  startWatering(TIMEOUT);
}

void _stopWatering() {
  commun2_1();
  stopWatering();
}

void _startIrrigation() {
  // Serial.println("Start irrigation");
  commun2_1();
  startTankFilling();
}

void _stopIrrigation() {
  commun2_1();
  stopTankFilling();
}

void _startPowerCooking() {
  commun2_1();
  on(O_FOUR);
}

void _stopPowerCooking() {
  commun2_1();
  off(O_FOUR);
}

void _startVMC() {
  commun2_1();
  setVmc(CMD_VMC_SLOW);
}

void _stopVMC() {
  commun2_1();
  setVmc(CMD_VMC_OFF);
}

// Même séquence que la commande MQTT TOPIC_CMD_VANNE_EST (main.cpp) :
// la durée du monostable est relue dans dlyParam, sinon une durée modifiée dans le menu
// local n'était prise en compte qu'après un redémarrage ou une commande MQTT.
void _startWateringLemon() {
  commun2_1();
  setDelay(tache_t_cmdEvEst, secToTicks(cDlyParam->get(EAST_VALVE_ON_TIME)));
  t_start(tache_t_cmdEvEst);
  onVanneEst();
}

// offVanneEst() coupe les relais et arrête aussi l'astable monoDebit (réglage du débit)
// que le seul off() laissait tourner ; c'est ce que fait la commande MQTT d'arrêt.
void _stopWateringLemon() {
  commun2_1();
  t_stop(tache_t_cmdEvEst);
  offVanneEst();
}

void _startPowerPac() {
  commun2_1();
  startPac();
}

void _stopPowerPac() {
  commun2_1();
  stopPac();
}

//----------------------------------------------------------------------
// Retour à l'affichage par défaut avec temporisation coupure éclairage LCD
//----------------------------------------------------------------------
void _ioDisplay() {
  onLoopTic = nullFunc;
  onLoopTic2 = nullFunc;
  onRotary = nullFunc;
  ioDisplay();
  display = ioDisplay;
  t_start(tache_t_backLight2);
}

void reboot() {
  ESP.restart();
}

// Sur les ESP32E le reboot doit être appelé hors ISR !!!
void _reboot() {
  onLoopTic = reboot;
}

// Fonctions appelées par buttonFuncLevel2_3_X
// Le décalage horaire n'est lu qu'au démarrage (création de rtc dans setup) : on enregistre
// puis on redémarre, sauf si la valeur ne change pas (ni écriture flash, ni redémarrage).
static void setSummerTime(int offset) {
  if (cDlyParam->get(SUMMER_TIME) != offset) {
    cDlyParam->set(SUMMER_TIME, offset);
    apply();
    ESP.restart();
    return;
  }
  msgOk = MSG_OK;
  onLoopTic = buttonFuncParam;
}

void _summerTimeOn() {
  setSummerTime(SUMMER_TIME_OFFSET);
}

void _summerTimeOff() {
  setSummerTime(WINTER_TIME_OFFSET);
}

// Fonctions appelées par buttonFuncLevel2_4_X
// apply() enregistre le paramètre et prépare l'affichage de confirmation
template <int VAL> static void logSet() {
  cDlyParam->set(LOG_STATUS, VAL);
  apply();
}

//---------------------------------------------
// Fonctions appelées par buttonFuncLevel2_5_x
//---------------------------------------------
void updateScheduledGlobalParam() {
  // onLoopTic = nullFunc;
  display = nullFunc;
  fileGlobalScheduledParam->writeFile(cGlobalScheduledParam->getStr(), "w");
  msgOk = MSG_OK;
  onLoopTic = buttonFuncParam;
}

// Active (1) ou désactive (0) la programmation horaire d'un dispositif
template <int DEVICE, int VAL> static void schedSet() {
  cGlobalScheduledParam->set(DEVICE, VAL);
  updateScheduledGlobalParam();
}

//----------------------------------------------------------------------
// Commun aux fonctions appelées par buttonFuncLevel2_2_X
//----------------------------------------------------------------------
void apply() {
  fileDlyParam->writeFile(cDlyParam->getStr(), "w");
  msgOk = MSG_OK;
  onLoopTic = buttonFuncParam;
}

//----------------------------------------------------------------------
// Fonctions applées par buttonFuncLevel2_2_X
//----------------------------------------------------------------------
void setParamWatering() {
  cDlyParam->set(TIME_WATERING, rotary * 60);
  // Serial.println(cDlyParam->getStr());
  apply();
}

void setParamTankFilling() {
  cDlyParam->set(TIME_TANK_FILLING, rotary);
  apply();
}

void setParamLemonWaterring() {
  cDlyParam->set(EAST_VALVE_ON_TIME, rotary * 60);
  apply();
}

void setParamSuppressorFilling() {
  cDlyParam->set(TIME_SUPRESSOR, rotary);
  apply();
}

//--------------------------------------------------------

/**
 * @brief Sets up the encoder to handle time setting with single and double click actions.
 * 
 * This function configures the encoder to display the maximum time and sets up the actions
 * to be performed on single and double clicks. It updates the LCD display with relevant
 * messages and sets the callback functions for single and double click events.
 * 
 * @param funcToCallOnSingleClick Function to be called when a single click is detected.
 * @param funcToCallOnDoubleClick Function to be called when a double click is detected.
 */
void encoderSetTime(void (*funcToCallOnSingleClick)(), void (*funcToCallOnDoubleClick)()) {
  onLoopTic = nullFunc;
  char buffer[21];
  snprintf(buffer, sizeof(buffer), "Max time = %d %s", rotary, unit);
  lcdPrintString(Dbl_Push_to_validate, 0, 0, true);
  lcdPrintString(Push_to_Quit, 1, 0, true);
  lcdPrintString(buffer, 2, 0, true);
  lcdPrintString(msgOk, 3, 2, true);
  msgOk = "";
  // Comme encoderOutputTask2 : chaque clic passe par un crochet de loop(). Le double clic
  // enregistre en flash : il ne doit pas s'exécuter dans le contexte du bouton.
  onSingleClick = loopTicParam2;
  funcToCall2 = funcToCallOnSingleClick;
  onDoubleClick = loopTicParam;
  funcToCall = funcToCallOnDoubleClick;
}

/**
 * @brief Handles the encoder output task with specified functions for on and off states.
 *
 * This function sets up the display messages and assigns the appropriate functions
 * to be called based on the rotary encoder's state. It updates the display with
 * instructions and sets the function pointers for single and double click actions.
 *
 * @param funcOn Function to be called when the rotary encoder is in the "on" state.
 * @param funcOff Function to be called when the rotary encoder is in the "off" state.
 */
void encoderOutputTask2(void (*funcOn)(), void (*funcOff)()) {
  onLoopTic = nullFunc;
  lcdPrintString(Dbl_Push_to_validate, 0, 0, true);
  lcdPrintString(Push_to_Quit, 1, 0, true);
  lcdPrintString(msgOnOff[rotary], 2, 0, true);
  lcdPrintString(msgOk, 3, 2, true);
  msgOk = "";
  onSingleClick = loopTicParam2;
  funcToCall2 = _ioDisplay;
  onDoubleClick = loopTicParam;
  switch (rotary) {
  case 0:
    funcToCall = funcOn;
    break;
  case 1:
    funcToCall = funcOff;
    break;
  }
}

/**
 * @brief Entrée générique d'un menu à défilement : affiche l'entrée courante (ligne 2)
 *        et prépare l'action du clic simple.
 * @param msgs  textes du menu
 * @param funcs fonction à appeler (hors ISR, via loopTicParam) pour chaque entrée
 * @param n     nombre d'entrées (tables msgs et funcs de même taille)
 */
static void menuTask(const char* const* msgs, const Func* funcs, size_t n) {
  onLoopTic = nullFunc;
  if (rotary < 0 || (size_t)rotary >= n)
    return;                        // hors menu : ni affichage, ni action
  lcdPrintString(msgs[rotary], 2, 0, true);
  onSingleClick = loopTicParam;
  funcToCall = funcs[rotary];
}

// Menu "Force output"
static const Func outputFuncs[] = {
  buttonFuncLevel2_1_0, buttonFuncLevel2_1_1, buttonFuncLevel2_1_2,
  buttonFuncLevel2_1_3, buttonFuncLevel2_1_4, buttonFuncLevel2_1_5,
  _ioDisplay                       // -Quit
};
static_assert(NB_ELEM(outputFuncs) == NB_ELEM(msgSetOutput), "outputFuncs / msgSetOutput");
void encoderOutputTask() { menuTask(msgSetOutput, outputFuncs, NB_ELEM(outputFuncs)); }

// Menu "Set scheduled act."
static const Func scheduledFuncs[] = {
  buttonFuncLevel2_5_0, buttonFuncLevel2_5_1, buttonFuncLevel2_5_2,
  buttonFuncLevel2_5_3, buttonFuncLevel2_5_4
};
static_assert(NB_ELEM(scheduledFuncs) == NB_ELEM(msgScheduledAction), "scheduledFuncs / msgScheduledAction");
void encoderScheduledActionTask() { menuTask(msgScheduledAction, scheduledFuncs, NB_ELEM(scheduledFuncs)); }

// Menu "Log setting"
static const Func logFuncs[] = { buttonFuncLevel2_4_0 };
static_assert(NB_ELEM(logFuncs) == NB_ELEM(msgLogSetting), "logFuncs / msgLogSetting");
void encoderLogSettingsTask() { menuTask(msgLogSetting, logFuncs, NB_ELEM(logFuncs)); }

// Menu "Daylight timeOffset"
static const Func summerFuncs[] = { buttonFuncLevel2_3_0 };
static_assert(NB_ELEM(summerFuncs) == NB_ELEM(msgSummerTm), "summerFuncs / msgSummerTm");
void encoderTimeSummerTask() { menuTask(msgSummerTm, summerFuncs, NB_ELEM(summerFuncs)); }

// Menu "Set timer param"
static const Func timerFuncs[] = {
  buttonFuncLevel2_2_0,            // durée d'arrosage max
  buttonFuncLevel2_2_1,            // remplissage réservoir
  buttonFuncLevel2_2_2,            // arrosage agrumes
  buttonFuncLevel2_2_3,            // sécurité surpresseur
  _ioDisplay                       // -Quit
};
static_assert(NB_ELEM(timerFuncs) == NB_ELEM(msgTimer), "timerFuncs / msgTimer");
void encoderTimerTask() { menuTask(msgTimer, timerFuncs, NB_ELEM(timerFuncs)); }

//--------------------------------------------------------
// Premier niveau de menu
//--------------------------------------------------------
static const Func level0Funcs[] = {
  buttonFuncLevel1_1,              // -Force output
  buttonFuncLevel1_2,              // -Set timer param
  buttonFuncLevel1_5,              // -Set scheduled act.
  buttonFuncLevel1_3,              // -Daylight timeOffset
  buttonFuncLevel1_4,              // -Log setting
  _reboot,                         // -Reboot
  _ioDisplay                       // -Quit
};
static_assert(NB_ELEM(level0Funcs) == NB_ELEM(msgRotary), "level0Funcs / msgRotary");
/**
 * @brief Handles the encoder level 0 task.
 * 
 * This function updates the LCD display without a timeout, blocks the rotation of the index,
 * and sets the appropriate function to call based on the current rotary value.
 * 
 * The function performs the following actions:
 * - Stops the backlight timeout task.
 * - Turns on the LCD display.
 * - Prints selection and validation messages on the LCD.
 * - Sets the single click action to loopTicParam.
 * - Based on the rotary value, sets the function to call:
 *   - 0: Force output (buttonFuncLevel1_1)
 *   - 1: Set timer parameters (buttonFuncLevel1_2)
 *   - 2: Set scheduled actions (buttonFuncLevel1_5)
 *   - 3: Daylight time offset (buttonFuncLevel1_3)
 *   - 4: Log settings (buttonFuncLevel1_4)
 *   - 5: Reboot (_reboot)
 *   - 6: Quit (_ioDisplay)
 */
void encoderLevel0Task() {
  // Affichage lcd sans timeout
  t_stop(tache_t_backLight2);
  // Bloquer la rotation de l'index
  lcd.displayOn();
  isLcdDisplayOn = false;
  lcdPrintString(Select_function, 0, 1, true);
  lcdPrintString(Push_to_validate, 1, 1, true);
  lcdPrintString(msgRotary[rotary], 2, 0, true);
  onSingleClick = loopTicParam;
  // En fonction de la valeur encodée
  if (rotary >= 0 && (size_t)rotary < NB_ELEM(level0Funcs))
    funcToCall = level0Funcs[rotary];
}

/*
 * Mise à jour de la valeur encodée
 * Appelé à chaque rotation de l'encodeur
 * Appelle la fonction pointée par onRotary
*/
void on_rotary(long value) {
  delay(20);
  rotary = (int)value;
  onRotary();
}

/*
 * Appelé par loopTicParam via un pointeur de fonction
 * Ne pas appeler directement
 * Appelé depuis un callback du bouton (button.tick() dans loop)
 * Prépare l'exécution différée : mise en place d'un pointeur de fonction
 * utilisé dans loop (loop appelle onLoopTic)
 */

void loopTic(void (*func)()) {
  // Serial.println("loopTic");
  onLoopTic = func;
}

void loopTic2(void (*func)()) {
  // Serial.println("loopTic");
  onLoopTic2 = func;
}

//------------------------------------------
// Point d'entrée
// Hors ISR appelé par displayPrint1 sur
// appuy du bouton rotary
//------------------------------------------
void buttonFuncLevel0() {
  onLoopTic = nullFunc;
  setBoundaries(0, (sizeof(msgRotary) / sizeof(msgRotary[0])) - 1);
  setEncoder(0);
  rotary = 0;
  lcd.clear();
  // Appel direct à l'init
  encoderLevel0Task();
  // Puis appel à chaque nouvelle rotation de l'encodeur
  onRotary = encoderLevel0Task;
}

// Détermine la plage de l'encodeur et
// la fonction func à executer
/**
 * @brief Executes a function within specified boundaries and sets up rotary encoder handling.
 *
 * This function sets up the environment by initializing the loop tick function to a null function,
 * setting the boundaries, resetting the encoder, and initializing the rotary variable. It then
 * executes the provided function and sets up the rotary encoder to call the provided function on
 * rotary events.
 *
 * @param h_boundarie The upper boundary value to be set.
 * @param func A pointer to the function to be executed and set for rotary events.
 */
void communFuncLevel1(int h_boundarie, void (*func)()) {
  onLoopTic = nullFunc;
  setBoundaries(0, h_boundarie);
  setEncoder(0);
  rotary = 0;
  func();
  onRotary = func;
}

//--------------------------------------------------------
//   Menu principal
//   Fonctions communes aux buttonFuncLevel1_X
//   Prépare l'appel au paramètrage (hors ISR)
//--------------------------------------------------------
// Forçage des sorties
void buttonFuncLevel1_1() {
  communFuncLevel1((sizeof(msgSetOutput) / sizeof(msgSetOutput[0])) - 1, encoderOutputTask);
}

// Paramètrage des timer (mémorisés dans le fichier dlyparam.txt)
void buttonFuncLevel1_2() {
  communFuncLevel1((sizeof(msgTimer) / sizeof(msgTimer[0])) - 1, encoderTimerTask);
}

// Paramétrage heure été/hivers
void buttonFuncLevel1_3() {
  communFuncLevel1((sizeof(msgSummerTm) / sizeof(msgSummerTm[0])) - 1, encoderTimeSummerTask);
}

// Paramétrage des Logs
void buttonFuncLevel1_4() {
  communFuncLevel1((sizeof(msgLogSetting) / sizeof(msgLogSetting[0])) - 1, encoderLogSettingsTask);
}

// Paramétrage global des programmation
void buttonFuncLevel1_5() {
  communFuncLevel1((sizeof(msgScheduledAction) / sizeof(msgScheduledAction[0])) - 1, encoderScheduledActionTask);
}

//---------------------------------------------------------------------
// buttonFuncParam() permet d'utiliser un pointeur de fonction
// en utilisant deux paramètres
// Utilisé par toutes les fonctions buttonFuncLevel2_X_Y
//--------------------------------------------------------------------- 

// Déclaration des pointeurs de fonction à appeler par myFunctionPtr
void (*paramFunc1)();
void (*paramFunc2)();
// Pointeur de fonction recevant en paramètre deux pointeurs de fonction
void (*myFunctionPtr)(void (*func1)(), void (*func2)());

// Permet de passer deux paramètres à un pointeur de fonction
void buttonFuncParam() {
  if (myFunctionPtr)
    (*myFunctionPtr)(paramFunc1, paramFunc2);
}

//--------------------------------------------------------
//   Fonctions commune aux buttonFuncLevel2_1_X et 
//   buttonFuncLevel2_3_X
//   Prépare l'appel au paramètrage (hors ISR)
//--------------------------------------------------------
void prepareOnOff(void (*funcOn)(), void (*funcOff)()) {
  onLoopTic = nullFunc;
  // rotary sert d'indice dans msgOnOff[2] : toute valeur lue dans un fichier est ramenée à 0 ou 1
  rotary = rotary ? 1 : 0;
  setBoundaries(0, (sizeof(msgOnOff) / sizeof(msgOnOff[0])) - 1);
  setEncoder(rotary);
  // rotary = 0;
  // Fonctions à appeler par encoderOutputTask2
  paramFunc1 = funcOn;
  paramFunc2 = funcOff;
  encoderOutputTask2(funcOn, funcOff);
  // Pointer le pointeur de fonction sur la fonction à appeler
  myFunctionPtr = &encoderOutputTask2;
  onRotary = buttonFuncParam;
}

//--------------------------------------------------------
//   Fonctions buttonFuncLevel2_1_X
//   Commande On Off sur les sorties
//   Fonction hors IRS appelées indirectement par loopTic
//--------------------------------------------------------
// Commande arrosage
void buttonFuncLevel2_1_0() {
  rotary = ugpioSRead(O_EV_ARROSAGE);
  prepareOnOff(_startWatering, _stopWatering);
}

// Commande remplissage réservoir
void buttonFuncLevel2_1_1() {
  rotary = ugpioSRead(O_EV_IRRIGATION);
  prepareOnOff(_startIrrigation, _stopIrrigation);
}
// Commande mise sous tension éléctroménager
void buttonFuncLevel2_1_2() {
  rotary = ugpioRead(O_FOUR);
  prepareOnOff(_startPowerCooking, _stopPowerCooking);
}
// Commande VMC
void buttonFuncLevel2_1_3() {
  rotary = ugpioRead(O_VMC);
  prepareOnOff(_startVMC, _stopVMC);
}
// Commande arrosage agrumes
void buttonFuncLevel2_1_4() {
  rotary = ugpioSRead(O_EV_EST);
  prepareOnOff(_startWateringLemon, _stopWateringLemon);
}
// Commande PAC
void buttonFuncLevel2_1_5() {
  rotary = ugpioRead(O_PAC);
  prepareOnOff(_startPowerPac, _stopPowerPac);
}

//--------------------------------------------------------
//   Fonctions commune (hors ISR) aux buttonFuncLevel2_2_X
//   Prépare l'appel au paramètrage 
//--------------------------------------------------------

/**
 * @brief Prépare le réglage d'une durée par l'encodeur.
 *
 * @param min          butée basse
 * @param max          butée haute
 * @param currentValue valeur actuelle (ramenée dans [min, max] : un fichier altéré peut
 *                     contenir n'importe quoi)
 * @param unitLabel    unité affichée ("mn" ou "s")
 * @param func1        clic simple : quitter
 * @param func2        double clic : valider
 */
void prepareTimerSet(int min, int max,
  int currentValue, const char* unitLabel,
  void (*func1)(), void (*func2)()) {

  onLoopTic = nullFunc;
  if (currentValue < min) currentValue = min;
  if (currentValue > max) currentValue = max;
  // L'unité doit être connue avant le premier affichage
  unit = unitLabel;
  setBoundaries(min, max);
  setEncoder(currentValue);
  rotary = currentValue;
  paramFunc1 = func1;
  paramFunc2 = func2;
  encoderSetTime(func1, func2);
  myFunctionPtr = &encoderSetTime;
  onRotary = buttonFuncParam;
}

//--------------------------------------------------------
//   Fonctions buttonFuncLevel2_2_X
//   Paramètrage des valeurs par défaut des temporisateurs
//   Fonction hors IRS (appelées indirectement par loopTic)
//--------------------------------------------------------

// Durée d'arrosage max
void buttonFuncLevel2_2_0() {
  // Temps en secondes -> minutes
  prepareTimerSet(
    MinTimeOutWaterring / 60,
    MaxTimeOutWaterring / 60,
    cDlyParam->get(TIME_WATERING) / 60,
    "mn",
    _ioDisplay,
    setParamWatering);
}

// Temps de remplissage réservoir
void buttonFuncLevel2_2_1() {
  // Temps en secondes
  prepareTimerSet(
    MinTimeTankFilling,
    MaxTimeTankFilling,
    cDlyParam->get(TIME_TANK_FILLING),
    "s",
    _ioDisplay,
    setParamTankFilling);
}

// Durée arrosage agrumes
void buttonFuncLevel2_2_2() {
  // Temps en secondes -> minutes
  prepareTimerSet(
    MinTimeOutWaterringEV_Est / 60,
    MaxTimeOutWaterringEV_Est / 60,
    cDlyParam->get(EAST_VALVE_ON_TIME) / 60,
    "mn",
    _ioDisplay,
    setParamLemonWaterring);
}

// Timeout de sécurité remplissage supresseur 
void buttonFuncLevel2_2_3() {
  prepareTimerSet(
    MinTimeOutSupressor,
    MaxTimeOutSupressor,
    cDlyParam->get(TIME_SUPRESSOR),
    "s",
    _ioDisplay,
    setParamSuppressorFilling);
}

//--------------------------------------------------------
//   Fonctions buttonFuncLevel2_3_X
//   Paramètre heure d'été / hivers
//   Fonction hors IRS appelées indirectement par loopTic
//--------------------------------------------------------
// Heure été/hivers
void buttonFuncLevel2_3_0() {
  // Prépositionne l'action probable : en hiver on propose "On" (passer à l'heure d'été,
  // indice 0 de msgOnOff), en été "Off" (indice 1).
  // SUMMER_TIME_OFFSET / WINTER_TIME_OFFSET (2 et 1) sont des décalages horaires, pas des
  // indices du menu : les utiliser ici donnait msgOnOff[2], hors du tableau.
  rotary = (cDlyParam->get(SUMMER_TIME) == WINTER_TIME_OFFSET) ? 0 : 1;
  prepareOnOff(_summerTimeOn, _summerTimeOff);
}

//--------------------------------------------------------
//   Fonctions buttonFuncLevel2_4_X
//   Paramètre enregistrement logs
//   Fonction hors IRS appelées indirectement par loopTic
//--------------------------------------------------------
// Logs on/off
void buttonFuncLevel2_4_0() {
  // Prépositionne l'actions probable
  // On ->Off, Off->On
  rotary = cDlyParam->get(LOG_STATUS);
  prepareOnOff(logSet<1>, logSet<0>);
}

//--------------------------------------------------------
//   Fonctions buttonFuncLevel2_5_X
//   Paramètrage des actions programmées
//   Fonction hors IRS appelées indirectement par loopTic
//--------------------------------------------------------
// Validation programmtion electroménager
void buttonFuncLevel2_5_0() {
  // Prépositionne l'actions probable
  // On ->Off, Off->On
  rotary = cGlobalScheduledParam->get(POWER_COOK);
  prepareOnOff(schedSet<POWER_COOK, 1>, schedSet<POWER_COOK, 0>);
}

// Validation programmation remplissage réservoir
void buttonFuncLevel2_5_1() {
  rotary = cGlobalScheduledParam->get(IRRIGATION);
  prepareOnOff(schedSet<IRRIGATION, 1>, schedSet<IRRIGATION, 0>);
}

// Validation programmtion arroage agrumes
void buttonFuncLevel2_5_2() {
  rotary = cGlobalScheduledParam->get(VANNE_EST);
  prepareOnOff(schedSet<VANNE_EST, 1>, schedSet<VANNE_EST, 0>);
}

// Validation programmtion PAC
void buttonFuncLevel2_5_3() {
  rotary = cGlobalScheduledParam->get(PAC);
  prepareOnOff(schedSet<PAC, 1>, schedSet<PAC, 0>);
}

// Validation programmtion VMC
void buttonFuncLevel2_5_4() {
  rotary = cGlobalScheduledParam->get(VMC);
  prepareOnOff(schedSet<VMC, 1>, schedSet<VMC, 0>);
}
