// Window messages and timers, which every game loop runs on. Compared with Wine.
#include <stdio.h>
#include <windows.h>

static char order[128]; static int n; static DWORD main_thread; static int timer_hits;
static void add(char c) { if (n < 120) order[n++] = c; }
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m >= WM_APP && m < WM_APP + 16) { add('A' + (m - WM_APP)); return (LRESULT)wp * 2; }
    return DefWindowProcA(w, m, wp, lp);
}
static HWND wnd;
static DWORD WINAPI sender(void *p) {
    PostMessageA(wnd, WM_APP + 2, 0, 0);
    PostThreadMessageA(main_thread, WM_APP + 9, 5, 6);
    return (DWORD)SendMessageA(wnd, WM_APP + 3, 21, 0);   // runs before anything posted
}
static void CALLBACK on_timer(HWND w, UINT m, UINT_PTR id, DWORD t) { timer_hits++; }

int main(void) {
    main_thread = GetCurrentThreadId();
    WNDCLASSA wc = { 0 }; wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "wtm";
    printf("class %d\n", RegisterClassA(&wc) != 0);
    wnd = CreateWindowExA(0, "wtm", "t", WS_OVERLAPPEDWINDOW, 0, 0, 200, 100, NULL, NULL, wc.hInstance, NULL);
    printf("window %d is %d\n", wnd != NULL, IsWindow(wnd));
    MSG m;
    while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
    n = 0;
    printf("sent %ld\n", (long)SendMessageA(wnd, WM_APP, 4, 0));
    PostMessageA(wnd, WM_APP + 1, 0, 0);
    HANDLE t = CreateThread(NULL, 0, sender, NULL, 0, NULL);
    while (MsgWaitForMultipleObjects(1, &t, FALSE, 5000, QS_ALLINPUT) == WAIT_OBJECT_0 + 1)
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { if (!m.hwnd && m.message >= WM_APP) add('t'); DispatchMessageA(&m); }
    while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { if (!m.hwnd && m.message >= WM_APP) add('t'); DispatchMessageA(&m); }
    DWORD code; GetExitCodeThread(t, &code); printf("reply %lu\n", code);
    int has = 0; for (int i = 0; i < n; i++) has |= order[i] == 'A' ? 1 : order[i] == 'B' ? 2 : order[i] == 'C' ? 4 : order[i] == 'D' ? 8 : order[i] == 't' ? 16 : 0;
    printf("delivered %02x count %d\n", has, n);

    printf("timer %d\n", SetTimer(wnd, 3, 10, on_timer) != 0);
    DWORD start = GetTickCount();
    while (timer_hits < 3 && GetTickCount() - start < 3000) { if (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m); else Sleep(1); }
    printf("ticked %d killed %d\n", timer_hits >= 3, KillTimer(wnd, 3));
    PostQuitMessage(7);
    BOOL r; while ((r = GetMessageA(&m, NULL, 0, 0)) > 0) DispatchMessageA(&m);
    printf("quit %d code %d\n", r, (int)m.wParam);
    SetWindowLongPtrA(wnd, GWLP_USERDATA, 0x1234);
    printf("userdata %llx\n", (unsigned long long)GetWindowLongPtrA(wnd, GWLP_USERDATA));
    printf("destroyed %d still %d\n", DestroyWindow(wnd), IsWindow(wnd));
    return 0;
}
