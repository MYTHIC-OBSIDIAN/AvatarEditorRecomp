<p align="center">
  <img src="assets/ae.png" width="2554" alt="AE recomp png">
</p>

# AvatarEditorRecomp

This is a stripped-down fork of [panedivitasei/AvatarEditorRecomp](https://github.com/panedivitasei/AvatarEditorRecomp) without the Guide, achievements or the store, with its own menu artwork, and with a wardrobe that comes from your closet first. It builds against the public ReXGlue SDK alone.

An unofficial PC port of the Fall 2010 Kinect-preview Avatar Editor created through static recompilation using the [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk).

This project doesn't include the Avatar Editor or assets. You must provide a copy of the Avatar Editor and assets.

## Features

**Search**  
Press Y, or `F`, in an item list to search it. A controller spells with the D-pad.

**Native rendering**  
Renders through a native D3D12 renderer.

**Input**  
XInput controller, keyboard and mouse. The button hints follow whichever was used last, with pictures from `make_art.py --glyphs` and `--keys`.

**Menu artwork**  
The menus take their pictures from `menuart.pack` beside the exe, drawn by `tools/menuart/make_art.py` from a background picture and a folder of controller buttons of your choice. `--music` puts a track of yours in place of the menu music. Without the pack the menus keep their original look.

**Closet first**  
Change My Style offers the items in your closet. The console's own clothes appear only for clothing types your closet has nothing for on that body type, such as shoes. Tiles with nothing to show are hidden.

**Fullscreen toggle**  
Press `F11` to toggle between window and fullscreen modes.

## Companion Tool
[Avatar Aura](https://github.com/panedivitasei/avatar-aura): Import items into the Avatar Editor. Or pose, animate and export your avatar as a 3D model.

## Building

See [BUILDING.md](BUILDING.md). 

## Config

Settings can be configured via `avatareditor.toml`

- `Documents\JMstudios\userdata\Avatar Editor`, save data 
- `userdata\Avatar\Manifest\avatar_manifest.bin`, the saved avatar
- `userdata\Avatar\Manifest\gamerpic.png`, the saved AE gamer pic 

## Credits

- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk)
- [Xenia](https://xenia.jp) 
- [UnleashedRecomp](https://github.com/hedge-dev/UnleashedRecomp)
- [XenosRecomp](https://github.com/hedge-dev/XenosRecomp)
- [plume](https://github.com/renderbag/plume)
- [360css](https://github.com/Tarmo1/360css)

Special thanks to [Sherlyn](https://x.com/sherlyn_marsh) for the original artwork. 

