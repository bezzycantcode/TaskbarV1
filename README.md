# Barsmith

A fully editable taskbar for Windows 10 and 11 (64-bit). It replaces the Windows taskbar while it is running and brings the original back when you exit.

- **Install:** run `Barsmith-Setup.exe`.
- **Edit:** right-click an empty part of the bar and choose *Barsmith settings*.
- **Updates:** Barsmith checks this project every 10 minutes and updates itself. You can turn that off in settings > System.
- **Going back:** settings > System > *Go back to an earlier version*. Every installer is kept in the `versions` folder.
- **Exit:** right-click the bar and choose *Exit*, or press `Ctrl + Alt + Shift + B`.
- **If the Windows taskbar ever goes missing:** Start menu > Barsmith > *Bring back Windows taskbar*.

Settings live in `%APPDATA%\Barsmith\settings.txt`.

## Building it
On Ubuntu: `sudo apt install g++-mingw-w64-x86-64-posix nsis`, then `./build.sh`. The program and installer appear in `out/`.

| File | What it does |
|---|---|
| `src/bar.cpp` | The bar: layout, drawing, clicks, dragging |
| `src/settings.cpp` | The settings window |
| `src/config.cpp` | Settings list, themes, saving and loading |
| `src/apps.cpp` | Running apps, pinned apps, icons |
| `src/popup.cpp` | Menus, tooltips, previews, and the frame for every pop-up window |
| `src/panels.cpp` | The Wi-Fi, sound, battery, time, calendar and system windows |
| `src/controls.cpp` | Talks to Windows for Wi-Fi, sound devices, brightness and power mode |
| `src/shell.cpp` | Hiding and restoring the Windows taskbar; volume, Wi-Fi, battery |
| `src/tray.cpp` | Hidden icons (Discord, Steam and so on) |
| `src/startmenu.cpp` | The Windows key |
| `src/panels_widgets.inl` | Start menu, search, music, weather, notifications, screen time, shelf, brightness and Claude windows |
| `src/finder.cpp` | File and app index, and understanding what you typed |
| `src/winrt.cpp` | What is playing, and Windows notifications |
| `src/spotify.cpp` | Signing in to Spotify and picking songs |
| `src/screentime.cpp` | Time per app and website (saved on the laptop only) |
| `src/weather.cpp` | Weather from Open-Meteo |
| `src/shelf.cpp` | Recent copies and screenshots (memory only) |
| `src/devices.cpp`, `src/brightness.cpp` | Device batteries, screen brightness |
| `src/update.cpp` | The Update button and going back to earlier versions |
| `src/jot.cpp` | Quick notes and to-dos |
| `src/gfx.cpp` | Drawing helpers |
