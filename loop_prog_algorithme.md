# Description de l'algorithme de `loop_prog.cpp`

Ce document décrit le fonctionnement algorithmique de l'interface homme-machine (IHM) locale implémentée dans [`src/loop_prog.cpp`](../src/loop_prog.cpp) (et déclarée dans [`include/loop_prog.h`](../include/loop_prog.h)).

---

## 1. Rôle et environnement matériel

L'IHM locale permet de consulter l'état des entrées/sorties et d'exécuter les commandes du contrôleur domotique (hors programmation horaire détaillée) via :
* un **afficheur LCD 20×4** connecté en I2C ;
* un **encodeur rotatif** muni d'un bouton-poussoir gérant le **clic simple** et le **double clic**.

---

## 2. Architecture événementielle et exécution différée (« crochets »)

Dans `loop()` ([`src/main.cpp`](../src/main.cpp)), toutes les `INTERVAL_ROTATARY_SCHEDULE` ms, quatre appels s'enchaînent dans cet ordre :

1. `rotary_loop()` ([`src/rotary_encoder.cpp`](../src/rotary_encoder.cpp)) : si la position de l'encodeur a changé, appelle `on_rotary(value)`, qui temporise `20 ms`, mémorise `rotary = (int)value` et appelle le pointeur de fonction `onRotary()`.
2. `button.tick()` : scrute le bouton (sans interruption matérielle) et déclenche `onSingleClick()` ou `onDoubleClick()`.
3. `onLoopTic()` : crochet d'exécution différée n° 1.
4. `onLoopTic2()` : crochet d'exécution différée n° 2.

### Mécanisme de découplage par crochets

Historiquement, les clics étaient traités dans une interruption (ISR), interdisant l'usage de l'I2C (LCD), l'écriture flash (LittleFS) ou le redémarrage. Ce découplage est conservé pour garder les callbacks de clic brefs et exécuter les traitements lourds dans `loop()` :

* Les callbacks `onSingleClick` et `onDoubleClick` pointent vers `loopTicParam()` (crochet 1) ou `loopTicParam2()` (crochet 2).
* Ces fonctions exécutent :
  1. `resetDlyDefaultDisplay()` : redémarre la temporisation `tache_t_defaultDisplay` de retour à l'écran par défaut ;
  2. `loopTic(funcToCall)` ou `loopTic2(funcToCall2)` : arme `onLoopTic` ou `onLoopTic2`.
* Immédiatement après `button.tick()`, dans la même itération de `loop()`, `onLoopTic()` ou `onLoopTic2()` exécute l'action préparée.

### Discipline de nettoyage et passage de paramètres

* **Crochet 1 (`onLoopTic`)** : toute fonction déclenchée par `onLoopTic` doit le réinitialiser à `nullFunc` (directement au début des fonctions `buttonFuncLevel*` / `encoder*` / `_ioDisplay`, ou au tour suivant via `buttonFuncParam()`).
* **Crochet 2 (`onLoopTic2`)** : n'est remis à `nullFunc` que par `_ioDisplay()`. Toute action attachée à `onLoopTic2` (le clic simple de sortie dans `encoderOutputTask2` et `encoderSetTime`) doit donc aboutir à `_ioDisplay`.
* **Passage de 2 paramètres (`buttonFuncParam`)** : `onRotary` ne prenant aucun argument, `prepareOnOff` et `prepareTimerSet` stockent les callbacks cibles dans `paramFunc1` / `paramFunc2`, pointent `myFunctionPtr` vers la fonction d'affichage (`encoderOutputTask2` ou `encoderSetTime`), et affectent `onRotary = buttonFuncParam`.

---

## 3. Machine à états de navigation

