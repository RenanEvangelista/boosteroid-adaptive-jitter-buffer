/* mouse_hz.exe - mede a taxa de atualizacao (polling rate) do mouse via Raw Input.
 * Mexa o mouse em circulos rapidos; a cada segundo mostra quantos relatorios chegaram. */
typedef unsigned int u32; typedef long long i64; typedef unsigned long long u64; typedef unsigned short u16;
#define IMP __declspec(dllimport)
typedef struct { u32 cbSize, style; i64 (__stdcall *proc)(void*, u32, u64, i64); int cbClsExtra, cbWndExtra; void *hInst, *hIcon, *hCursor, *hbr; const char *menu, *cls; void *hIconSm; } WNDCLASSEXA;
typedef struct { void *hwnd; u32 message; u64 wParam; i64 lParam; u32 time; int x, y; u32 priv; } MSG;
typedef struct { u16 usUsagePage, usUsage; u32 dwFlags; void *hwndTarget; } RAWINPUTDEVICE;
IMP void *__stdcall GetModuleHandleA(const char*);
IMP u16   __stdcall RegisterClassExA(const WNDCLASSEXA*);
IMP void *__stdcall CreateWindowExA(u32, const char*, const char*, u32, int, int, int, int, void*, void*, void*, void*);
IMP int   __stdcall RegisterRawInputDevices(const RAWINPUTDEVICE*, u32, u32);
IMP int   __stdcall GetMessageA(MSG*, void*, u32, u32);
IMP i64   __stdcall DispatchMessageA(const MSG*);
IMP i64   __stdcall DefWindowProcA(void*, u32, u64, i64);
IMP u32   __stdcall GetRawInputData(void*, u32, void*, u32*, u32);
IMP int   __stdcall QueryPerformanceCounter(i64*);
IMP int   __stdcall QueryPerformanceFrequency(i64*);
IMP void *__stdcall GetStdHandle(u32);
IMP int   __stdcall WriteFile(void*, const void*, u32, u32*, void*);
IMP int   __stdcall SetConsoleTitleA(const char*);
IMP void  __stdcall ExitProcess(u32);
int _fltused = 0;

static char ob[256]; static int ol;
static void o_s(const char *s) { while (*s && ol < 240) ob[ol++] = *s++; }
static void o_i(i64 v) { char t[24]; int n = 0; if (v < 0) { o_s("-"); v = -v; } do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v); while (n) ob[ol++] = t[--n]; }
static void o_flush(void) { u32 w; ob[ol++] = '\r'; ob[ol++] = '\n'; WriteFile(GetStdHandle((u32)-11), ob, ol, &w, 0); ol = 0; }

static i64 freq, t0, best; static long cnt;
static i64 now_us(void) { i64 q; QueryPerformanceCounter(&q); return (q / freq) * 1000000 + (q % freq) * 1000000 / freq; }

static i64 __stdcall wndproc(void *h, u32 m, u64 w, i64 l) {
    if (m == 0x00FF /*WM_INPUT*/) {
        unsigned char buf[64]; u32 sz = sizeof(buf);
        if (GetRawInputData((void*)l, 0x10000003 /*RID_INPUT*/, buf, &sz, 24) != (u32)-1 && *(u32*)buf == 0 /*RIM_TYPEMOUSE*/) cnt++;
        i64 t = now_us();
        if (t - t0 >= 1000000) {
            i64 hz = cnt * 1000000 / (t - t0);
            if (cnt > 20) {
                if (hz > best) best = hz;
                o_s("relatorios/s: "); o_i(hz); o_s("   | maior medido: "); o_i(best); o_s(" Hz"); o_flush();
            }
            cnt = 0; t0 = t;
        }
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

void mainCRTStartup(void) {
    SetConsoleTitleA("Medidor de Hz do mouse");
    QueryPerformanceFrequency(&freq); t0 = now_us();
    o_s("=== Medidor de taxa do mouse ==="); o_flush();
    o_s("Mexa o mouse em circulos RAPIDOS por uns 5 segundos."); o_flush();
    o_s("O 'maior medido' indica a taxa do mouse (125, 500, 1000...). Feche a janela para sair."); o_flush();
    WNDCLASSEXA wc = {0}; wc.cbSize = sizeof(wc); wc.proc = wndproc; wc.hInst = GetModuleHandleA(0); wc.cls = "MouseHzWnd";
    RegisterClassExA(&wc);
    void *hwnd = CreateWindowExA(0, "MouseHzWnd", "", 0, 0, 0, 0, 0, (void*)(i64)-3 /*HWND_MESSAGE*/, 0, wc.hInst, 0);
    RAWINPUTDEVICE rid = { 0x01, 0x02, 0x00000100 /*RIDEV_INPUTSINK*/, hwnd };
    if (!RegisterRawInputDevices(&rid, 1, sizeof(rid))) { o_s("Erro ao registrar o mouse."); o_flush(); ExitProcess(1); }
    MSG msg; while (GetMessageA(&msg, 0, 0, 0) > 0) DispatchMessageA(&msg);
    ExitProcess(0);
}
