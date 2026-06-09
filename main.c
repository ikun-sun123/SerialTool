#include "mongoose.h"
#include <windows.h>
#include <shellapi.h>

#define WM_TRAYICON  (WM_USER + 1)
#define ID_OPEN      1001
#define ID_EXIT      1002
#define NOTIFY_ID    1

// ========== 全局状态 ==========
static HINSTANCE g_hInstance;
static HWND g_hwnd;
static HANDLE g_hServerThread;
const char* url = "http://127.0.0.1:8084";
char root_path[1024];
struct mg_mgr g_mgr;
NOTIFYICONDATAW g_nid;
volatile int g_serverRunning = 1;


// ========== Mongoose 事件处理 ==========
void fn(struct mg_connection* c, int ev, void* ev_data) {
    if (ev != MG_EV_HTTP_MSG) return;
    struct mg_http_message* hm = (struct mg_http_message*)ev_data;
    struct mg_http_serve_opts opts = { .root_dir = root_path };
    mg_http_serve_dir(c, hm, &opts);
}

// ========== 服务器线程 ==========
static DWORD WINAPI ServerThread(LPVOID param) {
    mg_mgr_init(&g_mgr);
    if (mg_http_listen(&g_mgr, url, fn, NULL) == NULL) return MessageBoxW(NULL, L"端口绑定失败！", L"错误", MB_ICONERROR);
    MessageBoxW(NULL, L"启动成功，可在托盘退出", L"提示", MB_OK);
    ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOW);
    while (g_serverRunning) mg_mgr_poll(&g_mgr, 1000);
    mg_mgr_free(&g_mgr);
    return 0;
}

// ========== 托盘菜单 ==========
static void ShowTrayMenu(HWND hwnd) {
    POINT pt;
    GetCursorPos(&pt);

    HMENU hMenu = CreatePopupMenu();
    AppendMenuW(hMenu, MF_STRING, ID_OPEN, L"主页");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(hMenu, MF_STRING, ID_EXIT, L"退出");

    SetForegroundWindow(hwnd);
    TrackPopupMenu(hMenu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, NULL);
    DestroyMenu(hMenu);
}

// ========== 窗口过程 ==========
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_TRAYICON:
        if (lParam == WM_RBUTTONUP || lParam == WM_LBUTTONUP)
            ShowTrayMenu(hwnd);
        return 0;

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case ID_OPEN:
            ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOW);
            break;
        case ID_EXIT:
            g_serverRunning = 0;
            mg_wakeup(&g_mgr, 0, NULL, 0);

            Shell_NotifyIconW(NIM_DELETE, &g_nid);
            PostQuitMessage(0);
            break;
        }
        return 0;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ========== 入口 ==========
int main(void) {

    if (getcwd(root_path, sizeof(root_path)) == NULL)
        return MessageBoxW(NULL, L"找不到程序目录", L"错误", MB_ICONERROR);

    g_hInstance = GetModuleHandleW(NULL);
    WNDCLASSW wc = { .lpfnWndProc = WndProc, .hInstance = g_hInstance,
                     .lpszClassName = L"TrayServerWnd" };
    RegisterClassW(&wc);
    g_hwnd = CreateWindowExW(0, L"TrayServerWnd", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, g_hInstance, NULL);
    g_nid.hWnd = g_hwnd;
    g_nid.uID = NOTIFY_ID;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYICON;
    g_nid.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    lstrcpyW(g_nid.szTip, L"流量转发");
    Shell_NotifyIconW(NIM_ADD, &g_nid);

    g_hServerThread = CreateThread(NULL, 0, ServerThread, NULL, 0, NULL);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    // 关闭服务器进程
    WaitForSingleObject(g_hServerThread, 5000);
    CloseHandle(g_hServerThread);

    return 0;
}