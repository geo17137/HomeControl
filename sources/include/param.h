/*
  Classe permettant d'extraire les paramètres temporels
  de la chaine de caractères param
*/
#ifndef PARAM_H
#define PARAM_H
#include <Arduino.h>
#include "const.h"

class ItemParam {
  public:
  int enable;
  int HMin;
  int MMin;
  int HMax;
  int MMax;

public:
  ItemParam() {
    HMax = HMin = MMax = MMin = enable = 0;
  }
  void print();
};

/**
 * @class Param
 * @brief A class to manage parameters and their string representation.
 *
 * This class provides methods to get, set, and update parameters, as well as
 * to convert them to and from a string representation.
 *
 * Version durcie : toute chaine reçue (fichier ou MQTT) est validée avant d'être
 * copiée (longueur, nombre de champs, plages) ; la chaine interne est toujours
 * régénérée sous forme canonique par updateStringParam().
 */
class Param {
  ItemParam _param[N_PARAM]; ///< Array of parameters.
  // +18 : marge pour les champs à 3 chiffres (compteur de jours stocké dans MMax)
  char _sparam[(TAILLE_PLAGE * N_PLAGES * N_DEVICES) + 18]; ///< String containing the parameters.
  bool _repaired;

public:
  /**
   * @brief Constructor that initializes the parameters from a string.
   * @param param A string containing the initial parameters (contenu du fichier).
   * @param defaults Valeurs par défaut utilisées si param est invalide (peut être nullptr).
   */
  Param(const char* param, const char* defaults = nullptr);

  /**
   * @return true si le contenu fourni au constructeur était invalide
   *         (le fichier doit alors être réécrit avec getStr())
   */
  bool repaired() const { return _repaired; }

  /**
   * @brief Get a parameter at a specific index and time.
   * @param nParam The index of the parameter.
   * @param timeSet The time associated with the parameter.
   * @return The parameter at the specified index and time.
   */
  ItemParam get(int nParam, int timeSet);

  /**
   * @brief Set a parameter at a specific index and time.
   * @param nParam The index of the parameter.
   * @param timeSet The time associated with the parameter.
   * @param ItemParam The parameter to set.
   */
  void set(int nParam, int timeSet, ItemParam ItemParam);

  /**
   * @brief Get the string representation of the parameters.
   * @return A pointer to the string containing the parameters.
   */
  char* getStr();

  void printStrParam();

  /**
   * @brief Set the parameters from a string.
   * @param str A string containing the parameters.
   * @return true si la chaine est valide et appliquée, false sinon (état inchangé).
   */
  bool setStr(const char* str);

  /**
   * @brief Update the string representation of the parameters.
   * @param param doit être le pointeur retourné par getStr()
   * @return false si la représentation ne tient pas dans le tampon (param inchangé)
   */
  bool updateStringParam(char* param);

  /**
   * @brief Print the parameters.
   */
  void print();
};

#endif
