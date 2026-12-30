# Barsmith

A fully editable taskbar for Windows 10 and 11 (64-bit). It replaces the Windows taskbar while it is running and brings the original back when you exit.

- **Install:** run `Barsmith-Setup.exe`.
- **Edit:** right-click an empty part of the bar and choose *Barsmith settings*.
- **Updates:** Barsmith checks this project every 10 minutes and updates itself. You can turn that off in settings > System.
- **Approved updates:** once an approval key is set up, Barsmith only installs updates that key has signed, so getting into the GitHub account is not enough to change your computer. The key is made in settings > System > Approve updates and stays on the laptop of whoever makes Barsmith. `tools/accept-approval.py` checks an approval before it is published. After publishing a version, give its maker the code (the first 20 characters of the SHA-256 of its installer) to compare; nobody gets the version until its `signature.txt` is published.
- **Going back:** settings > System > *Go back to an earlier version*. Every installer is kept in the `versions` folder.
- **Exit:** right-click the bar and choose *Exit*, or press `Ctrl + Alt + Shift + B`.
- **If the Windows taskbar ever goes missing:** Start menu > Barsmith > *Bring back Windows taskbar*.

## The look

- **Themes** are a starting point: see-through glass that bends your wallpaper, frosted glass, plain black, plain white and more. Every colour, size and corner can be changed afterwards.
- **Glass** (settings > Bar) can be frosted, clear or liquid, with its own blur, bend and shine.
- **Cards** (settings > Buttons and apps) put each widget on its own rounded tile. App icons can sit on cards too, or all take one colour.
- **Layouts** (settings > Widgets) save the whole bar under a name. Switch from the bar's right-click menu. Pinned apps are shared by all of them.
- Drag an empty part of the bar to the top or bottom of the screen to move it.

## Widgets

Switch them on in settings > Widgets, then drag them where you want them.

- **Time, focus and weather:** focus timer, flip clock, analogue clock, world clocks, sunrise and sunset, next hours, next days, weather card, the day at a glance, next to-dos.
- **This computer:** processor, memory, busiest apps, Task Manager, storage, internet speed, quick switches, microphone, power, recycle bin.

## Names

Right-click anything on the bar and choose Rename. Websites installed as apps by Brave, Chrome and the like open as themselves, not as the browser, and get their own name the next time they are open.

## Boxes behind widgets

Drag the left or right edge of a box on the bar to stretch it over its neighbours or make it shorter. Right-click an item to put a box behind it or take it away. Settings > Buttons and apps has the colours, the rounding and a reset.

## Laptop settings

The grey gear on the bar opens the normal Windows settings. The blue gear opens the Barsmith settings.

## Folders
- **Make one:** drag a pinned app on to the middle of another and let go. Type a name and press Enter.
- **Add or take out:** drag an app on to a folder, or open the folder and drag the app back to the bar.
- **Rename or ungroup:** right-click the folder. Clicking the name in an open folder also renames it.
- **Move an app without making a folder:** drop it between two apps.

## Music
Songs play inside Barsmith, without the Spotify app. This needs Spotify Premium and Microsoft Edge WebView2, which Windows 11 already has. Without them, Barsmith controls the Spotify app instead.

- **Connect:** click the music note on the bar, then *Connect Spotify*, and follow the three steps. In Spotify's developer page, tick **Web API** and **Web Playback SDK**.
- **Connected with an older version?** Click *Allow* at the top of the music window once.
- **Search:** open the music window and start typing. Your own playlists come first, then all of Spotify.
- **Keyboard:** Tab and the arrow keys move, Enter plays, Esc goes back. Media keys and your own shortcuts work everywhere (music window > sliders button).

The music window is modelled on [Aux](https://github.com/ahizechi/Aux); see `THIRD-PARTY.md`.

Settings live in `%APPDATA%\Barsmith\settings.txt`.

## Building it
On Ubuntu: `sudo apt install g++-mingw-w64-x86-64-posix nsis`, then `./build.sh`. The program and installer appear in `out/`.

| File | What it does |
|---|---|
| `src/bar.cpp` | The bar: layout, drawing, clicks, dragging |
| `src/settings.cpp` | The settings window |
| `src/config.cpp` | Settings list, themes, saving and loading |
| `src/apps.cpp` | Running apps, pinned apps, folders, icons |
| `src/popup.cpp` | Menus, tooltips, previews, and the frame for every pop-up window |
| `src/panels.cpp` | The Wi-Fi, sound, battery, time, date and system windows |
| `src/controls.cpp` | Talks to Windows for Wi-Fi, sound devices, brightness and power mode |
| `src/shell.cpp` | Hiding and restoring the Windows taskbar; volume, Wi-Fi, battery |
| `src/tray.cpp` | Hidden icons (Discord, Steam and so on) |
| `src/startmenu.cpp` | The Windows key |
| `src/panels_widgets.inl` | Start menu, search, weather, notifications, screen time, shelf, brightness and Claude windows |
| `src/finder.cpp` | File and app index, and understanding what you typed |
| `src/winrt.cpp` | What is playing, and Windows notifications |
| `src/spotify.cpp` | Signing in to Spotify, playlists, search, and what plays |
| `src/engine.cpp` | Spotify's own web player in a hidden WebView2, so songs play inside Barsmith |
| `src/panels_music.inl` | The music window |
| `src/screentime.cpp` | Time per app and website (saved on the laptop only) |
| `src/weather.cpp` | Weather from Open-Meteo |
| `src/shelf.cpp` | Recent copies and screenshots (memory only) |
| `src/devices.cpp`, `src/brightness.cpp` | Device batteries, screen brightness |
| `src/update.cpp` | The Update button and going back to earlier versions |
| `src/signing.cpp`, `src/signing.h` | Signing and checking updates, and the public key |
| `src/jot.cpp` | Quick notes and to-dos |
| `src/gfx.cpp` | Drawing helpers |
