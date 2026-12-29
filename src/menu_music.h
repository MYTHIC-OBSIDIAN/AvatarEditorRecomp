// The pack's own menu music, looped on a voice beside the title's audio.
#pragma once

namespace ae::menu_music {
void Start();  // nothing to do without music.wav in the pack
void Stop();   // any thread, as the app closes
}
