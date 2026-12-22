// Fresh start (decision 130): the Tama as new, keeping what took long to fetch. The pet (without a
// Bestiary entry), the Bestiary, coins, the shop's things, habits, game scores, settings and
// reading history all go. The check-ins (all the cycle data, decision 134), Wi-Fi, the server's settings and the music sync's state stay, and so do
// the songs and books on the card. Then the board restarts into its first-time setup.
#pragma once

void freshStartWipe();   // everything above, without the restart (the tests use this)
void freshStart();       // wipe, then restart