```mermaid
flowchart TD
    Def["Écran par défaut<br/>_ioDisplay / displayPrint1"] -->|"Clic simple -> onLoopTic"| L0["Niveau 0 : Menu principal<br/>buttonFuncLevel0 -> encoderLevel0Task"]
    L0 -->|"Rotation : 0..6"| L0
    L0 -->|"0..4 : Clic simple -> onLoopTic"| L1["Niveau 1 : Sous-menu<br/>communFuncLevel1 -> menuTask"]
    L0 -->|"5 : Reboot"| Reb["_reboot -> ESP.restart()"]
    L0 -->|"6 : Quit"| Def

    L1 -->|"Rotation : 0..n-1"| L1
    L1 -->|"Quit ou timeout tache_t_defaultDisplay"| Def
    L1 -->|"Force output / Summer / Log / Sched"| OnOff["Niveau 2 : Choix On/Off<br/>prepareOnOff -> encoderOutputTask2"]
    L1 -->|"Set timer param"| Timer["Niveau 2 : Réglage durée<br/>prepareTimerSet -> encoderSetTime"]

    OnOff -->|"Rotation : 0..1"| OnOff
    OnOff -->|"Clic simple -> onLoopTic2"| Def
    OnOff -->|"Double clic -> onLoopTic"| Act1["Action sortie / flash / summerTime"]
    Act1 -->|"Réarme onLoopTic = buttonFuncParam<br/>avec msgOk = 'set'"| OnOff

    Timer -->|"Rotation : min..max"| Timer
    Timer -->|"Clic simple -> onLoopTic2"| Def
    Timer -->|"Double clic -> onLoopTic"| Act2["setParam* -> apply() (écriture LittleFS)"]
    Act2 -->|"Réarme onLoopTic = buttonFuncParam<br/>avec msgOk = 'set'"| Timer
```

---

## 4. Déroulement détaillé par niveau

### A. État par défaut (`_ioDisplay` / `ioDisplay`)
* `_ioDisplay()` remet `onLoopTic`, `onLoopTic2` et `onRotary` à `nullFunc`, appelle `ioDisplay()` puis restaure `display = ioDisplay`.
* `ioDisplay()` ([`src/display.cpp`](../src/display.cpp)) affiche :
  * les sorties lues par `readPortIo_O()` (VMC avec affichage `" 2"` si `vmcFast`, PAC, four, pompe, et électrovannes combinées avec le relais `O_TRANSFO` via `gpioSRead`) ;
  * les entrées `E1`, `E2`, `E3` lues par `readPortIo_I()` (`I_ARROSAGE`, `I_IRRIGATION`, `I_SURPRESSEUR`).
* `displayPrint1()` arme `funcToCall = buttonFuncLevel0` et `onSingleClick = loopTicParam`.

