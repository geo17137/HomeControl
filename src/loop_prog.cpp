/**
 * @file loop_prog.cpp
 * @brief Implementation of the main loop program for the ESP32 Home Control Display.
 *
 * Revue de code :
 * - Menu "Daylight timeOffset" : rotary prenait la valeur 2 (msgOnOff[2], hors tableau) en hiver ;
 *   indice ramené à 0/1, et valeurs de fichier hors plage ramenées à 0/1 dans prepareOnOff.
 * - Réglage des durées : unité connue avant le premier affichage, double clic immédiat = validation
 *   (et non plus sortie), valeur du fichier ramenée dans les butées, plus d'écriture flash en
 *   quittant sans changement.
 * - Arrosage agrumes local : durée du monostable relue, arrêt par offVanneEst() (arrête monoDebit).
 * - Heure d'été/hiver : ni écriture ni redémarrage si la valeur ne change pas.
 * - Menus à tables (menuTask), modèles logSet / schedSet, variables internes sorties de l'en-tête.
 *   Les six menus à switch sont devenus des tables, avec un static_assert qui vérifie leur taille / messages.
 *   Les 10 fonctions de programmation et les 2 de log sont devenues deux modèles (templates).
 * - Plus d'interruption sur le bouton (rotary_encoder.cpp) : les clics sont traités dans loop, par button.tick().
 *   L'absence d'interruption permet d'utiliser l'afficheur LCD directement dans les fonctions de clic.
 * - Plus de crochets dans loop() (onLoopTic, onLoopTic2, funcToCall, funcToCall2, loopTic, loopTic2,
 *   loopTicParam, loopTicParam2, buttonFuncParam, myFunctionPtr) : ils n'avaient de raison d'être que pour
 *   sortir du contexte ISR du bouton. Les clics exécutent maintenant directement l'action (LCD, relais, flash).
 *   Les pages On/Off et de réglage des durées gardent leurs actions dans des variables statiques
 *   (pageOn, pageOff, pageSet) lues par doubleClickOnOff / doubleClickSet.
 * - Le double clic est remis à nullFunc par l'affichage par défaut (displayPrint1) : hors pages On/Off
 *   et de réglage, il ne fait plus rien (il pouvait rejouer une action périmée).
 *
 * - Les variables statiques de l'en-tête (une copie par fichier) sont passées dans le .cpp, et les macros sont parenthésées.
 *
 * Description:
 * This file contains the implementation of the local human-machine interface (HMI) of the ESP32 Home
 * Control Display. It includes functions for handling the HMI using a 20x4 LCD display
 * with an I2C interface and a rotary encoder with a vertical axis that has an on/off contact for single
 * and double click commands. The clicks are detected by polling: loop() calls button.tick() every
 * INTERVAL_ROTATARY_SCHEDULE ms (there is no interrupt on the button any more, see rotary_encoder.cpp).
 * 
 * The LCD interface and rotary button allow performing all actions that can be done from a smartphone,
 * except for scheduling tasks.
 * 
 * General Remarks:
 * - Each rotation of the rotary button calls the function pointed to by the onRotary function pointer.
 * - Each press on the axis of the button calls the function pointed to by onSingleClick or onDoubleClick.
 * - Everything runs in the loop() task, never in an ISR: onRotary is called by rotary_loop() (through
 *   on_rotary), onSingleClick and onDoubleClick by button.tick() (through the singleClick() and
 *   doubleClick() callbacks of rotary_encoder.cpp, which first restart the delay of return to the default
 *   display).
 *
 * Displaying Operations and States on the LCD:
 * - The LCD is driven through I2C, which is forbidden in an ISR. As nothing here runs in an ISR any more,
 *   the click functions draw on the LCD, switch the relays and write the flash directly.
 *
 * Choosing Operations to Execute Displayed on the LCD:
 * - Operations are chosen by a rotary encoder.
 * - Each rotation (change in encoder value) calls the on_rotary function with the encoded value within
 *   the range set by setBoundaries(min, max).
 * - This value is stored in a global variable rotary, and the display is updated via a function called
 *   by the onRotary function pointer initialized to the function to execute.
 *
 * Triggering Operations to Execute:
 * - Operations are triggered by pressing the rotary button: single click or double click (OneButton reports
 *   a single click after the double click window, about 400 ms, and a double click only once).
 * - The page being displayed installs the functions of its clicks when it draws itself:
 *   - list pages (menuTask, encoderLevel0Task): onSingleClick = function of the selected entry, the double
 *     click does nothing (onDoubleClick = nullFunc, set by displayPrint1);
 *   - On/Off pages (prepareOnOff, encoderOutputTask2): single click = quit (_ioDisplay), double click =
 *     doubleClickOnOff, which runs pageOn() or pageOff() according to rotary, then redraws the page with MSG_OK;
 *   - duration pages (prepareTimerSet, encoderSetTime): single click = quit (_ioDisplay), double click =
 *     doubleClickSet, which runs pageSet() (setParamXxx: store in flash) then redraws the page with MSG_OK.
 * - pageOn, pageOff and pageSet are static variables set by prepareOnOff and prepareTimerSet.
 *
 * Note:
 * - To execute various functions on the same onRotary call, it is sufficient to point onRotary to
 *   different functions as needed.
 *
 * Functions:
 * - nullFunc: Empty function (default value of the click / rotary function pointers).
 * - readPortIo_O: Concatenates output ports into a string for display on the first line of the LCD.
 * - readPortIo_I: Reads the status of three GPIO inputs and formats them into a string.
 * - resetDlyDefaultDisplay: Resets the default display delay (called by singleClick / doubleClick).
 * - freezeDisplay: Stops the periodic refresh of the default display (first step of the output commands).
 * - _startWatering, _stopWatering, _startIrrigation, _stopIrrigation, _startPowerCooking, _stopPowerCooking,
 *   _startVMC, _stopVMC, _startWateringLemon, _stopWateringLemon, _startPowerPac, _stopPowerPac: Functions
 *   called by buttonFuncLevel2_1_X functions.
 * - _ioDisplay: Returns to the default display.
 * - _reboot: Reboots the ESP32.
 * - _summerTimeOn, _summerTimeOff: Functions called by buttonFuncLevel2_3_X functions.
 * - logSet<VAL>: Template called by buttonFuncLevel2_4_X (log on / off).
 * - updateScheduledGlobalParam: Updates scheduled global parameters.
 * - schedSet<DEVICE, VAL>: Template called by buttonFuncLevel2_5_X (enable / disable the schedule of a device).
 * - apply: Common function called by buttonFuncLevel2_2_X functions.
 * - setParamWatering, setParamTankFilling, setParamLemonWaterring, setParamSuppressorFilling: Functions
 *   called by buttonFuncLevel2_2_X functions.
 * - doubleClickOnOff, doubleClickSet: Double click of the On/Off pages and of the duration pages.
 * - encoderSetTime: Draws the duration page and installs its clicks (single = quit, double = doubleClickSet).
 * - encoderOutputTask2: Draws the On/Off page and installs its clicks (single = quit, double = doubleClickOnOff).
 * - menuTask: Generic scrolling menu entry (tables outputFuncs, scheduledFuncs, logFuncs, summerFuncs, timerFuncs, level0Funcs).
 * - encoderOutputTask: Task to handle encoder output and update display accordingly.
 * - encoderScheduledActionTask: Handles the encoder scheduled action task.
 * - encoderLogSettingsTask: Handles the encoder log settings task.
 * - encoderTimeSummerTask: Task function to handle the encoder time summer logic.
 * - encoderTimerTask: Task function to handle the encoder timer logic.
 * - encoderLevel0Task: Handles the encoder level 0 task.
 * - on_rotary: Updates the encoded value and calls the function pointed to by onRotary.
 * - buttonFuncLevel0: Entry point called by displayPrint1 on rotary button press.
 * - communFuncLevel1: Executes a function within specified boundaries and sets up rotary encoder handling.
 * - buttonFuncLevel1_1, buttonFuncLevel1_2, buttonFuncLevel1_3, buttonFuncLevel1_4, buttonFuncLevel1_5:
 *   Functions called by the main menu.
 * - prepareOnOff: Stores the on/off functions (pageOn, pageOff), initializes the encoder and draws the page.
 * - buttonFuncLevel2_1_0, buttonFuncLevel2_1_1, buttonFuncLevel2_1_2, buttonFuncLevel2_1_3, buttonFuncLevel2_1_4,
 *   buttonFuncLevel2_1_5: Functions called by the second level menu for on/off commands.
 * - prepareTimerSet: Stores the validation function (pageSet), initializes the encoder and draws the page.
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
  A chaque appuy sur l'axe du bouton, la fonction affectée au pointeur de fonction onSingleClick ou
  onDoubleClick est appelée.
  Tout s'exécute dans la tâche loop, jamais en ISR :
  - onRotary est appelé par rotary_loop() (via on_rotary) ;
  - onSingleClick et onDoubleClick sont appelés par button.tick() (via les callbacks singleClick() et
    doubleClick() de rotary_encoder.cpp, qui relancent d'abord la temporisation de retour à l'affichage
    par défaut).

  Affichage des opérations et des états sur lcd display
  -----------------------------------------------------
  L'affichage sur l'écran LCD ne doit pas se faire en ISR du fait de la communication avec
  l'interface de l'écran utilisant le protocole I2C (échanges sous interruptions).
  Le bouton n'étant plus lu par interruption, les fonctions de clic affichent sur le LCD, commandent les
  relais et écrivent en flash directement. (Avant, elles s'exécutaient dans une ISR et passaient par un
  crochet appelé dans loop pour changer de contexte : ce mécanisme n'existe plus.)

  Choix des opérations à exécuter affichées sur l'écran LCD
  ---------------------------------------------------------
  Les opérations sont choisies par un encodeur rotatif.
  A chaque rotation (changement de valeur de l'encodeur), la fonction on_rotary est appelé
  avec pour paramètre la valeur encodée située dans la gamme setBoundaries(min, max).
  Cette valeur est mémorisée dans une variable globale rotary,
  puis l'affichage est mis à jour via une fonction appelée par le pointeur de fonction onRotary
  initialisé sur la fonction à exécuter.

  Déclenchement des opérations à exécuter
  ---------------------------------------
  Les opérations sont déclenchées par appuy sur le bouton de l'encodeur.
  Deux type d'appuy sont pris en compte : single clic et double clic (OneButton signale le single clic
  après la fenêtre de double clic, environ 400 ms, et le double clic une seule fois).
  La page affichée installe les fonctions de ses clics quand elle se dessine :
  - pages de liste (menuTask, encoderLevel0Task) : onSingleClick = fonction de l'entrée choisie ;
    le double clic ne fait rien (onDoubleClick = nullFunc, remis par displayPrint1) ;
  - pages On/Off (prepareOnOff, encoderOutputTask2) : single clic = quitter (_ioDisplay) ;
    double clic = doubleClickOnOff, qui exécute pageOn() ou pageOff() suivant rotary puis redessine
    la page avec MSG_OK ;
  - pages de réglage des durées (prepareTimerSet, encoderSetTime) : single clic = quitter (_ioDisplay) ;
    double clic = doubleClickSet, qui exécute pageSet() (setParamXxx : enregistrement en flash) puis
    redessine la page avec MSG_OK.
  pageOn, pageOff et pageSet sont des variables statiques renseignées par prepareOnOff et prepareTimerSet.

  Exemple (page "Force output" > arrosage, rotary = 0) :
    double clic -> doubleClickOnOff() -> msgOk = MSG_OK ; pageOn() = _startWatering() ; redessin de la page

  Nota :
  Pour exécuter des fonctions diverses sur le même appel de fonction onRotary,
  il suffit de faire pointer onRotary sur différentes fonctions suivant les besoins.

*/

