// Fetches sound and video for MPlayer and passes them on over a port of this PC.
// Sound: YouTube often refuses it for some seconds at first. We wait for it, and go on where we
// were if the connection breaks.
// Video: it comes in pieces of about five seconds. MPlayer asks for each when it needs it, and the
// picture stops until it arrives. We have the next ones ready. VP9 and AV1 come as one file, like the sound.
#pragma once
#include <windows.h>
#include <string>

// Starts listening on this PC only. Returns the address of the sound, empty if impossible.
// Remarks for the log are posted to window as logMsg, with a new std::string* as lParam.
std::string RelayStart(HWND window, UINT logMsg);
// Prepares an HLS video (url is its playlist) and returns the address to give to MPlayer.
std::string RelayVideo(const std::string& url);
// The same for a video that is one large file. If YouTube keeps refusing it, also in the middle, msg is posted to window
// once, with serial as wParam and the error number as lParam (-1 if there was no answer). The relay keeps trying until it
// gets another link for the same file (RelayRenewFilm), or is stopped. After half a minute, msg is posted again.
std::string RelayFilm(const std::string& url, bool mplayer, HWND window, UINT msg, int serial);
void RelayRenewFilm(const std::string& url);
// The same for a live video whose picture and sound come as numbered pieces. The address of the sound goes to *sound.
std::string RelayLive(const std::string& video, const std::string& audio, std::string* sound, HWND window, UINT msg, int serial);
// The same for a live video in H.264, for MPlayer: video and audio are its HLS playlists. MPlayer asks for a
// playlist only once and stops at its end, so it gets one endless stream instead. If a piece is missing, as after
// a long pause, sound and picture would no longer fit. Then msg is posted once, with 0 as lParam.
std::string RelayLiveLists(const std::string& video, const std::string& audio, std::string* sound, HWND window, UINT msg, int serial);
void RelayStopVideo();
// The piece of the video that has the second at in it: from when until when. False if that is not known.
bool RelayPieceAt(double at, double* from, double* to);
// The part of a normal video that has been handed to MPlayer or is ready for it, in seconds: the piece that it is in now,
// from where it began to read. length: of the video. False if that is not known.
bool RelayArrived(double length, double* from, double* to);
// Changes what the address serves. The first piece is fetched at once, and again every second for
// as long as YouTube refuses it (up to ten seconds). Then msg is posted with serial as wParam and
// 0 as lParam, or the server's error number (-1 if there was no answer). Empty url: stop serving.
// If YouTube refuses the sound later on, msg is posted once more with the error number. The relay keeps
// trying until it gets another link for the same sound (RelayRenew) or other sound (RelayOpen).
void RelayOpen(const std::string& url, HWND window, UINT msg, int serial);
void RelayRenew(const std::string& url);
// To be called every second: whether what is playing is close to its end.
void RelaySoundEnds(bool ends);
