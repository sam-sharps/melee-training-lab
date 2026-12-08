# Pairing fighter recordings

A situation supplies the common starting state. Each variation pairs two fighters’ input recordings, aligned to the same game frames. Either fighter can use the original recording or one from any saved variation in that situation. Melee plays those two input streams together, so the result can change even when one fighter’s inputs are identical.

## Battlefield example

In **Solution**, Marth uses the corrected response against Falco’s actual option. In **What I covered**, Falco takes the option Marth originally expected. To test whether the correction covers both, keep **Solution** as the first comparison. Save a second variation with Marth from **Solution** and Falco from **What I covered**. Both rows should show the same recording for Marth and different recordings for Falco. Repeat with more Falco options to test the same Marth response against each one.

## What a match means

The comparison uses each fighter’s buttons, both sticks, shoulder inputs and frame timing, including the processed inputs used by the game. Sharing a recording says those inputs match. The player can inspect what happened by playing or frame-stepping each pairing. Moving a B press two frames later must give that fighter a distinct recording even if the move still hits.

The original replay and saved variations remain available as sources. A new pairing is a saved variation in its own right. It can be opened, renamed, edited into another variation, or deleted using the existing version controls.
