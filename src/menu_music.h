// The pack's own menu music, looped on a voice beside the title's audio.
#pragma once

namespace ae::menu_music {
void Start();  // nothing to do without music.wav in the pack
void FadeOut();  // for the title's own piece at Save and Exit
void Stop();   // any thread, as the app closes
}