### B. Niveau 0 : Menu principal (`buttonFuncLevel0` $\rightarrow$ `encoderLevel0Task`)
1. `buttonFuncLevel0()` annule `onLoopTic`, borne l'encodeur sur `[0, NB_ELEM(msgRotary) - 1]` (`0..6`), remet l'encodeur et `rotary` à `0`, efface l'écran, appelle `encoderLevel0Task()` puis attache `onRotary = encoderLevel0Task`.
2. `encoderLevel0Task()` stoppe le timeout de rétroéclairage `tache_t_backLight2`, allume le LCD (`isLcdDisplayOn = false`), affiche `Select function`, `Push to validate` et `msgRotary[rotary]`.
3. Le clic simple (`onSingleClick = loopTicParam`) déclenche `level0Funcs[rotary]` :
   * `0` : `buttonFuncLevel1_1` (`-Force output`)
   * `1` : `buttonFuncLevel1_2` (`-Set timer param`)
   * `2` : `buttonFuncLevel1_5` (`-Set scheduled act.`)
   * `3` : `buttonFuncLevel1_3` (`-Daylight timeOffset`)
   * `4` : `buttonFuncLevel1_4` (`-Log setting`)
   * `5` : `_reboot` (arme `onLoopTic = reboot`, qui appelle `ESP.restart()` au tour de boucle suivant)
   * `6` : `_ioDisplay` (retour à l'écran par défaut)

### C. Niveau 1 : Sous-menus (`communFuncLevel1` $\rightarrow$ `menuTask`)
1. Chaque fonction `buttonFuncLevel1_1..5` appelle `communFuncLevel1(h_boundarie, func)` :
   * annule `onLoopTic`, borne l'encodeur sur `[0, h_boundarie]`, réinitialise l'encodeur et `rotary` à `0`, exécute `func()` et affecte `onRotary = func`.
2. Les 5 tâches (`encoderOutputTask`, `encoderTimerTask`, `encoderTimeSummerTask`, `encoderLogSettingsTask`, `encoderScheduledActionTask`) délèguent à `menuTask(msgs, funcs, n)` :
   * annule `onLoopTic` ;
   * vérifie la borne `0 <= rotary < n` ;
   * affiche `msgs[rotary]` en ligne 2 ;
   * arme `onSingleClick = loopTicParam` avec `funcToCall = funcs[rotary]`.
3. Des `static_assert` vérifient à la compilation que chaque table de fonctions (`level0Funcs`, `outputFuncs`, `scheduledFuncs`, `logFuncs`, `summerFuncs`, `timerFuncs`) a exactement la même taille que son tableau de libellés dans [`include/main.h`](../include/main.h).

### D. Niveau 2 — Patron binaire On/Off (`prepareOnOff` $\rightarrow$ `encoderOutputTask2`)
Ce patron est utilisé pour quatre familles de réglages :

| Entrée niveau 2 | Pré-positionnement de `rotary` | Callbacks `funcOn` / `funcOff` |
|---|---|---|
| `buttonFuncLevel2_1_0..5` (forçage sorties) | État GPIO courant (`ugpioSRead` / `ugpioRead`) | `_start*` / `_stop*` |
| `buttonFuncLevel2_3_0` (heure été/hiver) | `0` (`-On`) si `SUMMER_TIME == WINTER_TIME_OFFSET`, sinon `1` (`-Off`) | `_summerTimeOn` / `_summerTimeOff` |
| `buttonFuncLevel2_4_0` (logs) | `cDlyParam->get(LOG_STATUS)` | `logSet<1>` / `logSet<0>` |
| `buttonFuncLevel2_5_0..4` (programmations) | `cGlobalScheduledParam->get(DEVICE)` | `schedSet<DEVICE, 1>` / `schedSet<DEVICE, 0>` |

Déroulement :
1. `prepareOnOff(funcOn, funcOff)` annule `onLoopTic`, normalise `rotary = rotary ? 1 : 0` (sécurité contre toute valeur hors `[0, 1]` issue d'un fichier), borne l'encodeur sur `[0, 1]`, positionne l'encodeur à `rotary`, mémorise `paramFunc1 = funcOn` et `paramFunc2 = funcOff`, appelle `encoderOutputTask2`, puis configure `myFunctionPtr = &encoderOutputTask2` et `onRotary = buttonFuncParam`.
2. `encoderOutputTask2()` :
   * annule `onLoopTic` ;
   * affiche `Dbl Push to validate` (ligne 0), `Push to Quit` (ligne 1), `msgOnOff[rotary]` (ligne 2), `msgOk` (ligne 3), puis réinitialise `msgOk = ""` ;
   * associe **clic simple** (`onSingleClick = loopTicParam2`) $\rightarrow$ `funcToCall2 = _ioDisplay` ;
   * associe **double clic** (`onDoubleClick = loopTicParam`) $\rightarrow$ `funcToCall = (rotary == 0) ? funcOn : funcOff`.

### E. Niveau 2 — Patron réglage de durée (`prepareTimerSet` $\rightarrow$ `encoderSetTime`)
Utilisé par `buttonFuncLevel2_2_0..3` avec les bornes définies dans [`include/loop_prog.h`](../include/loop_prog.h) :

| Fonction | Paramètre `cDlyParam` | Plage et unité | Callback de validation |
|---|---|---|---|
| `buttonFuncLevel2_2_0` | `TIME_WATERING` (converti `/ 60`) | `[10, 60] mn` | `setParamWatering` (`rotary * 60`) |
| `buttonFuncLevel2_2_1` | `TIME_TANK_FILLING` | `[100, 200] s` | `setParamTankFilling` |
| `buttonFuncLevel2_2_2` | `EAST_VALVE_ON_TIME` (converti `/ 60`) | `[5, 20] mn` | `setParamLemonWaterring` (`rotary * 60`) |
| `buttonFuncLevel2_2_3` | `TIME_SUPRESSOR` | `[50, 100] s` | `setParamSuppressorFilling` |

Déroulement :
1. `prepareTimerSet(min, max, currentValue, unitLabel, func1, func2)` annule `onLoopTic`, sature `currentValue` dans `[min, max]`, fixe `unit = unitLabel` avant le premier affichage, borne et positionne l'encodeur, mémorise `paramFunc1`/`paramFunc2`, appelle `encoderSetTime`, puis configure `myFunctionPtr = &encoderSetTime` et `onRotary = buttonFuncParam`.
2. `encoderSetTime()` :
   * annule `onLoopTic` ;
   * formate `"Max time = %d %s"` en ligne 2 et affiche `msgOk` en ligne 3 (puis `msgOk = ""`) ;
   * associe **clic simple** (`onSingleClick = loopTicParam2`) $\rightarrow$ `funcToCall2 = _ioDisplay` (quitter sans enregistrer) ;
   * associe **double clic** (`onDoubleClick = loopTicParam`) $\rightarrow$ `funcToCall = funcToCallOnDoubleClick` (`setParam*`).

---

## 5. Actions de validation, confirmation et retour par timeout

1. **Forçage des sorties (`_start*` / `_stop*`)** :
   * Appellent `commun2_1()`, qui désactive le rafraîchissement par défaut (`display = nullFunc`), positionne `msgOk = MSG_OK` et arme `onLoopTic = buttonFuncParam`.
   * Pilotent ensuite le relais ou la tâche FreeRTOS correspondante. En particulier, `_startWateringLemon()` recharge le délai de `tache_t_cmdEvEst` depuis `cDlyParam->get(EAST_VALVE_ON_TIME)` avant `onVanneEst()`, et `_stopWateringLemon()` stoppe `tache_t_cmdEvEst` puis appelle `offVanneEst()` (qui coupe aussi l'astable de débit `monoDebit`).
2. **Persistance en flash LittleFS** :
   * `apply()` écrit `cDlyParam->getStr()` dans `fileDlyParam` (`"w"`), fixe `msgOk = MSG_OK` et arme `onLoopTic = buttonFuncParam`.
   * `updateScheduledGlobalParam()` coupe `display = nullFunc`, écrit `cGlobalScheduledParam->getStr()` dans `fileGlobalScheduledParam` (`"w"`), fixe `msgOk = MSG_OK` et arme `onLoopTic = buttonFuncParam`.
3. **Cas particulier de l'heure été/hiver (`setSummerTime`)** :
   * Si `cDlyParam->get(SUMMER_TIME) != offset`, met à jour `cDlyParam`, sauvegarde via `apply()` et redémarre (`ESP.restart()`) pour que le RTC prenne le nouveau décalage.
   * Si la valeur est inchangée, évite l'écriture flash et le redémarrage, puis arme `onLoopTic = buttonFuncParam` avec `msgOk = MSG_OK`.
4. **Boucle de confirmation** :
   * Au tour suivant de `loop()`, `onLoopTic()` exécute `buttonFuncParam()`, qui rappelle `encoderOutputTask2` ou `encoderSetTime` : le LCD affiche `"set"` (`MSG_OK`) en ligne 3 et `onLoopTic` est remis à `nullFunc`.
5. **Retour automatique par inactivité** :
   * Tant qu'aucun clic ne relance `resetDlyDefaultDisplay()`, l'expiration de `tache_t_defaultDisplay` déclenche `monoDefaultDisplay` ([`src/main.cpp`](../src/main.cpp)), qui planifie `_ioDisplay()` et restaure l'écran d'accueil.
