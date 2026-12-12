/**
 * @file parse_util.h
 * @brief Analyse stricte d'une liste d'entiers (contenu des fichiers de paramètres).
 *
 * Un fichier de la flash peut être vide, tronqué ou altéré. atoi() renvoie 0 sans
 * jamais signaler d'erreur, ce qui produisait des paramètres nuls (période de timer = 0
 * donc assert FreeRTOS donc reboot en boucle). Ici tout contenu non numérique est rejeté.
 */
#ifndef PARSE_UTIL_H
#define PARSE_UTIL_H

#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>

/**
 * @brief Lit une liste d'entiers décimaux séparés par un des caractères de seps.
 *
 * Comme strtok, les champs vides sont ignorés. Les espaces autour d'un champ
 * (y compris un '\n' final) sont tolérés.
 *
 * @param s       chaîne à analyser (NULL accepté : retourne false)
 * @param seps    caractères séparateurs (ex: ":")
 * @param out     tableau recevant au plus maxOut valeurs
 * @param maxOut  capacité de out
 * @param count   reçoit le nombre de champs lus (même s'il dépasse maxOut)
 * @return true si TOUS les champs sont des entiers valides (tient dans un int)
 */
inline bool parseIntList(const char* s, const char* seps, int* out, unsigned maxOut, unsigned* count) {
  unsigned n = 0;
  *count = 0;
  if (!s) return false;
  const char* p = s;
  while (*p) {
    while (*p && strchr(seps, *p)) p++;
    if (!*p) break;
    const char* start = p;
    while (*p && !strchr(seps, *p)) p++;
    const char* end = p;
    while (start < end && isspace((unsigned char)*start)) start++;
    while (end > start && isspace((unsigned char)end[-1])) end--;
    if (start == end) continue;
    char tok[16];
    size_t len = (size_t)(end - start);
    if (len >= sizeof(tok)) { *count = n; return false; }
    memcpy(tok, start, len);
    tok[len] = '\0';
    char* e;
    errno = 0;
    long v = strtol(tok, &e, 10);
    if (*e != '\0' || errno == ERANGE || v < INT_MIN || v > INT_MAX) { *count = n; return false; }
    if (n < maxOut) out[n] = (int)v;
    n++;
  }
  *count = n;
  return true;
}

#endif
