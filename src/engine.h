// Spotify's own Web Playback SDK, running in a hidden Microsoft Edge WebView2, so songs play without the Spotify app.
// Everything here may be called from any thread and returns at once; the web view lives on a thread of its own.
#pragma once
#include <string>
namespace engine {
  enum Status{ OFF,STARTING,READY,RECONNECTING,FAILED };
  struct Playing{ bool active=false,paused=true,shuffle=false; int repeat=0; /* 0 off, 1 the list, 2 the song */ double pos=0,dur=0; /* seconds, true at the moment of the call */ std::string uri,from /* linked_from uri, or empty */,ctx,img /* cover url, 128px or larger */; std::wstring title,artist,album; };
  void start(double volume); // 0..1 slider position; does nothing when already running
  void stop();               // closes the browser processes; safe to call twice and at exit
  Status status(); std::wstring message(); /* why it FAILED, in plain words */ std::string device(); /* Spotify's id for this player, empty until READY */
  void toggle(); void resume(); void pause(); void next(); void prev(); void seek(double seconds); void volume(double v);
  // ---- supplied by spotify.cpp ---- called on engine threads, never while the engine holds a lock
  std::string token(bool renew);            // a fresh access token (may take seconds; empty = not signed in or offline). renew = Spotify refused the last one
  void onStatus();                          // status() changed
  void onPlaying(const Playing&);           // the player's state changed
  void onTrouble(const std::wstring& say);  // a short sentence to show, such as a song Spotify could not play
}
