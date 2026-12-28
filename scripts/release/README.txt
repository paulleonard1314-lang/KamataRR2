Kamata RR2 {version}
====================

(Em portugues: LEIA-ME.txt)

Kamata is a PC version of Ridge Racer V for Windows. This is a modified version of it, with the cars, courses and music of Ridge Racers 2 (PSP), a team career and online races. It is not made or
supported by the author of the original Kamata (github.com/danisandoval/Kamata); it was modified from December 2026 on.
You need your own copy of both games:
- Ridge Racer V, the USA release (SLUS-20002), as a CHD disc image.
- Ridge Racers 2, the European release (UCES-00422, version 1.00), as an ISO or CSO image.

What you need
- Windows 10 or 11, 64-bit, and a graphics card and driver with Direct3D 12.
- Your Ridge Racer V (USA) disc image as a .chd file, and about 8 GB of free space beside kamata.exe for the unpacked disc and what is made of Ridge Racers 2.

First start
1. Unzip this folder anywhere you can write to, and start kamata.exe. (Windows may warn that the program is not signed: choose More info, then Run anyway.)
2. Kamata asks for your CHD once. Choose the file. It is checked and unpacked into a folder called disc beside kamata.exe. You may delete the CHD afterwards.
   You can also drop the .chd file onto kamata.exe.
3. The Ridge Racer 2 setup opens. Choose your Ridge Racers 2 image. It makes the cars, courses and music out of it, once: about an hour with a recent graphics card, several hours without one.
   You can close it and go on at a later start. Until it is done the game has Ridge Racer V alone.
4. The game starts. Later starts go straight in.

Coming from an older version of this one
1. Unzip the new version and copy everything inside its folder over your old folder, replacing the files. Your disc folder, settings, career and replays stay; mods\options.txt goes back to its first values.
2. Start kamata.exe. The Ridge Racer 2 setup opens for a few seconds and makes what is new out of what it made before. It needs no disc, unless the first setup was never finished.

Where things live
Everything is kept in the folder of kamata.exe, so the folder can be moved or copied:
- kamata.ini   your settings (display, sound, rumble, graphics), made with a comment on every key at the first start; the settings menu (Select or F1) changes them for you
- career.kcar  your saved progress
- last_race.krpl  the last race you played
- kamata.log and kamata.prev.log   what the program says; look here first if something is wrong
- disc\        the unpacked game files
- mods\custom_music\   your own songs: copy MP3, OGG, FLAC or WAV files there and start the game again (README.txt in it)
- mods\        the cars, courses, music and options of this version (options.txt), and its team career
- rr2_setup\   the Ridge Racer 2 setup
If that folder cannot be written (for example under Program Files), these go to %APPDATA%\Kamata\Kamata instead.
Nothing about you is sent anywhere. The program makes four kinds of network connection: at the start it asks GitHub for the number of the latest Kamata release (nothing beyond what any HTTPS request carries); if a newer one is out it asks you once whether to update, and only on Yes it downloads that release's zip from GitHub (github.com/paulleonard1314-lang/KamataRR2), checks it against the SHA-256 GitHub gives for it, puts kamata.exe, README.txt, LICENSE and THIRD_PARTY_NOTICES.txt in place of the old ones and starts again (your settings, career, replays, logs and unpacked disc are never touched); the optional download below; and, only while an online room is open, it asks a public STUN server for the address your
friends' PCs can reach, may ask your router to open a port for the room (UPnP), and then the PC of the room's maker and each guest's PC talk directly: they see each other's internet address, so share a room's code only with people you know.
To turn the start-up check off, set check_updates = false in kamata.ini (under [kamata]). Where the program cannot update itself (a folder that cannot be written, kamata-console.exe, Wine or Proton) it offers the download page instead.

Optional: DLAA on NVIDIA cards
Anti-aliasing with DLAA needs NVIDIA's DLSS files, which are not part of this download. If you choose DLAA in kamata.ini (anti_aliasing = dlaa), Kamata asks before downloading
them (about 32 MB) from NVIDIA's Streamline releases on GitHub (github.com/NVIDIA-RTX/Streamline) into a folder beside kamata.exe. Say no and the game uses its own anti-aliasing.
Nothing else is downloaded.

Settings worth knowing (kamata.ini; every key has its own comment there)
- [display] vrr = true   for a G-Sync or FreeSync display: pictures come as fast as the machine draws them, a little under the display's top rate.
- [display] fullscreen_resolution = 1920x1080   switches the display to that resolution while the game is full screen (desktop, the default, switches nothing).
- [display] adapter = Intel   picks a graphics card by name or number; empty, the default, takes the best card that can run Kamata.
- [graphics] lighting = rt   the experimental ray-traced look: the course lit by the sun, the sky and every street lamp (needs a card with ray queries).
- [graphics] texture_filtering = off   turns off the 16x anisotropic filtering of the course's, sky's and cars' textures (on by default: sharper at a distance and along the road; also on the settings menu's Graphics page).
- [graphics] texture_compression = off   keeps the textures uncompressed on the graphics card (on by default: about half the video memory; each load is up to a second longer, while the graphics card compresses them; also on the settings menu's Graphics page).
- [graphics] ray_shadows and ray_reflections = on  the experimental ray-traced sun shadows and reflections.
- [display] extra_chase_camera = true   adds a farther chase camera to the view button: from the car, chase, far chase (also on the settings menu's Display page).
- [display] look_back_car = true   shows your car when you look back, from in front of it (Car in look back on the settings menu's Display page).

More
- kamata.exe --help lists every option; kamata.exe --version says the version.
- Select on the controller or F1 on the keyboard opens the settings menu anywhere; the game pauses while it is open. It opens by itself on the first start.
- The Buttons page of that menu changes the keys and the controller buttons of the race, for each player: OK on a cell, then press the new one. The menus keep their own.
- A steering wheel: the Wheel page of that menu. OK on each row, then turn the wheel to the right, press the pedal or press the button. How far it turns (Wheel lock) and how strong its force feedback is (Wheel force) are on the Controls page.
- Alt+Enter or F11 switches between full screen and a window.
- Two players (VS): the second player uses a second controller, or the keyboard's right half: I J K L to steer and drive, U and O the gears, P is Start, N looks back.
- Licences of the libraries inside Kamata: THIRD_PARTY_NOTICES.txt. Those of the Ridge Racer 2 setup: rr2_setup\licences.

Licence and source
Kamata is free software under the GNU General Public License version 3 (LICENSE in this folder), with an additional permission under its section 7 (LICENSE also holds one for the Mac version's Apple library): Kamata may load NVIDIA's Streamline and DLSS libraries, which you download on your own choice and which are never part of this download. You may use, study, change and share it under those terms.
Source code: {source_line}
This download was built from the commit in COMMIT.txt; the same source is the "Source code" file of the release (scripts/release/BUILDING.md in it says how to build).
