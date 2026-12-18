/*
   Écriture/lecture d'un fichier (LITTLEFS) sur ESP32
*/
#include <Arduino.h>
#include <Preferences.h>
#include <freertos/semphr.h>
#ifndef  __FILE_H
#include "files.h"

// Le formatage reste autorisé en dernier recours (premier démarrage d'une flash vierge),
// mais seulement après 3 essais de montage sans formatage, et il est compté en NVS.
#define FORMAT_LITTLEFS_IF_FAILED true

static bool fsMounted = false;

/*
 * Accès concurrents : le VFS protège LittleFS lui-même, mais pas l'objet FileLittleFS
 * (membre `file` partagé par toutes les méthodes) : deux tâches appelant writeFile()
 * sur le même objet s'écraseraient mutuellement le descripteur et pourraient laisser
 * un fichier ouvert ou tronqué. Un verrou récursif unique (créé au premier montage,
 * donc avant toute autre tâche) sérialise tous les accès. Il n'est jamais pris
 * depuis une ISR, et rien ne prend un autre verrou pendant qu'on le tient.
 */
static SemaphoreHandle_t fsMutex = NULL;

struct FsLock {
  FsLock()  { if (fsMutex) xSemaphoreTakeRecursive(fsMutex, portMAX_DELAY); }
  ~FsLock() { if (fsMutex) xSemaphoreGiveRecursive(fsMutex); }
};

/**
 * @brief Lit un compteur d'évènements conservé en NVS
 */
uint32_t FileLittleFS::counter(const char* key) {
  Preferences p;
  uint32_t v = 0;
  // Ouvrir en lecture/écriture pour créer le namespace "homectrl" s'il n'existe
  // pas encore (évite le log "[E] nvs_open failed: NOT_FOUND" avant le 1er countEvent).
  if (p.begin("homectrl", false)) {
    v = p.getUInt(key, 0);
    p.end();
  }
  return v;
}

/**
 * @brief Incrémente un compteur d'évènements conservé en NVS
 */
void FileLittleFS::countEvent(const char* key) {
  Preferences p;
  if (p.begin("homectrl", false)) {
    p.putUInt(key, p.getUInt(key, 0) + 1);
    p.end();
  }
}

/**
 * @brief Monte LittleFS.
 *  Un échec de montage peut être transitoire (alimentation instable au démarrage) :
 *  on réessaie sans formater avant de se résoudre à effacer toute la partition.
 */
static bool mountFs() {
  if (fsMounted)
    return true;
  if (fsMutex == NULL)
    fsMutex = xSemaphoreCreateRecursiveMutex();
  for (int i = 0; i < 3; i++) {
    if (LittleFS_.begin(false)) {
      fsMounted = true;
      return true;
    }
    delay(200);
  }
  Serial.println("LITTLEFS mount failed 3x -> format");
  FileLittleFS::countEvent("fsfmt");
  if (LittleFS_.begin(FORMAT_LITTLEFS_IF_FAILED)) {
    fsMounted = true;
    return true;
  }
  Serial.println("LITTLEFS format failed");
  return false;
}

/**
 * @brief Construct a new File Little F S:: File Little F S object
 *
 * @param name
 */
FileLittleFS::FileLittleFS(const char *name) {
  // path est renseigné avant le montage : il ne reste jamais indéterminé
  snprintf(path, sizeof(path), "%s", name);
  if (!mountFs()) {
    Serial.println("LITTLEFS Mount Failed");
    return;
  }
}
/**
 * @brief Ouvre un fichier existant
 *
 * @param mode
 * @return true fichier ouvert
 * @return false
 */
bool FileLittleFS::open(const char *mode) {
  FsLock lock;
  file = LittleFS_.open(path, mode);
  return file ? true : false;
}
/**
 * @brief Ecrit un fichier text
 *
 * @param message (char*) text à mémoriser
 * @param mode "w"
 * @return true si la totalité du message a été écrite
 */
boolean FileLittleFS::writeFile(const char *message, const char* mode) {
  FsLock lock;
  bool ok = false;
  file = LittleFS_.open(path, mode);
  if (file) {
    size_t len = strlen(message);
    ok = (file.print(message) == len);
    file.close();
  }
  if (!ok)
    Serial.println("Erreur ecriture");
  return ok;
}
/**
 * @brief Ecrit un fichier text
 *
 * @param message (String) text à mémoriser
 * @param mode "w"
 * @return true si la totalité du message a été écrite
 */
boolean FileLittleFS::writeFile(String message, const char *mode) {
  FsLock lock;
  bool ok = false;
  file = LittleFS_.open(path, mode);
  if (file) {
    ok = (file.print(message) == message.length());
    file.close();
  }
  if (!ok)
    Serial.println("Erreur ecriture");
  return ok;
}

// Liste des fichiers présents
// void FileLittleFS::listDir() {
//
// }

/**
 * @brief lecture d'un fichier
 *
 * @return String contenu du fichier ("" si absent)
 */
String FileLittleFS::readFile() {
  FsLock lock;
  file = LittleFS_.open(path, "r");
  if (!file)
    return String();
  String content = file.readString();
  file.close();
  return content;
}

/**
 * @brief Lit un fichier dans buffer (tronque à cap-1 caractères)
 * @param buffer de sortie
 * @param cap capacité de buffer (NUL compris)
 * @return nombre de caractères copiés
 */
size_t FileLittleFS::readFile(char* buffer, size_t cap) {
  FsLock lock;
  if (!buffer || cap == 0)
    return 0;
  String content = readFile();
  size_t n = content.length();
  if (n >= cap)
    n = cap - 1;
  memcpy(buffer, content.c_str(), n);
  buffer[n] = '\0';
  return n;
}


boolean FileLittleFS::exist(const char *name) {
  FsLock lock;
  return LittleFS_.exists(name);
}

boolean FileLittleFS::exist() {
  FsLock lock;
  return LittleFS_.exists(path);
}

void FileLittleFS::rmFile() {
  FsLock lock;
  LittleFS_.remove(path);
}

void FileLittleFS::rmFile(const char *path) {
  FsLock lock;
  LittleFS_.remove(path);
}

void FileLittleFS::rmDir(const char *dir) {
  FsLock lock;
  LittleFS_.rmdir(dir);
}

void FileLittleFS::mkDir(const char *dirName) {
  FsLock lock;
  LittleFS_.mkdir(dirName);
}

void FileLittleFS::close() {
  FsLock lock;
  file.close();
}


size_t FileLittleFS::fileSize() {
  FsLock lock;
  auto file = LittleFS_.open(path, "r");
  if (!file)
    return 0;
  size_t filesize = file.size();
  // Don't forget to clean up!
  file.close();
  return filesize;
}



#endif
