#include "dict.h"
#include <stdio.h>
#include <string.h>
#include "hal.h"

static const uint32_t MAX_ENTRY = 64 * 1024;   // all a key's entries together, at most

bool Dict::open(const char *path) {
  close();
  f = hal_fopen(path);
  if (!f) return false;
  uint8_t h[32];
  size = hal_fsize(f);
  if (hal_fread(f, h, 32) != 32 || memcmp(h, "TDX1", 4) || (h[4] | h[5] << 8) != 1) { close(); return false; }
  auto u32 = [&](int o) { return (uint32_t)h[o] | h[o + 1] << 8 | h[o + 2] << 16 | (uint32_t)h[o + 3] << 24; };
  nKeys = u32(8);
  offsOff = u32(12);
  entOff = u32(16);
  entLen = u32(20);
  if (!nKeys || (uint64_t)offsOff + 4ull * nKeys > size || (uint64_t)entOff + entLen > size) { close(); return false; }
  return true;
}

void Dict::close() {
  if (f) hal_fclose(f);
  f = nullptr;
  nKeys = 0;
}

bool Dict::u32At(uint32_t pos, uint32_t &v) {
  uint8_t b[4];
  if (!hal_fseek(f, pos) || hal_fread(f, b, 4) != 4) return false;
  v = (uint32_t)b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24;
  return true;
}

static bool wordByte(uint8_t c) {   // letters, digits, and the bytes of any non-ASCII letter
  return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c >= 0x80;
}

int Dict::normalize(const char *w, int n, char *out, int max) {
  int k = 0;
  for (int i = 0; i < n && k < max - 1; i++) {
    uint8_t c = (uint8_t)w[i];
    if (c < 0x20) continue;                                      // style codes
    if (c == 0xE2 && i + 2 < n && (uint8_t)w[i + 1] == 0x80 && ((uint8_t)w[i + 2] == 0x99 || (uint8_t)w[i + 2] == 0x98)) {
      out[k++] = '\'';                                           // ’ and ‘
      i += 2;
      continue;
    }
    if (c == 0xE2 && i + 2 < n && (uint8_t)w[i + 1] == 0x80) { i += 2; continue; }   // other quotes, dashes, …
    if (c == 0xC2 && i + 1 < n && (uint8_t)w[i + 1] >= 0xA0) { i++; continue; }      // « » and the like
    if (c >= 'A' && c <= 'Z') c += 32;
    if (c == 0xC3 && i + 1 < n && k < max - 2) {                 // À-Þ (not ×) to à-þ
      uint8_t d = (uint8_t)w[i + 1];
      if (d >= 0x80 && d <= 0x9E && d != 0x97) d += 0x20;
      out[k++] = c;
      out[k++] = d;
      i++;
      continue;
    }
    out[k++] = c;
  }
  out[k] = 0;
  // the punctuation around it, then a trailing 's
  int a = 0;
  while (a < k && !wordByte((uint8_t)out[a])) a++;
  while (k > a && !wordByte((uint8_t)out[k - 1])) k--;
  if (k - a > 2 && out[k - 2] == '\'' && out[k - 1] == 's') k -= 2;
  while (k > a && !wordByte((uint8_t)out[k - 1])) k--;
  memmove(out, out + a, k - a);
  out[k - a] = 0;
  return k - a;
}

bool Dict::find(const char *key, std::string &out) {
  if (!f) return false;
  int kl = strlen(key);
  if (!kl || kl > 100) return false;
  uint8_t rec[200];
  int lo = 0, hi = (int)nKeys - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    uint32_t at;
    if (!u32At(offsOff + 4u * mid, at) || !hal_fseek(f, at)) return false;
    int got = hal_fread(f, rec, sizeof rec);
    if (got < kl + 2) {   // near the end of the file: compare what there is
      int c = memcmp(rec, key, got < kl ? got : kl);
      if (c <= 0) lo = mid + 1; else hi = mid - 1;
      continue;
    }
    int c = memcmp(rec, key, kl + 1);   // the NUL too: a longer key sorts after
    if (c < 0) { lo = mid + 1; continue; }
    if (c > 0) { hi = mid - 1; continue; }
    int n = rec[kl + 1];
    uint32_t offs[32];
    if (n > 32) n = 32;
    if (kl + 2 + 4 * n > got) {   // a long list: read it again
      if (!hal_fseek(f, at + kl + 2) || hal_fread(f, offs, 4 * n) != 4 * n) return false;
    } else memcpy(offs, rec + kl + 2, 4 * n);
    for (int i = 0; i < n; i++) {
      uint32_t len;
      if (offs[i] >= entLen || !u32At(entOff + offs[i], len)) continue;
      if (out.size() + len > MAX_ENTRY) break;
      size_t was = out.size();
      out.resize(was + len);
      if (hal_fread(f, &out[was], len) != (int)len) { out.resize(was); continue; }
      if (out.back() != '\n') out += '\n';
    }
    return !out.empty();
  }
  return false;
}

bool Dict::lookup(const char *w, int n, std::string &out, char *key, int keyMax) {
  out.clear();
  char k[104];
  int kl = normalize(w, n, k, sizeof k);
  if (key && keyMax) snprintf(key, keyMax, "%s", k);
  if (!kl) return false;
  if (find(k, out)) return true;
  if (!strchr(k, '-')) return false;
  for (char *p = k, *dash; *p; p = dash + 1) {   // each part of a hyphenated word
    dash = strchr(p, '-');
    if (dash) *dash = 0;
    if (*p) find(p, out);
    if (!dash) break;
  }
  return !out.empty();
}
