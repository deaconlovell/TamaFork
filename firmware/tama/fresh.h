// Fresh start (decision 130): the Tama as new, keeping what took long to fetch. The pet (without a
// Bestiary entry), the Bestiary, coins, the shop's things, habits, check-ins, game scores, settings
// and reading history all go. Wi-Fi, the server's settings and the music sync's state stay, and so do
// the songs and books on the card. Then the board restarts into its first-time setup.
#pragma once

void freshStartWipe();   // everything above, without the restart (the tests use this)
void freshStart();       // wipe, then restart
