// Just enough JSON to read our own Bestiary records and the weather: find a key, step through an
// array, read a number or a string. Each takes a pointer to a value in the text (nullptr is fine:
// it gives nullptr or the default back), so lookups chain: jsonKey(jsonKey(doc, "current"), "temp").
// Pure C++: tested on the desktop.
#pragma once
#include <stddef.h>

const char *jsonKey(const char *obj, const char *key);   // the value of key in the object, or nullptr
const char *jsonAt(const char *arr, int i);              // element i of the array, or nullptr
const char *jsonNext(const char *el);                    // the element after el in its array, or nullptr
const char *jsonEnd(const char *v);                      // just past the value v (to copy it whole), or nullptr
long jsonNum(const char *v, long def = 0);               // a whole number (a fraction is cut off)
double jsonFloat(const char *v, double def = 0);
bool jsonStr(const char *v, char *out, size_t n);        // a string, unescaped (\uXXXX as UTF-8)
int jsonEscape(const char *s, char *out, size_t n);      // s as a JSON string's inside (no quotes); its length
