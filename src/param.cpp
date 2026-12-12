
/**
 * @file param.cpp
 * @brief Implementation of the Param and ItemParam classes for handling parameter settings.
 */
#include "param.h"
#include "parse_util.h"

// Nombre total de valeurs entières dans la chaine : N_PARAM plages x 5 champs
#define PARAM_NB_VALUES ((N_PARAM) * (N_ITEMS_PLAGE))

/**
 * @brief Prints the ItemParam object in the format enable:HMin:MMin:HMax:MMax.
 */
void ItemParam::print() {
  static char temp[48];
  snprintf(temp, sizeof(temp), "%d:%02d:%02d:%02d:%02d\n",enable,HMin,MMin,HMax,MMax);
  Serial.print(temp);
}
/**
 * @brief Constructs a Param object and initializes it with the given parameter string.
 *
 * @param param The parameter string to initialize the object with (contenu du fichier).
 * @param defaults Valeurs par défaut si param est invalide.
 */
Param::Param(const char* param, const char* defaults) {
  _sparam[0] = '\0';
  _repaired = false;
  if (!setStr(param)) {
    _repaired = true;
    if (!(defaults && setStr(defaults))) {
      // Aucune valeur exploitable : tout à zéro (rien n'est programmé)
      for (int i = 0; i < N_PARAM; i++)
        _param[i] = ItemParam();
      updateStringParam(_sparam);
    }
  }
}

/**
 * Print on serial param data
 */
void Param::printStrParam() {
  int j = 1;
  for (int i = 0; i < N_DEVICES * TAILLE_PLAGE * N_PLAGES - 1; i++) {
    Serial.print(_sparam[i]);
    if (((i == (TAILLE_PLAGE * N_PLAGES * j) - 1) ||
         (i == (TAILLE_PLAGE * N_PLAGES * j))) &&
          i != 0) {
      Serial.println();
      j++;
    }
  }
  Serial.println();
}

/**
 *@brief
 *
 * @param numParam  0..4
 * @param timeSet  0..4
 * @return ItemParam item de la forme 0:00:00:00:00
 */
ItemParam Param::get(int numParam, int timeSet) {
  int idx = (numParam * N_PLAGES) + timeSet;
  if (idx < 0 || idx >= N_PARAM)
    return ItemParam();
  return _param[idx];
}

/**
 *@brief
 *
 * @param numParam 0..4
 * @param timeSet  0..4
 * @param itemParam item de la forme 0:00:00:00:00
 */
void Param::set(int numParam, int timeSet, const ItemParam itemParam) {
  int idx = (numParam * N_PLAGES) + timeSet;
  if (idx < 0 || idx >= N_PARAM)
    return;
  _param[idx] = itemParam;
}

/**
 *@brief Initialise la chaine des paramètres à partir d'une autre chaine
         Met à jour l'objet

  Format attendu : 0:00:00:00:00:0:00:00:00:00:0:00:00:00:00...
                   <---Plage---> <---Plage---> <---Plage--->...
  La chaine est rejetée (et l'objet laissé inchangé) si :
   - elle ne tient pas dans le tampon interne,
   - un champ n'est pas un entier,
   - le nombre de champs n'est pas exactement N_PARAM * 5,
   - un champ est hors plage (enable 0..9, autres 0..999).
 *
 * @param str chaine d'init
 * @return true si appliquée
 */
bool Param::setStr(const char* str) {
  int v[PARAM_NB_VALUES];
  unsigned n = 0;
  if (!str || strlen(str) >= sizeof(_sparam))
    return false;
  if (!parseIntList(str, ":", v, PARAM_NB_VALUES, &n) || n != PARAM_NB_VALUES)
    return false;
  for (int i = 0; i < PARAM_NB_VALUES; i++) {
    int maxVal = (i % N_ITEMS_PLAGE == 0) ? 9 : 999;
    if (v[i] < 0 || v[i] > maxVal)
      return false;
  }
  ItemParam backup[N_PARAM];
  for (int i = 0; i < N_PARAM; i++)
    backup[i] = _param[i];
  for (int i = 0; i < N_PARAM; i++) {
    _param[i].enable = v[i * N_ITEMS_PLAGE + 0];
    _param[i].HMin   = v[i * N_ITEMS_PLAGE + 1];
    _param[i].MMin   = v[i * N_ITEMS_PLAGE + 2];
    _param[i].HMax   = v[i * N_ITEMS_PLAGE + 3];
    _param[i].MMax   = v[i * N_ITEMS_PLAGE + 4];
  }
  if (!updateStringParam(_sparam)) {
    for (int i = 0; i < N_PARAM; i++)
      _param[i] = backup[i];
    return false;
  }
  return true;
}
/**
 *@brief Met à jour la chaine param avec le contenu de l'objet correspond
 *       Utilisation updateStringParam(cParam->getStr())
 *
 * @param param chaine à initialiser (doit être getStr() : capacité = tampon interne)
 * @return false si la représentation ne tient pas dans le tampon (param inchangé)
 */
bool Param::updateStringParam(char* param) {
  char tmp[sizeof(_sparam)];
  size_t len = 0;
  for (int i = 0; i < N_DEVICES; i++) {
    for (int j = 0; j < N_PLAGES; j++) {
      ItemParam itemParam = get(i, j);
      int n = snprintf(tmp + len, sizeof(tmp) - len, "%d:%02d:%02d:%02d:%02d:",
        itemParam.enable,
        itemParam.HMin,
        itemParam.MMin,
        itemParam.HMax,
        itemParam.MMax);
      if (n < 0 || (size_t)n >= sizeof(tmp) - len)
        return false;
      len += (size_t)n;
    }
  }
  // Supprimer le ':' en fin de chaine
  if (len > 0)
    tmp[len - 1] = '\0';
  else
    tmp[0] = '\0';
  memcpy(param, tmp, len ? len : 1);
  return true;
}

/**
 *@brief Retourne la représention des paramètres sous forme de chaine
 *
 * @return char* chaine des paramètres
 */
char* Param::getStr() {
  return _sparam;
}
/**
 * @brief Prints the parameters in a formatted manner.
 */
void Param::print() {
  int j = 0;
  for (int i = 0; i < N_PARAM; i++) {
    if (i % N_PLAGES == 0)
      Serial.printf("------%d------\n", j++);
    _param[i].print();
  }
}
