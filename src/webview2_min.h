// The few WebView2 interfaces engine.cpp uses, declared by hand: the same IIDs and the same method order as Microsoft's
// WebView2.h (Microsoft.Web.WebView2 1.0.4443.33). Every slot up to the last one used is listed, because order is the ABI.
// Slot() marks a method that is only there to keep the later ones in place and must never be called.
#pragma once
#include <windows.h>
#include <objidl.h>
namespace wv {
#define Id(...) static constexpr IID ID=__VA_ARGS__
#define Slot(name) virtual HRESULT STDMETHODCALLTYPE name()=0
#define Fn(name,...) virtual HRESULT STDMETHODCALLTYPE name(__VA_ARGS__)=0
typedef INT64 Token;   // EventRegistrationToken: a struct holding one __int64
enum { FAILED_BROWSER=0,FAILED_RENDERER=1,FAILED_UNRESPONSIVE=2,FAILED_FRAME=3, EVERY_CONTEXT=0, LOW_MEMORY=1 };
struct ICoreWebView2;
struct ICoreWebView2WebResourceResponse;

// Called back by WebView2: IUnknown plus one Invoke. A is HRESULT for "completed" handlers, ICoreWebView2* for events.
template<class A,class B> struct Callback : IUnknown { Fn(Invoke,A,B*); };

struct ICoreWebView2EnvironmentOptions : IUnknown {
  Id({0x2fde08a8,0x1e9a,0x4766,{0x8c,0x05,0x95,0xa9,0xce,0xb9,0xd1,0xc5}});
  Fn(get_AdditionalBrowserArguments,LPWSTR*); Fn(put_AdditionalBrowserArguments,LPCWSTR);
  Fn(get_Language,LPWSTR*); Fn(put_Language,LPCWSTR);
  Fn(get_TargetCompatibleBrowserVersion,LPWSTR*); Fn(put_TargetCompatibleBrowserVersion,LPCWSTR);
  Fn(get_AllowSingleSignOnUsingOSPrimaryAccount,BOOL*); Fn(put_AllowSingleSignOnUsingOSPrimaryAccount,BOOL);
};
struct ICoreWebView2Settings : IUnknown {
  Id({0xe562e4f0,0xd7fa,0x43ac,{0x8d,0x71,0xc0,0x51,0x50,0x49,0x9f,0x00}});
  Slot(get_IsScriptEnabled); Slot(put_IsScriptEnabled);
  Slot(get_IsWebMessageEnabled); Slot(put_IsWebMessageEnabled);
  Slot(get_AreDefaultScriptDialogsEnabled); Fn(put_AreDefaultScriptDialogsEnabled,BOOL);
  Slot(get_IsStatusBarEnabled); Fn(put_IsStatusBarEnabled,BOOL);
  Slot(get_AreDevToolsEnabled); Fn(put_AreDevToolsEnabled,BOOL);
  Slot(get_AreDefaultContextMenusEnabled); Fn(put_AreDefaultContextMenusEnabled,BOOL);
  Slot(get_AreHostObjectsAllowed); Fn(put_AreHostObjectsAllowed,BOOL);
  Slot(get_IsZoomControlEnabled); Fn(put_IsZoomControlEnabled,BOOL);
  Slot(get_IsBuiltInErrorPageEnabled); Fn(put_IsBuiltInErrorPageEnabled,BOOL);
};
struct ICoreWebView2Settings2 : ICoreWebView2Settings {
  Id({0xee9a0f68,0xf46c,0x4e32,{0xac,0x23,0xef,0x8c,0xac,0x22,0x4d,0x2a}});
  Slot(get_UserAgent); Slot(put_UserAgent);
};
struct ICoreWebView2Settings3 : ICoreWebView2Settings2 {
  Id({0xfdb5ab74,0xaf33,0x4854,{0x84,0xf0,0x0a,0x63,0x1d,0xeb,0x5e,0xba}});
  Slot(get_AreBrowserAcceleratorKeysEnabled); Fn(put_AreBrowserAcceleratorKeysEnabled,BOOL);
};
struct ICoreWebView2Settings4 : ICoreWebView2Settings3 {
  Id({0xcb56846c,0x4168,0x4d53,{0xb0,0x4f,0x03,0xb6,0xd6,0x79,0x6f,0xf2}});
  Slot(get_IsPasswordAutosaveEnabled); Fn(put_IsPasswordAutosaveEnabled,BOOL);
  Slot(get_IsGeneralAutofillEnabled); Fn(put_IsGeneralAutofillEnabled,BOOL);
};
struct ICoreWebView2Settings5 : ICoreWebView2Settings4 {
  Id({0x183e7052,0x1d03,0x43a0,{0xab,0x99,0x98,0xe0,0x43,0xb6,0x6b,0x39}});
  Slot(get_IsPinchZoomEnabled); Slot(put_IsPinchZoomEnabled);
};
struct ICoreWebView2Settings6 : ICoreWebView2Settings5 {
  Id({0x11cb3acd,0x9bc8,0x43b8,{0x83,0xbf,0xf4,0x07,0x53,0x71,0x4f,0x87}});
  Slot(get_IsSwipeNavigationEnabled); Slot(put_IsSwipeNavigationEnabled);
};
struct ICoreWebView2Settings7 : ICoreWebView2Settings6 {
  Id({0x488dc902,0x35ef,0x42d2,{0xbc,0x7d,0x94,0xb6,0x5c,0x4b,0xc4,0x9c}});
  Slot(get_HiddenPdfToolbarItems); Slot(put_HiddenPdfToolbarItems);
};
struct ICoreWebView2Settings8 : ICoreWebView2Settings7 {
  Id({0x9e6b0e8f,0x86ad,0x4e81,{0x81,0x47,0xa9,0xb5,0xed,0xb6,0x86,0x50}});
  Slot(get_IsReputationCheckingRequired); Fn(put_IsReputationCheckingRequired,BOOL);
};

struct ICoreWebView2WebResourceRequest : IUnknown {
  Id({0x97055cd4,0x512c,0x4264,{0x8b,0x5f,0xe3,0xf4,0x46,0xce,0xa6,0xa5}});
  Fn(get_Uri,LPWSTR*);
};
struct ICoreWebView2WebResourceRequestedEventArgs : IUnknown {
  Id({0x453e667f,0x12c7,0x49d4,{0xbe,0x6d,0xdd,0xbe,0x79,0x56,0xf5,0x7a}});
  Fn(get_Request,ICoreWebView2WebResourceRequest**); Slot(get_Response); Fn(put_Response,ICoreWebView2WebResourceResponse*);
};
struct ICoreWebView2WebMessageReceivedEventArgs : IUnknown {
  Id({0x0f99a40c,0xe962,0x4207,{0x9e,0x92,0xe3,0xd5,0x42,0xef,0xf8,0x49}});
  Fn(get_Source,LPWSTR*); Slot(get_WebMessageAsJson); Fn(TryGetWebMessageAsString,LPWSTR*);
};
struct ICoreWebView2NavigationStartingEventArgs : IUnknown {
  Id({0x5b495469,0xe119,0x438a,{0x9b,0x18,0x76,0x04,0xf2,0x5f,0x2e,0x49}});
  Fn(get_Uri,LPWSTR*); Slot(get_IsUserInitiated); Slot(get_IsRedirected); Slot(get_RequestHeaders); Slot(get_Cancel); Fn(put_Cancel,BOOL);
};
struct ICoreWebView2NewWindowRequestedEventArgs : IUnknown {
  Id({0x34acb11c,0xfc37,0x4418,{0x91,0x32,0xf9,0xc2,0x1d,0x1e,0xaf,0xb9}});
  Slot(get_Uri); Slot(put_NewWindow); Slot(get_NewWindow); Fn(put_Handled,BOOL);
};
struct ICoreWebView2ProcessFailedEventArgs : IUnknown {
  Id({0x8155a9a4,0x1474,0x4a86,{0x8c,0xae,0x15,0x1b,0x0f,0xa6,0xb8,0xca}});
  Fn(get_ProcessFailedKind,int*);
};

struct ICoreWebView2WebMessageReceivedEventHandler : Callback<ICoreWebView2*,ICoreWebView2WebMessageReceivedEventArgs> { Id({0x57213f19,0x00e6,0x49fa,{0x8e,0x07,0x89,0x8e,0xa0,0x1e,0xcb,0xd2}}); };
struct ICoreWebView2WebResourceRequestedEventHandler : Callback<ICoreWebView2*,ICoreWebView2WebResourceRequestedEventArgs> { Id({0xab00b74c,0x15f1,0x4646,{0x80,0xe8,0xe7,0x63,0x41,0xd2,0x5d,0x71}}); };
struct ICoreWebView2NavigationStartingEventHandler : Callback<ICoreWebView2*,ICoreWebView2NavigationStartingEventArgs> { Id({0x9adbe429,0xf36d,0x432b,{0x9d,0xdc,0xf8,0x88,0x1f,0xbd,0x76,0xe3}}); };
struct ICoreWebView2NewWindowRequestedEventHandler : Callback<ICoreWebView2*,ICoreWebView2NewWindowRequestedEventArgs> { Id({0xd4c185fe,0xc81c,0x4989,{0x97,0xaf,0x2d,0x3f,0xa7,0xab,0x56,0x51}}); };
struct ICoreWebView2ProcessFailedEventHandler : Callback<ICoreWebView2*,ICoreWebView2ProcessFailedEventArgs> { Id({0x79e0aea4,0x990b,0x42d9,{0xaa,0x1d,0x0f,0xcc,0x2e,0x5b,0xc7,0xf1}}); };

struct ICoreWebView2 : IUnknown {
  Id({0x76eceacb,0x0462,0x4d94,{0xac,0x83,0x42,0x3a,0x67,0x93,0x77,0x5e}});
  Fn(get_Settings,ICoreWebView2Settings**); Slot(get_Source); Fn(Navigate,LPCWSTR); Slot(NavigateToString);
  Fn(add_NavigationStarting,ICoreWebView2NavigationStartingEventHandler*,Token*); Slot(remove_NavigationStarting);
  Slot(add_ContentLoading); Slot(remove_ContentLoading); Slot(add_SourceChanged); Slot(remove_SourceChanged);
  Slot(add_HistoryChanged); Slot(remove_HistoryChanged); Slot(add_NavigationCompleted); Slot(remove_NavigationCompleted);
  Slot(add_FrameNavigationStarting); Slot(remove_FrameNavigationStarting); Slot(add_FrameNavigationCompleted); Slot(remove_FrameNavigationCompleted);
  Slot(add_ScriptDialogOpening); Slot(remove_ScriptDialogOpening); Slot(add_PermissionRequested); Slot(remove_PermissionRequested);
  Fn(add_ProcessFailed,ICoreWebView2ProcessFailedEventHandler*,Token*); Slot(remove_ProcessFailed);
  Slot(AddScriptToExecuteOnDocumentCreated); Slot(RemoveScriptToExecuteOnDocumentCreated); Slot(ExecuteScript); Slot(CapturePreview); Slot(Reload);
  Fn(PostWebMessageAsJson,LPCWSTR); Slot(PostWebMessageAsString);
  Fn(add_WebMessageReceived,ICoreWebView2WebMessageReceivedEventHandler*,Token*); Slot(remove_WebMessageReceived);
  Slot(CallDevToolsProtocolMethod); Slot(get_BrowserProcessId); Slot(get_CanGoBack); Slot(get_CanGoForward); Slot(GoBack); Slot(GoForward);
  Slot(GetDevToolsProtocolEventReceiver); Slot(Stop);
  Fn(add_NewWindowRequested,ICoreWebView2NewWindowRequestedEventHandler*,Token*); Slot(remove_NewWindowRequested);
  Slot(add_DocumentTitleChanged); Slot(remove_DocumentTitleChanged); Slot(get_DocumentTitle);
  Slot(AddHostObjectToScript); Slot(RemoveHostObjectFromScript); Slot(OpenDevToolsWindow);
  Slot(add_ContainsFullScreenElementChanged); Slot(remove_ContainsFullScreenElementChanged); Slot(get_ContainsFullScreenElement);
  Fn(add_WebResourceRequested,ICoreWebView2WebResourceRequestedEventHandler*,Token*); Slot(remove_WebResourceRequested);
  Fn(AddWebResourceRequestedFilter,LPCWSTR,int);
};
// ICoreWebView2_19 adds put_MemoryUsageTargetLevel(int) seventeen interfaces further down; called by its slot number.
static constexpr IID ID_ICoreWebView2_19={0x6921f954,0x79b0,0x437f,{0xa9,0x97,0xc8,0x58,0x11,0x89,0x7c,0x68}};
static constexpr int SLOT_put_MemoryUsageTargetLevel=120;

struct ICoreWebView2Controller : IUnknown {
  Id({0x4d00c0d1,0x9434,0x4eb6,{0x80,0x78,0x86,0x97,0xa5,0x60,0x33,0x4f}});
  Slot(get_IsVisible); Fn(put_IsVisible,BOOL); Slot(get_Bounds); Fn(put_Bounds,RECT); Slot(get_ZoomFactor); Slot(put_ZoomFactor);
  Slot(add_ZoomFactorChanged); Slot(remove_ZoomFactorChanged); Slot(SetBoundsAndZoomFactor); Slot(MoveFocus);
  Slot(add_MoveFocusRequested); Slot(remove_MoveFocusRequested); Slot(add_GotFocus); Slot(remove_GotFocus); Slot(add_LostFocus); Slot(remove_LostFocus);
  Slot(add_AcceleratorKeyPressed); Slot(remove_AcceleratorKeyPressed); Slot(get_ParentWindow); Slot(put_ParentWindow);
  Slot(NotifyParentWindowPositionChanged); Fn(Close); Fn(get_CoreWebView2,ICoreWebView2**);
};
struct ICoreWebView2CreateCoreWebView2ControllerCompletedHandler : Callback<HRESULT,ICoreWebView2Controller> { Id({0x6c4819f3,0xc9b7,0x4260,{0x81,0x27,0xc9,0xf5,0xbd,0xe7,0xf6,0x8c}}); };
struct ICoreWebView2Environment : IUnknown {
  Id({0xb96d755e,0x0319,0x4e92,{0xa2,0x96,0x23,0x43,0x6f,0x46,0xa1,0xfc}});
  Fn(CreateCoreWebView2Controller,HWND,ICoreWebView2CreateCoreWebView2ControllerCompletedHandler*);
  Fn(CreateWebResourceResponse,IStream*,int,LPCWSTR,LPCWSTR,ICoreWebView2WebResourceResponse**);
};
struct ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler : Callback<HRESULT,ICoreWebView2Environment> { Id({0x4e8a3389,0xc9d8,0x4bd2,{0xb6,0xb5,0x12,0x4f,0xee,0x6c,0xc1,0x4d}}); };
struct ICoreWebView2WebResourceResponse : IUnknown {};   // only passed along
#undef Id
#undef Slot
#undef Fn
}
