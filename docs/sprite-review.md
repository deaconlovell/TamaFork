# Sprite review results (Ber, 2026-12-09)

From the review page (every creature at every stage in sunglasses). B = baby, L = little guy, A = adult.

## For every regenerated baby
No giant "cutesy" eyes: keep babies' eyes somewhat normal looking.

## Notes
- 55 Crowned Hawk: redo the baby; swap the adult and little guy sprites.
- 93 African Civet: (the baby-eyes rule above).
- 150 Asian Elephant: make the inside of the ears pink, like the little guy.
- 265 Solitary Eagle: rename to Bald Eagle.
- 287 Brazil Merganser: rename to Mallard Duck.
- 319 Booby: make it a blue-footed booby.

## Redo (dex: stages)
1 B · 2 B · 3 B · 4 B · 6 B · 11 B · 12 B · 17 B · 18 B · 24 A · 26 L · 31 B A · 32 B · 33 B L · 34 B · 36 B ·
37 B L · 40 L · 44 L A · 46 B · 47 L · 49 B · 51 B · 52 B · 53 B L · 54 B · 55 B · 56 B · 60 B · 65 B L ·
67 B A · 79 B · 80 B · 82 B · 86 B · 93 B · 96 B · 100 B L · 103 A · 110 B · 111 B A · 117 B · 123 A ·
130 B A · 133 B · 134 L · 136 B · 145 B L A · 146 B · 148 L · 150 B A · 169 B L A · 171 B · 172 A · 173 B ·
174 B A · 176 B · 181 B L · 182 B · 190 L · 191 B · 192 B · 195 B L A · 201 B · 205 B · 209 L · 211 B ·
213 B L A · 216 A · 217 B L A · 218 B L A · 219 B · 220 B L · 222 A · 237 B · 257 B L · 262 L · 266 B ·
267 B A · 286 A · 288 L · 317 L · 319 B L A · 351 B · 366 B · 367 B · 368 B A · 372 B L A · 376 B A ·
377 B L · 378 L · 383 A

## Remove from the game
45 48 57 61 62 68 69 72 73 74 76 81 85 88 89 91 92 98 101 106 107 114 116 118 119 121 122 126 127 128
135 137 138 140 141 143 144 152 156 159 161 163 166 167 168 177 179 183 185 186 194 196 197 203 204
212 214 225 226 228 229 230 231 232 233 236 239 240 241 242 243 244 245 246 247 248 249 250 251 252
253 254 255 256 258 259 260 264 268 269 270 271 272 273 274 275 276 279 280 281 283 284 289 292 294
295 296 297 298 299 300 302 303 304 305 306 307 308 309 310 311 312 313 314 315 316 318 322 324 325
326 327 328 329 330 331 332 333 334 335 336 337 338 339 341 342 343 344 345 347 348 349 350 352 353
354 355 356 357 358 359 360 362 363 364 365 370 371 373 374 375 380 381 382 384

## Resize picks (2026-12-09)
Every redo picture was shown as it is and halved-then-doubled ("chunky", so its pixels match the rest).
Ber picked per picture:
- **Resized** (now in tools/sd/chunky.txt, applied by sd_upload.py): 1 B · 12 B · 18 B · 24 A · 36 B · 37 L · 40 L · 51 B · 79 B · 103 A · 111 A · 134 L · 191 B · 192 B · 209 L · 267 B · 383 A
- **Keep the original**: 2 B · 3 B · 44 L · 47 L · 130 B A · 145 A · 148 L · 181 B L · 190 L · 267 A
- **Use the PixelLab redraw, resized**: 146 B · 150 A · 319 A
- **Regenerate altogether** (95 pictures): 4 B · 6 B · 11 B · 17 B · 26 L · 31 B A · 32 B · 33 B L · 34 B · 37 B · 44 A · 46 B · 49 B · 52 B · 53 B L · 54 B · 55 B · 56 B · 60 B · 65 B L · 67 B A · 82 B · 86 B · 93 B · 96 B · 100 B L · 110 B · 111 B · 117 B · 123 A · 133 B · 136 B · 145 B L · 150 B · 169 B L A · 171 B · 172 A · 173 B · 174 B A · 176 B · 182 B · 195 B L A · 201 B · 205 B · 211 B · 213 B L A · 216 A · 217 B L A · 218 B L A · 219 B · 220 B L · 222 A · 237 B · 257 B L · 262 L · 266 B · 286 A · 288 L · 317 L · 319 B L · 351 B · 366 B · 367 B · 368 B A · 372 B L A · 376 B A · 377 B L · 378 L · 383 A
- No pick: 80 B (kept as it is). 383 A is resized for now and still due a regeneration.

## After batch 1 (2026-12-09)
- The 18 redrawn creatures are fine as they are; no more redraws for them. The other ~80 regenerations are on hold (low priority).
- The resize now leaves mood icons (shapes wholly above the creature) exactly as they were.
- Taken out of the game: 31 Scorpion and 383 Qilin (added to firmware/tama/species_pool.h).
- 55 Crowned Hawk: adult and little guy pictures swapped (sd_upload.py's SWAP). 265 is now Bald Eagle and 287 Mallard Duck (gen_species.py's RENAME).

## Batch 2 (2026-12-22)
- Redrawn: every "regenerate altogether" picture left after batch 1 (79). The key poses are in private/sprite-redraw-2 (not in git).
- **New, chunkier**: 52 B · 55 B · 56 B · 60 B · 65 B L · 67 B A · 86 B · 96 B · 100 B L · 110 B · 111 B · 117 B · 145 B · 171 B · 173 B · 176 B · 217 B L · 266 B · 366 B · 377 L
- **Drawn again after a "redo"**: new 53 B · 201 B · 237 B · 368 B; new, chunkier 378 L (a naked cat, not the Egyptian statue).
- **Keep the original**: 211 B (its see-through gaps filled with white: tools/sd/fill_holes.py) · 219 B · 368 A. 205 B (Sloth): no pick on the redo yet, original kept.
- **New**: all the others. 195's baby and little guy are swapped.
- Rule learned: base a baby on its little guy's picture, smaller, not on the old big-headed baby.
