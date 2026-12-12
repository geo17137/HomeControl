

/**
 * @file simple_param.cpp
 * @brief Implementation of the SimpleParam class for handling and manipulating parameter strings.
 */

#include "simple_param.h"
#include "parse_util.h"

/**
 * @brief Constructs a SimpleParam object.
 *
 * @param initStr Initial parameter string (contenu d'un fichier, peut être vide ou altéré).
 * @param motif Delimiter used to split the parameter string.
 * @param nParam Number of parameters expected.
 * @param defaults Valeurs par défaut (même format), utilisées pour les champs manquants
 *        ou pour tout le contenu si initStr est invalide.
 *
 * Les tampons ont une capacité fixe calculée sur le pire cas (nParam entiers de 11 caractères),
 * et non plus sur la longueur de la chaine initiale : une valeur qui gagne un chiffre
 * ne déborde plus.
 */
SimpleParam::SimpleParam(const char* initStr, const char* motif, unsigned nParam, const char* defaults) {
  _nparam = nParam ? nParam : 1;
  _repaired = false;
  size_t ml = strlen(motif);
  _motif = new char[ml + 1];
  strcpy(_motif, motif);
  _cap = _nparam * (11 + ml) + 1;
  _sparam = new char[_cap];
  _buffer = new char[_cap];
  _param = new int[_nparam];
  for (unsigned i = 0; i < _nparam; i++)
    _param[i] = 0;
  _sparam[0] = '\0';
  _buffer[0] = '\0';

  // 1. Valeurs par défaut
  unsigned n = 0;
  if (defaults)
    parseIntList(defaults, _motif, _param, _nparam, &n);

  // 2. Contenu lu : accepté seulement si tous les champs sont numériques
  int* tmp = new int[_nparam];
  unsigned count = 0;
  bool ok = parseIntList(initStr, _motif, tmp, _nparam, &count) && count > 0;
  if (ok) {
    unsigned m = (count < _nparam) ? count : _nparam;
    for (unsigned i = 0; i < m; i++)
      _param[i] = tmp[i];
    if (count < _nparam)
      _repaired = true;   // champs manquants complétés par les valeurs par défaut
  }
  else {
    _repaired = true;     // vide ou altéré : valeurs par défaut
  }
  delete[] tmp;
  update();
}

/**
 * @brief Destructor for the SimpleParam class.
 */
SimpleParam::~SimpleParam() {
  delete[] _motif;
  delete[] _sparam;
  delete[] _buffer;
  delete[] _param;
  _motif = NULL;
  _sparam = NULL;
  _buffer = NULL;
  _param = NULL;
}

/**
 * @brief Gets the value of a specific parameter.
 *
 * @param numParam Index of the parameter to retrieve.
 * @return int Value of the specified parameter (0 si hors limites).
 */
int SimpleParam::get(int numParam) {
  if (numParam < 0 || numParam >= (int)_nparam)
    return 0;
  return _param[numParam];
}
/**
 * @brief Sets the value of a specific parameter.
 *
 * @param numParam Index of the parameter to set.
 * @param val Value to set the parameter to.
 *
 * This function sets the value of the specified parameter and updates the parameter
 * string to reflect the new value.
 */
void SimpleParam::set(int numParam, int val) {
  if (numParam < 0 || numParam >= (int)_nparam)
    return;
  _param[numParam] = val;
  update();
}
/**
 * @brief Updates the parameter string based on the current parameter values.
 *
 * @return int Always returns 0.
 *
 * Construit la chaine "v0<motif>v1<motif>..." dans _buffer puis la copie dans _sparam.
 * Toutes les écritures sont bornées par la capacité _cap.
 */
int SimpleParam::update() {
  size_t len = 0;
  size_t ml = strlen(_motif);
  _buffer[0] = '\0';
  for (unsigned i = 0; i < _nparam; i++) {
    int n = snprintf(_buffer + len, _cap - len, "%d", _param[i]);
    if (n < 0 || (size_t)n >= _cap - len)
      break;
    len += (size_t)n;
    if (i + 1 < _nparam) {
      if (len + ml >= _cap)
        break;
      memcpy(_buffer + len, _motif, ml);
      len += ml;
    }
  }
  _buffer[len] = '\0';
  memcpy(_sparam, _buffer, len + 1);
  return 0;
}
/**
 * @brief Gets the parameter string.
 *
 * @return char* Pointer to the parameter string.
 */
char* SimpleParam::getStr() {
  return _sparam;
}
/**
 * @brief Sets the parameter string.
 *
 * @param str New parameter string.
 * @return true si appliquée, false si rejetée (vide, non numérique) : état inchangé.
 *
 * Si str contient moins de champs que prévu, seuls les premiers sont modifiés.
 * La chaine retournée par getStr() est toujours la forme canonique : c'est elle
 * qu'il faut écrire en flash, pas le message reçu.
 */
bool SimpleParam::setStr(const char* str) {
  int* tmp = new int[_nparam];
  unsigned count = 0;
  bool ok = parseIntList(str, _motif, tmp, _nparam, &count) && count > 0;
  if (ok) {
    unsigned m = (count < _nparam) ? count : _nparam;
    for (unsigned i = 0; i < m; i++)
      _param[i] = tmp[i];
    update();
  }
  delete[] tmp;
  return ok;
}
/**
 * @brief Prints the parameter string and individual parameters to the Serial.
 *
 * This function prints the parameter string followed by the individual parameter
 * values, separated by commas.
 */
void SimpleParam::print() {
  //Serial.println(_sparam);
  Serial.print(_param[0]);
  for (unsigned i = 1; i < _nparam; i++) {
    Serial.print(',');
    Serial.print(_param[i]);
  }
  Serial.println();
}