// Valeur par défaut des pointeurs onRotary, onDoubleClick, display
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
 * @brief Relance la temporisation de retour à l'affichage par défaut (delay DLY_DEFAULT_SCREEN).
 *        Appelé à chaque clic (singleClick / doubleClick de rotary_encoder.cpp), donc depuis la
 *        tâche loop : le bouton n'est plus lu par interruption.
 */
void resetDlyDefaultDisplay() {
  t_stop(tache_t_defaultDisplay);
  t_start(tache_t_defaultDisplay);
}

//-------------------------------------------
// Fonctions appelées par buttonFuncLevel2_1_X
//-------------------------------------------
// Gèle le rafraîchissement périodique de l'affichage par défaut (display) : la page courante
// reste affichée. Premier geste de chaque commande de sortie.
static void freezeDisplay() {
  display = nullFunc;
}

void _startWatering() {
  freezeDisplay();
  startWatering(TIMEOUT);
}

void _stopWatering() {
  freezeDisplay();
  stopWatering();
}

void _startIrrigation() {
  // Serial.println("Start irrigation");
  freezeDisplay();
  startTankFilling();
}

void _stopIrrigation() {
  freezeDisplay();
  stopTankFilling();
}

void _startPowerCooking() {
  freezeDisplay();
  on(O_FOUR);
}

