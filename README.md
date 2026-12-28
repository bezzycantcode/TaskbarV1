# Barsmith

A fully editable taskbar for Windows 10 and 11 (64-bit). It replaces the Windows taskbar while it is running and brings the original back when you exit.

- **Install:** run `Barsmith-Setup.exe`.
- **Edit:** right-click an empty part of the bar and choose *Barsmith settings*.
- **Updates:** Barsmith checks this project every 10 minutes and updates itself. You can turn that off in settings > System.
- **Going back:** settings > System > *Go back to an earlier version*. Every installer is kept in the `versions` folder.
- **Exit:** right-click the bar and choose *Exit*, or press `Ctrl + Alt + Shift + B`.
- **If the Windows taskbar ever goes missing:** Start menu > Barsmith > *Bring back Windows taskbar*.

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
| `src/panels.cpp` | The Wi-Fi, sound, battery, time, calendar and system windows |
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
| `src/jot.cpp` | Quick notes and to-dos |
| `src/gfx.cpp` | Drawing helpers |
