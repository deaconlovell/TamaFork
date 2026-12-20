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

const char *jsonEnd(const char *v) { return v ? skip(v) : nullptr; }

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

static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

bool jsonStr(const char *p, char *out, size_t n) {
  p = ws(p);
  if (n) out[0] = 0;
  if (!p || *p != '"' || !n) return false;
  size_t k = 0;
  auto put = [&](char c) { if (k + 1 < n) out[k++] = c; };
  for (p++; *p && *p != '"'; p++) {
    if (*p != '\\' || !p[1]) { put(*p); continue; }
    char e = *++p;
    if (e == 'n') put('\n');
    else if (e == 't') put('\t');
    else if (e == 'r') put('\r');
    else if (e == 'b') put('\b');
    else if (e == 'f') put('\f');
    else if (e == 'u') {   // \uXXXX: as UTF-8 (a surrogate half becomes ?)
      unsigned v = 0;
      int i = 0;
      for (; i < 4 && hexv(p[1 + i]) >= 0; i++) v = v * 16 + hexv(p[1 + i]);
      p += i;
      if (i < 4 || (v >= 0xD800 && v < 0xE000)) put('?');
      else if (v < 0x80) put((char)v);
      else if (v < 0x800) { put((char)(0xC0 | v >> 6)); put((char)(0x80 | (v & 63))); }
      else { put((char)(0xE0 | v >> 12)); put((char)(0x80 | ((v >> 6) & 63))); put((char)(0x80 | (v & 63))); }
    } else put(e);
  }
  out[k] = 0;
  return true;
}

int jsonEscape(const char *s, char *out, size_t n) {
  size_t k = 0;
  auto put = [&](char c) { if (k + 1 < n) out[k++] = c; };
  for (; *s; s++) {
    unsigned char c = (unsigned char)*s;
    if (c == '"' || c == '\\') { put('\\'); put((char)c); }
    else if (c == '\n') { put('\\'); put('n'); }
    else if (c < 0x20) {
      static const char *H = "0123456789abcdef";
      put('\\'); put('u'); put('0'); put('0'); put(H[c >> 4]); put(H[c & 15]);
    } else put((char)c);
  }
  if (n) out[k] = 0;
  return (int)k;
}