void _stopPowerCooking() {
  freezeDisplay();
  off(O_FOUR);
}

void _startVMC() {
  freezeDisplay();
  setVmc(CMD_VMC_SLOW);
}

void _stopVMC() {
  freezeDisplay();
  setVmc(CMD_VMC_OFF);
}

// Même séquence que la commande MQTT TOPIC_CMD_VANNE_EST (main.cpp) :
// la durée du monostable est relue dans dlyParam, sinon une durée modifiée dans le menu
// local n'était prise en compte qu'après un redémarrage ou une commande MQTT.
void _startWateringLemon() {
  freezeDisplay();
  setDelay(tache_t_cmdEvEst, secToTicks(cDlyParam->get(EAST_VALVE_ON_TIME)));
  t_start(tache_t_cmdEvEst);
  onVanneEst();
}

// offVanneEst() coupe les relais et arrête aussi l'astable monoDebit (réglage du débit)
// que le seul off() laissait tourner ; c'est ce que fait la commande MQTT d'arrêt.
void _stopWateringLemon() {
  freezeDisplay();
  t_stop(tache_t_cmdEvEst);
  offVanneEst();
}

void _startPowerPac() {
  freezeDisplay();
  startPac();
}

void _stopPowerPac() {
  freezeDisplay();
  stopPac();
}

