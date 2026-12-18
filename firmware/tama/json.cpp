#include "json.h"
#include <stdlib.h>
#include <string.h>

static const char *ws(const char *p) {
  while (p && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++;
  return p;
}
static const char *skip(const char *p) {   // past one value
  p = ws(p);
  if (!p || !*p) return nullptr;
  if (*p == '"') {
    for (p++; *p && *p != '"'; p++) if (*p == '\\' && p[1]) p++;
    return *p ? p + 1 : nullptr;
  }
  if (*p == '{' || *p == '[') {
    int depth = 0;
    for (; *p; p++) {
      if (*p == '"') { p = skip(p); if (!p) return nullptr; p--; continue; }
      if (*p == '{' || *p == '[') depth++;
      else if (*p == '}' || *p == ']') { if (--depth == 0) return p + 1; }
    }
    return nullptr;
  }
  while (*p && *p != ',' && *p != '}' && *p != ']') p++;
  return p;
}

const char *jsonKey(const char *p, const char *key) {
  p = ws(p);
  if (!p || *p != '{') return nullptr;
  p++;
  size_t kl = strlen(key);
  while (true) {
    p = ws(p);
    if (!p || *p != '"') return nullptr;
    const char *k = p + 1;
    const char *after = skip(p);
    if (!after) return nullptr;
    bool hit = (size_t)(after - 1 - k) == kl && !strncmp(k, key, kl);
    p = ws(after);
    if (*p != ':') return nullptr;
    p = ws(p + 1);
    if (hit) return p;
    p = ws(skip(p));
    if (!p || *p != ',') return nullptr;
    p++;
  }
}

const char *jsonAt(const char *p, int i) {
  p = ws(p);
  if (!p || *p != '[') return nullptr;
  p = ws(p + 1);
  if (*p == ']') return nullptr;
  for (int k = 0; k < i; k++) {
    p = ws(skip(p));
    if (!p || *p != ',') return nullptr;
    p = ws(p + 1);
  }
  return p;
}

const char *jsonNext(const char *el) {
  const char *p = ws(skip(el));
  if (!p || *p != ',') return nullptr;
  return ws(p + 1);
}

static bool isNum(const char *p) { return p && ((*p >= '0' && *p <= '9') || *p == '-'); }
long jsonNum(const char *p, long def) {
  p = ws(p);
  return isNum(p) ? strtol(p, nullptr, 10) : def;
}
double jsonFloat(const char *p, double def) {
  p = ws(p);
  return isNum(p) ? strtod(p, nullptr) : def;
}

bool jsonStr(const char *p, char *out, size_t n) {
  p = ws(p);
  if (n) out[0] = 0;
  if (!p || *p != '"' || !n) return false;
  size_t k = 0;
  for (p++; *p && *p != '"'; p++) {
    if (*p == '\\' && p[1]) p++;
    if (k + 1 < n) out[k++] = *p;
  }
  out[k] = 0;
  return true;
}
