// The connection through which FragFX (crates/fragfx-core/src/studio.rs) controls the running game. AFX_CONTROL names
// its address; without it there is none.
//
// To the game, one line each: a number, a space, and a console command. Our own commands and those that begin with @
// are answered with the same number; the others are not.
//   @open <file>                      loads a demo
//   @jump <tick> <0|1>                1: plays on after it
//   @path <json>                      sets the camera path, as in a path file
//   @show <number>                    goes to this point of the path and pauses
//   @play, @stop                      plays the path from its first point; back to the free camera
//   @flight [<name> <value>] ...      sets how the camera flies; what is not named gets its usual value
//   @views <map> <json>               sets the stored views of a map, as in a file of views
//   @layers <layer>|<layer> ...       sets the layers, each as in a job plan
//   @pick <0|1>                       waits for a click in the game's window, and tells what is there
//   @variables <name>=<value>,...     sets the game's variables for recordings, or none
//   @watch <0|1> <0|1>                whether to tell the last kills, and the last sounds
//   @record <fps> <slow> <preset> <file>
// From the game, one JSON object each, with one of: hello, state, path, answer, recorded, key,
// kills, sounds, flight, views, picked.
#pragma once
#include <cstddef>

namespace control {
void OnTick();
bool RecordKey(); // false if nobody is connected
void OnExit();
} // namespace control