//----------------------------------------------------------------------
// Retour à l'affichage par défaut avec temporisation coupure éclairage LCD
//----------------------------------------------------------------------
void _ioDisplay() {
  onRotary = nullFunc;
  ioDisplay();
  display = ioDisplay;
  t_start(tache_t_backLight2);
}

// Sur les ESP32E le reboot doit être appelé hors ISR : ici on est dans loop (callback de button.tick()).
void _reboot() {
  ESP.restart();
}

// Fonctions appelées par buttonFuncLevel2_3_X
// Le décalage horaire n'est lu qu'au démarrage (création de rtc dans setup) : on enregistre
// puis on redémarre, sauf si la valeur ne change pas (ni écriture flash, ni redémarrage).
static void setSummerTime(int offset) {
  if (cDlyParam->get(SUMMER_TIME) != offset) {
    cDlyParam->set(SUMMER_TIME, offset);
    apply();
    ESP.restart();
  }
}

void _summerTimeOn() {
  setSummerTime(SUMMER_TIME_OFFSET);
}

void _summerTimeOff() {
  setSummerTime(WINTER_TIME_OFFSET);
}

// Fonctions appelées par buttonFuncLevel2_4_X
// apply() enregistre le paramètre ; MSG_OK est affiché par doubleClickOnOff
template <int VAL> static void logSet() {
  cDlyParam->set(LOG_STATUS, VAL);
  apply();
}

//---------------------------------------------
// Fonctions appelées par buttonFuncLevel2_5_x
//---------------------------------------------
void updateScheduledGlobalParam() {
  display = nullFunc;
  fileGlobalScheduledParam->writeFile(cGlobalScheduledParam->getStr(), "w");
}

