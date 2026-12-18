/**
 * @file simple_param.h
 * @brief Header file for the SimpleParam class.
 *
 * This file contains the definition of the SimpleParam class, which is used to manage parameters
 * represented in the form "param1<motif>param2<motif>...".
 *
 * @note param = int, motif = string
 *
 * Version durcie : les tampons ont une capacité maximale fixe (nParam entiers de 11 caractères),
 * le contenu lu en flash est validé et remplacé par les valeurs par défaut s'il est altéré.
 */

/**
 * @class SimpleParam
 * @brief A class to manage parameters represented in a specific format.
 *
 * The SimpleParam class allows for the management of parameters represented in the form
 * "param1<motif>param2<motif>...". It provides methods to get and set individual parameters,
 * as well as to retrieve and update the entire parameter string.
 *
 * @note param = int, motif = string
 */

#ifndef SIMPLE_PARAM_H
#define SIMPLE_PARAM_H
#include <Arduino.h>
#include "const.h"

class SimpleParam {
private:
  char* _motif;
  char* _sparam;
  char* _buffer;
  int*  _param;
  unsigned _nparam;
  unsigned _cap;     // capacité en octets (NUL compris) de _sparam et _buffer
  bool _repaired;    // true si le contenu fourni au constructeur était invalide ou incomplet

public:
  /**
   * @brief Construct a new Simple Param object
   *
   * @param str chaine contenant les paramètres (contenu du fichier, éventuellement altéré)
   * @param motif chaine contenant le motif
   * @param nParam nombre de paramètres attendus
   * @param defaults valeurs par défaut utilisées si str est invalide ou incomplet (peut être nullptr)
   */
  SimpleParam(const char* str, const char* motif, unsigned nParam, const char* defaults = nullptr);

  ~SimpleParam();

  SimpleParam(const SimpleParam&) = delete;
  SimpleParam& operator=(const SimpleParam&) = delete;

  /**
   *@brief Get param
   *
   * @param nParam numéro du paramètre
   * @return int valeur du paramtre (0 si le numéro est hors limites)
   */

  int get(int nParam);

  /**
   *@brief modifie un paramètre
   *
   * @param nParam  numéro du paramètre
   * @param val   valeur du paramètre
   */

  void set(int nParam, int val);
  /**
   *@brief Get the Str param
   *
   * @return char*
   */
  char* getStr();
  /**
   *@brief Set the Str param
   *
   * @param str str param
   * @return true si la chaine est valide et appliquée, false si elle est rejetée
   *         (l'état précédent est alors conservé)
   */

  bool  setStr(const char* str);

  /**
   * @return true si le contenu fourni au constructeur a dû être corrigé
   *         (le fichier doit alors être réécrit avec getStr())
   */
  bool  repaired() const { return _repaired; }

  void  print();

private:
  int   update();
};
#endif
