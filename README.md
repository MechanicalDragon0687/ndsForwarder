# NDSForwarder
### this takes the place of the Forwarder3-DS java app listed on the gbatemp page

This app will create nds forwarders and install them to the home screen of the 3ds.

* The easiest method of installation will be to download it from Universal Updater. This will include all required files for the sd card as well.
* It is recommended to use full dumps (not trimmed ones) as the current dumping tools on both 3ds and dsi seem to have issues dumping trimmed files (already fixed in development but not released to you guys as of my typing)

## Building

Install the devkitPro `3ds-dev` toolchain. CIA builds additionally require
[`makerom`](https://github.com/3DSGuy/Project_CTR) and
[`bannertool`](https://github.com/diasurgical/bannertool) in `PATH`.

```sh
make 3dsx # ndsForwarder.3dsx
make cia  # ndsForwarder.cia
make all  # both formats
```

The CIA build embeds the same RomFS templates and language files as the 3DSX
build. It is intended for custom-firmware systems with signature patches.


The forwarders created with this app work in conjunction with the nds-boostrap forwarder pack for SD cards [here](https://github.com/RocketRobz/NTR_Forwarder/releases).  Read more about it on the [GBATemp page](https://gbatemp.net/threads/nds-forwarder-cias-for-your-home-menu.426174/)
 
---
DSiWare Template downloaded from http://olmectron.github.io/forwarders/sdcard.(fwd|nds). Thanks to Olmectron for providing templates via their website.

Thanks to Martin Korth for GBATek, which provided pretty much all the information needed about the nds and dsi formats.

Thanks to 3DSGuy and everyone else who contributed to CTR Toolkit (of which, make_cia which is used in Olmectron's forwarder3ds app)

Thanks to RocketRobz and the DS-Homebrew team for all the nds-bootstrap and TWiLightMenu++ stuff. 

Thanks to Evie (pk11) and the Universal Updater folks for helping bring things to the Universal Updater with automatic install of sd card files.

Thanks to Evie also for some code cleanup/proper handling of non-ascii strings

Thanks to Oreo639, Piepie62, Fenrir, and everyone else who helped me in my development career.

Thanks to lifehackerhansol, AnemoMETA, and GanonTheDork for helping me test

Finally, thanks to the DevKitPro team for the toolchain (wintermute et al). Without that, homebrew just wouldn't be a thing.


Anyone else that I forgot to list, it's not you, it's me. Thank you. My progress is a product of the community and all it gives back. Thank everyone for being a part of it and helping.