// Active (1) ou désactive (0) la programmation horaire d'un dispositif
template <int DEVICE, int VAL> static void schedSet() {
  cGlobalScheduledParam->set(DEVICE, VAL);
  updateScheduledGlobalParam();
}

//----------------------------------------------------------------------
// Commun aux fonctions appelées par buttonFuncLevel2_2_X, logSet et setSummerTime :
// enregistre dlyParam en flash
//----------------------------------------------------------------------
void apply() {
  fileDlyParam->writeFile(cDlyParam->getStr(), "w");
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
// Pages "On/Off" et "réglage d'une durée"
//--------------------------------------------------------
// Actions de la page affichée, renseignées par prepareOnOff / prepareTimerSet
static Func pageOn;      // double clic quand rotary == 0 ("On")
static Func pageOff;     // double clic quand rotary == 1 ("Off")
static Func pageSet;     // double clic de la page de réglage d'une durée (setParamXxx)

static void doubleClickOnOff();
static void doubleClickSet();

/**
 * @brief Dessine la page de réglage d'une durée et installe ses clics.
 *
 * Clic simple : quitter (retour à l'affichage par défaut). Double clic : valider (doubleClickSet).
 * Appelée à l'ouverture de la page (prepareTimerSet) et à chaque rotation de l'encodeur (onRotary).
 */
static void encoderSetTime() {
  char buffer[21];
  snprintf(buffer, sizeof(buffer), "Max time = %d %s", rotary, unit);
  lcdPrintString(Dbl_Push_to_validate, 0, 0, true);
  lcdPrintString(Push_to_Quit, 1, 0, true);
  lcdPrintString(buffer, 2, 0, true);
  lcdPrintString(msgOk, 3, 2, true);
  msgOk = "";
  onSingleClick = _ioDisplay;
  onDoubleClick = doubleClickSet;
}

/**
 * @brief Dessine la page On/Off (msgOnOff[rotary]) et installe ses clics.
 *
 * Clic simple : quitter (retour à l'affichage par défaut). Double clic : valider (doubleClickOnOff).
 * Appelée à l'ouverture de la page (prepareOnOff) et à chaque rotation de l'encodeur (onRotary).
 */
static void encoderOutputTask2() {
  lcdPrintString(Dbl_Push_to_validate, 0, 0, true);
  lcdPrintString(Push_to_Quit, 1, 0, true);
  lcdPrintString(msgOnOff[rotary], 2, 0, true);
  lcdPrintString(msgOk, 3, 2, true);
  msgOk = "";
  onSingleClick = _ioDisplay;
  onDoubleClick = doubleClickOnOff;
}

// Double clic d'une page On/Off : exécute l'action choisie puis redessine la page avec MSG_OK
static void doubleClickOnOff() {
  msgOk = MSG_OK;
  switch (rotary) {
  case 0:
    pageOn();
    break;
  case 1:
    pageOff();
    break;
  }
  encoderOutputTask2();
}

// Double clic d'une page de réglage : enregistre la valeur puis redessine la page avec MSG_OK
static void doubleClickSet() {
  msgOk = MSG_OK;
  pageSet();
  encoderSetTime();
}

/**
 * @brief Entrée générique d'un menu à défilement : affiche l'entrée courante (ligne 2)
 *        et prépare l'action du clic simple.
 * @param msgs  textes du menu
 * @param funcs fonction appelée par le clic simple pour chaque entrée
 * @param n     nombre d'entrées (tables msgs et funcs de même taille)
 */
static void menuTask(const char* const* msgs, const Func* funcs, size_t n) {
  if (rotary < 0 || (size_t)rotary >= n)
    return;                        // hors menu : ni affichage, ni action
  lcdPrintString(msgs[rotary], 2, 0, true);
  onSingleClick = funcs[rotary];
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
 * - Based on the rotary value, sets the single click function:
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
  // En fonction de la valeur encodée
  if (rotary >= 0 && (size_t)rotary < NB_ELEM(level0Funcs))
    onSingleClick = level0Funcs[rotary];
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

//------------------------------------------
// Point d'entrée
// Hors ISR appelé par displayPrint1 sur
// appuy du bouton rotary
//------------------------------------------
void buttonFuncLevel0() {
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
 * This function sets the boundaries, resets the encoder and initializes the rotary variable. It then
 * executes the provided function and sets up the rotary encoder to call the provided function on
 * rotary events.
 *
 * @param h_boundarie The upper boundary value to be set.
 * @param func A pointer to the function to be executed and set for rotary events.
 */
void communFuncLevel1(int h_boundarie, void (*func)()) {
  setBoundaries(0, h_boundarie);
  setEncoder(0);
  rotary = 0;
  func();
  onRotary = func;
}

//--------------------------------------------------------
//   Menu principal
//   Fonctions communes aux buttonFuncLevel1_X
//   Ouvre la page de liste correspondante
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

//--------------------------------------------------------
//   Fonctions commune aux buttonFuncLevel2_1_X et 
//   buttonFuncLevel2_3_X
//   Ouvre la page On/Off
//--------------------------------------------------------
static void prepareOnOff(Func funcOn, Func funcOff) {
  // rotary sert d'indice dans msgOnOff[2] : toute valeur lue dans un fichier est ramenée à 0 ou 1
  rotary = rotary ? 1 : 0;
  setBoundaries(0, (sizeof(msgOnOff) / sizeof(msgOnOff[0])) - 1);
  setEncoder(rotary);
  // Actions du double clic (voir doubleClickOnOff)
  pageOn = funcOn;
  pageOff = funcOff;
  encoderOutputTask2();
  // Puis redessin à chaque rotation de l'encodeur
  onRotary = encoderOutputTask2;
}

//--------------------------------------------------------
//   Fonctions buttonFuncLevel2_1_X
//   Commande On Off sur les sorties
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
//   Fonctions commune aux buttonFuncLevel2_2_X
//   Ouvre la page de réglage d'une durée
//--------------------------------------------------------

/**
 * @brief Prépare le réglage d'une durée par l'encodeur.
 *
 * @param min          butée basse
 * @param max          butée haute
 * @param currentValue valeur actuelle (ramenée dans [min, max] : un fichier altéré peut
 *                     contenir n'importe quoi)
 * @param unitLabel    unité affichée ("mn" ou "s")
 * @param setFunc      double clic : valide (setParamXxx) ; le clic simple quitte (_ioDisplay)
 */
static void prepareTimerSet(int min, int max,
  int currentValue, const char* unitLabel,
  Func setFunc) {

  if (currentValue < min) currentValue = min;
  if (currentValue > max) currentValue = max;
  // L'unité doit être connue avant le premier affichage
  unit = unitLabel;
  setBoundaries(min, max);
  setEncoder(currentValue);
  rotary = currentValue;
  pageSet = setFunc;
  encoderSetTime();
  // Puis redessin à chaque rotation de l'encodeur
  onRotary = encoderSetTime;
}

//--------------------------------------------------------
//   Fonctions buttonFuncLevel2_2_X
//   Paramètrage des valeurs par défaut des temporisateurs
//--------------------------------------------------------

// Durée d'arrosage max
void buttonFuncLevel2_2_0() {
  // Temps en secondes -> minutes
  prepareTimerSet(
    MinTimeOutWaterring / 60,
    MaxTimeOutWaterring / 60,
    cDlyParam->get(TIME_WATERING) / 60,
    "mn",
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
    setParamLemonWaterring);
}

// Timeout de sécurité remplissage supresseur 
void buttonFuncLevel2_2_3() {
  prepareTimerSet(
    MinTimeOutSupressor,
    MaxTimeOutSupressor,
    cDlyParam->get(TIME_SUPRESSOR),
    "s",
    setParamSuppressorFilling);
}

//--------------------------------------------------------
//   Fonctions buttonFuncLevel2_3_X
//   Paramètre heure d'été / hivers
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
