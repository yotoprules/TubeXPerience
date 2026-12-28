// What TubeXPerience and its toolbar in the taskbar say to each other. Included by both.
//
// The toolbar is a DLL that Windows Explorer loads, so it can be older or newer than the TubeXPerience that runs: a DLL
// that Explorer has loaded stays until Explorer ends. So never change or remove anything here, only add at the end.
//
// TubeXPerience sends its state with WM_COPYDATA. The toolbar answers with the registered message below, posted to
// TubeXPerience's window: wParam says what, lParam is a number for it. The same message goes the other way for LEAVE.

#define TOOLBAR_CLSID L"{6E0D3C1B-52A7-4F0E-9B1D-7C35A8E4F216}"
#define TOOLBAR_CLASS L"TxpToolbar"                // of the toolbar's window
#define TOOLBAR_APP L"TubeXPerience"               // the class of TubeXPerience's window
#define TOOLBAR_MESSAGE L"TubeXPerience toolbar"
#define TOOLBAR_PROGRAM L"Program"                 // the value below the CLSID that says where TubeXPerience.exe is

enum { TOOLBAR_STATE = 0x31505854 };               // dwData of WM_COPYDATA

enum {
    TOOLBAR_HELLO = 1,                 // lParam: the toolbar's window, which wants to know the state
    TOOLBAR_OPEN,                      // bring the window to the front
    TOOLBAR_TOGGLE, TOOLBAR_STOP, TOOLBAR_PREVIOUS, TOOLBAR_NEXT,
    TOOLBAR_SEEK,                      // lParam: seconds
    TOOLBAR_VOLUME,                    // lParam: 0 to 100
    TOOLBAR_LEAVE = 100,               // to the toolbar: go out of the taskbar
};

enum {
    TOOLBAR_RUNS = 1,                  // not set: TubeXPerience is closing
    TOOLBAR_VIDEO = 2,                 // a video is open, though it may not have started yet
    TOOLBAR_CAN_TOGGLE = 4,
    TOOLBAR_PLAYING = 8,               // so the button shows Pause
    TOOLBAR_CAN_SEEK = 16,
    TOOLBAR_HAS_NEXT = 32,
    TOOLBAR_LIVE = 64,
    TOOLBAR_DARK = 128,                // the colors that TubeXPerience has
};

// The same in 32 and 64 bits.
struct ToolbarState {
    int flags, pos, length, volume;
    wchar_t title[200], channel[100];
};
