// ASCII Eye: анимированный глаз из символов (Win32 + GDI, C++11)
// Мышь - взгляд, ЛКМ - глитч, 1-4 - цвет, пробел - моргнуть, стрелки вверх/вниз - детализация, F - на весь экран, Esc - выход
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>

static int CW = 7, CH = 9;                 // размер ячейки символа
static const char RAMP[] = " .:-=+*xoa#%8&$@";    // от тёмного к светлому

static float lookX = 0, lookY = 0, pupil = 0.36f;
static float blinkT = -1, nextBlink = 2.5f, glitch = 0;
static int theme = 0;
static float startle = 0, idle = 0, sacX = 0, sacY = 0, sacNext = 0;
static POINT lastMouse = {0, 0};
static bool fontDirty = true;
static bool glow = true, cat = false, rain = false, blood = true;
static float beat = 0;                            // пульс 0..1
static bool full = false;

static float clampf(float v, float a, float b) { return std::max(a, std::min(b, v)); }
static float smooth(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0, 1);
    return t * t * (3 - 2 * t);
}
static float hashf(int x, int y) {
    unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 1023) / 1023.0f;
}
static float noise(float x, float y) {
    int ix = (int)std::floor(x), iy = (int)std::floor(y);
    float fx = x - ix, fy = y - iy;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    float a = hashf(ix, iy), b = hashf(ix + 1, iy);
    float c = hashf(ix, iy + 1), d = hashf(ix + 1, iy + 1);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}

struct Col { float r, g, b; };
static Col mix(Col a, Col b, float t) {
    Col c = { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t };
    return c;
}
static Col mul(Col a, float k) { Col c = { a.r * k, a.g * k, a.b * k }; return c; }

// Потёки крови, текущие вниз от нижнего века и с верха экрана. 0..1
static float drips(float u, float fromY, float v, float t, int seed) {
    float best = 0;
    float cell = u * 6.5f;
    int base = (int)std::floor(cell);
    for (int id = base - 1; id <= base + 1; ++id) {
        if (hashf(id, seed) < 0.45f) continue;
        float cx = id + 0.25f + 0.5f * hashf(id, seed + 1);
        float phase = t * (0.045f + 0.08f * hashf(id, seed + 2)) + hashf(id, seed + 3);
        phase -= std::floor(phase);
        float len = (0.25f + 0.8f * hashf(id, seed + 4)) * std::min(1.0f, phase * 1.6f);
        float h = v - fromY;
        if (h < 0) continue;
        float dx = (cell - cx + 0.18f * (noise(v * 7, (float)id) - 0.5f)) / 6.5f;
        float a = 0;
        if (h < len && std::fabs(dx) < 0.02f) a = 0.85f;                  // струйка
        float hy = h - len;
        if (dx * dx + hy * hy * 0.6f < 0.0015f) a = 1;                    // капля на конце
        best = std::max(best, a * (1 - smooth(0.85f, 1.0f, phase)));
    }
    return best;
}

// Цвет точки. u: примерно -1.6..1.6, v: -1..1
static Col shade(float u, float v, float t, float open) {
    static const Col IRIS[4] = { {230, 30, 35}, {160, 70, 235}, {240, 160, 30}, {40, 220, 120} };
    Col ic = IRIS[theme];
    Col white = { 225, 215, 215 };

    float x = u / 1.35f;                              // форма век
    float k = std::max(0.0f, 1 - x * x);
    float top = -0.68f * std::pow(k, 0.85f) - 0.04f * x;
    float bot = 0.56f * std::pow(k, 1.05f) - 0.04f * x;
    top = bot + (top - bot) * open;                   // моргание

    if (std::fabs(x) >= 1 || v < top || v > bot) {    // кожа
        float d = std::fabs(x) < 1 ? std::min(std::fabs(v - top), std::fabs(v - bot))
                                   : std::fabs(u) - 1.35f + std::fabs(v) * 0.5f;
        float n = noise(u * 7, v * 9 + t * 0.15f);
        float light = (0.12f + 0.22f * n) * smooth(0.0f, 0.22f, d);
        light *= 1 - 0.5f * smooth(0.8f, 1.8f, std::sqrt(u * u + v * v));
        light += 0.25f * std::exp(-std::pow((v - top + 0.2f) * 14, 2.0f)) * k;  // складка
        // ресницы
        if (std::fabs(x) < 1 && v < top && top - v < 0.17f &&
            noise((u + (top - v) * x * 0.9f) * 38, 3.0f) > 0.6f)
            light = 0.55f * (1 - (top - v) / 0.17f);
        // длинные изогнутые ресницы в два ряда
        if (std::fabs(x) < 1) {
            for (int row = 0; row < 2; ++row) {
                bool upper = row == 0;
                float h = upper ? top - v : v - bot;
                float len = (upper ? 0.27f : 0.12f) * (0.45f + 0.55f * k);
                if (h <= 0 || h >= len) continue;
                float q = h / len;
                float pos = (u - x * (h * 0.9f + h * h * 2.0f)) * (upper ? 17.0f : 21.0f);
                float d2 = std::fabs(pos - std::floor(pos) - 0.5f);
                if (d2 < 0.3f * (1 - q)) light = std::max(light, 0.8f * (1 - 0.6f * q));
            }
        }
        Col skin = mul(mix(ic, white, 0.15f), light);
        if (noise(u * 31 + t * 0.7f, v * 31 - t * 1.3f) > 0.86f && d > 0.35f)
            skin = mix(skin, ic, 0.3f);                    // летящие искры
        if (blood) {
            const Col B = { 190, 0, 10 };
            float b = drips(u, -1.25f, v, t, 41) * 0.8f;              // сверху экрана
            if (std::fabs(x) < 0.92f) {
                b = std::max(b, drips(u, bot - 0.02f, v, t, 97));     // кровавые слёзы
                if (v > bot && v - bot < 0.05f) b = std::max(b, 0.9f);  // мокрый край века
            }
            skin = mix(skin, B, b);
        }
        return skin;
    }

    float dx = u - lookX, dy = v - lookY;
    float r = std::sqrt(dx * dx + dy * dy);
    const float R = 0.56f;

    float edge = std::fabs(x);                        // белок
    float vein = 1 - std::fabs(noise(u * 9, v * 14) * 2 - 1);
    Col c = mul(white, 0.95f - 0.55f * edge * edge);
    c = mix(c, ic, smooth(0.86f, 0.99f, vein) * smooth(0.35f, 0.9f, edge));

    if (blood) {                                      // набухшие вены
        const Col B = { 205, 0, 8 };
        float wx = u + 0.16f * noise(u * 4, v * 4) + 0.05f * noise(u * 13, v * 13);
        float wy = v + 0.16f * noise(u * 4 + 9, v * 4 + 9);
        float big = 1 - std::fabs(noise(wx * 5, wy * 7) * 2 - 1);
        float thin = 1 - std::fabs(noise(wx * 13 + 31, wy * 15) * 2 - 1);
        float spread = smooth(0.1f, 1.0f, edge + 0.12f * beat);
        float vn = std::max(smooth(0.84f, 0.97f, big), 0.75f * smooth(0.86f, 0.98f, thin));
        c = mix(c, B, clampf(vn * (0.35f + spread) + 0.5f * smooth(0.6f, 1.0f, edge), 0, 1));
        c = mix(c, B, 0.9f * smooth(0.11f, 0.0f, bot - v));  // кровь скапливается внизу
    }

    if (r < R + 0.03f) {                              // радужка
        float a = std::atan2(dy, dx);
        float fib = noise(a * 17 + 60, r * 6 - t * 0.2f) * 0.65f +
                    noise(a * 41 + 200, r * 14) * 0.35f;
        float q = r / R;
        Col iris = mul(ic, 0.3f + 1.0f * fib);
        iris = mix(iris, white, smooth(0.62f, 0.9f, fib) * (1 - q) * 0.8f);
        float ring = std::exp(-std::pow((q - pupil - 0.16f - 0.06f * noise(a * 8, 1.0f)) * 13, 2.0f));
        iris = mix(iris, mix(ic, white, 0.6f), ring * 0.55f);          // венчик у зрачка
        iris = mul(iris, 1 - 0.45f * smooth(0.6f, 0.75f, noise(a * 11, r * 17)) * q);  // крипты
        iris = mul(iris, 1 - 0.8f * smooth(0.82f, 1.0f, q));
        c = mix(iris, c, smooth(R - 0.02f, R + 0.03f, r));
        float pr = R * pupil + 0.012f * noise(a * 9, t * 2);
        float pd = cat ? std::sqrt(dx * dx * 7.0f + dy * dy * 0.45f) : r;
        c = mul(c, smooth(pr - 0.02f, pr + 0.03f, pd));
    }
    c = mul(c, 1 - 0.55f * std::exp(-(v - top) * 11));              // тень от века
    float h2 = std::sqrt((dx - 0.17f) * (dx - 0.17f) + (dy - 0.17f) * (dy - 0.17f));
    c = mix(c, white, 0.7f * (1 - smooth(0.02f, 0.045f, h2)));      // второй блик
    float hx = dx + 0.19f, hy = dy + 0.2f;            // блик
    c = mix(c, white, 1 - smooth(0.055f, 0.095f, std::sqrt(hx * hx + hy * hy)));
    return mul(c, 0.3f + 0.7f * smooth(0.0f, 0.2f, std::min(v - top, bot - v)));
}

static void update(HWND wnd, float t, float dt) {
    RECT rc; GetClientRect(wnd, &rc);
    POINT p; GetCursorPos(&p); ScreenToClient(wnd, &p);
    float w = (float)std::max(1L, rc.right), h = (float)std::max(1L, rc.bottom);
    float tx = clampf((p.x / w - 0.5f) * 1.4f, -0.55f, 0.55f);
    float ty = clampf((p.y / h - 0.5f) * 0.6f, -0.2f, 0.2f);
    if (p.x != lastMouse.x || p.y != lastMouse.y) { idle = 0; lastMouse = p; }
    else idle += dt;
    if (idle > 3) {                                  // автопилот: быстрые перескоки взгляда
        if (t > sacNext) {
            sacX = (std::rand() % 101 - 50) / 100.0f;
            sacY = (std::rand() % 101 - 50) / 300.0f;
            sacNext = t + 0.5f + std::rand() % 180 / 100.0f;
        }
        tx = sacX; ty = sacY;
    }
    startle = std::max(0.0f, startle - dt * 0.8f);
    float f = 1 - std::exp(-dt * 12);
    lookX += (tx - lookX) * f;
    lookY += (ty - lookY) * f;

    float dist = std::sqrt((tx - lookX) * (tx - lookX) + tx * tx * 0.3f);
    float target = 0.30f + 0.12f * clampf(dist, 0, 1) + 0.035f * std::sin(t * 1.7f);
    target -= 0.16f * startle;
    pupil += (target - pupil) * (1 - std::exp(-dt * 4));

    if (t > nextBlink && blinkT < 0) blinkT = 0;
    if (blinkT >= 0) {
        blinkT += dt / 0.24f;
        if (blinkT >= 1) { blinkT = -1; nextBlink = t + 2 + std::rand() % 400 / 100.0f; }
    }
    float ph = std::fmod(t, 1.15f);                   // двойной удар сердца
    beat = std::exp(-std::pow((ph - 0.1f) * 14, 2.0f)) + 0.6f * std::exp(-std::pow((ph - 0.33f) * 14, 2.0f));
    pupil += 0.012f * beat;
    glitch = std::max(0.0f, glitch - dt * 2.5f);
    if (std::rand() / (float)RAND_MAX < dt * 0.08f) glitch = 0.5f;
}

static unsigned* pix = NULL;                      // кадр: пиксели DIB
static unsigned char atlas[16][16 * 16];          // маски символов

static void buildAtlas(HDC dc, int w, int h) {
    // каждый символ один раз рисуется через GDI и запоминается
    HFONT f = CreateFontA(CH + 1, CW, 0, 0, FW_BOLD, 0, 0, 0, ANSI_CHARSET, 0, 0,
                          NONANTIALIASED_QUALITY, FIXED_PITCH, "Consolas");
    HGDIOBJ old = SelectObject(dc, f);
    SetBkColor(dc, RGB(0, 0, 0));
    SetTextColor(dc, RGB(255, 255, 255));
    for (int i = 0; i < 16; ++i) {
        RECT cell = { 0, 0, CW, CH };
        ExtTextOutA(dc, 0, 0, ETO_OPAQUE | ETO_CLIPPED, &cell, &RAMP[i], 1, NULL);
        GdiFlush();
        for (int y = 0; y < CH; ++y)
            for (int x = 0; x < CW; ++x)
                atlas[i][y * 16 + x] = (x < w && y < h && (pix[y * w + x] & 255) > 100);
    }
    SelectObject(dc, old);
    DeleteObject(f);
}

static unsigned rgb(Col c, float k) {
    return ((unsigned)clampf(c.r * k, 0, 255) << 16) | ((unsigned)clampf(c.g * k, 0, 255) << 8) |
           (unsigned)clampf(c.b * k, 0, 255);
}

static void draw(int w, int h, float t) {
    std::fill(pix, pix + (size_t)w * h, 0u);
    float open = (blinkT < 0 ? 1.0f : std::fabs(1 - 2 * blinkT)) * (1 + 0.18f * startle);
    float scale = std::min(w / 3.3f, h / 2.0f);
    for (int py = 0; py < h; py += CH) {
        int shift = 0;
        if (glitch > 0 && hashf(py / 30, (int)(t * 20)) > 0.82f)
            shift = (int)((hashf(py, (int)(t * 30)) - 0.5f) * 90 * glitch);
        for (int px = 0; px < w; px += CW) {
            float u = (px + CW / 2 - w / 2.0f) / scale;
            float v = (py + CH / 2 - h / 2.0f) / scale;
            Col c = shade(u, v, t, open);
            float lum = clampf((0.35f * c.r + 0.5f * c.g + 0.15f * c.b) / 255, 0, 1);
            float bright = clampf(std::max(c.r, std::max(c.g, c.b)) / 255, 0, 1);
            int i = (int)(std::sqrt(0.5f * (lum + bright)) * 15);
            float x = u / 1.35f;
            if (rain && (std::fabs(x) >= 1 || std::fabs(v) > 0.85f * (1 - x * x) + 0.05f)) {
                int col = px / CW;
                float speed = 0.25f + 0.6f * hashf(col, 7);
                float ph = v * 0.45f - t * speed + hashf(col, 3) * 9;
                ph -= std::floor(ph);
                if (hashf(col, 11) > 0.55f && ph > 0.72f) {
                    float k = (ph - 0.72f) / 0.28f;
                    static const Col IR[4] = { {230, 30, 35}, {160, 70, 235}, {240, 160, 30}, {40, 220, 120} };
                    c = mix(c, IR[theme], 0.65f * k);
                    i = std::max(i, 1 + (int)(hashf(col, py + (int)(t * 8)) * 14));
                }
            }
            if (i <= 0) continue;
            if (hashf(px + (int)(t * 6), py) > 0.93f) i = 1 + (int)(hashf(py + (int)(t * 12), px) * 14);  // мерцание
            unsigned fg = rgb(c, 1.2f);
            unsigned bg = glow ? rgb(c, 0.3f + 0.15f * glitch) : 0;
            for (int y = 0; y < CH && py + y < h; ++y) {
                unsigned* line = pix + (size_t)(py + y) * w;
                for (int x = 0; x < CW; ++x) {
                    int sx = px + shift + x;
                    if (sx >= 0 && sx < w) line[sx] = atlas[i][y * 16 + x] ? fg : bg;
                }
            }
        }
    }
}

static void toggleFull(HWND wnd) {
    full = !full;
    SetWindowLongPtr(wnd, GWL_STYLE, (full ? WS_POPUP : WS_OVERLAPPEDWINDOW) | WS_VISIBLE);
    if (full)
        SetWindowPos(wnd, HWND_TOP, 0, 0, GetSystemMetrics(SM_CXSCREEN),
                     GetSystemMetrics(SM_CYSCREEN), SWP_FRAMECHANGED);
    else
        SetWindowPos(wnd, HWND_TOP, 100, 80, 1100, 720, SWP_FRAMECHANGED);
}

static LRESULT CALLBACK proc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) DestroyWindow(wnd);
        if (wp >= '1' && wp <= '4') theme = (int)(wp - '1');
        if (wp == VK_SPACE && blinkT < 0) blinkT = 0;
        if (wp == VK_UP && CW > 5) { --CW; --CH; fontDirty = true; }
        if (wp == VK_DOWN && CW < 12) { ++CW; ++CH; fontDirty = true; }
        if (wp == 'F') toggleFull(wnd);
        if (wp == 'G') glow = !glow;
        if (wp == 'C') cat = !cat;
        if (wp == 'R') rain = !rain;
        if (wp == 'B') blood = !blood;
        return 0;
    case WM_LBUTTONDOWN: glitch = 1; startle = 1; return 0;
    case WM_ERASEBKGND: return 1;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcA(wnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int show) {
    SetProcessDPIAware();
    WNDCLASSA wc = {};
    wc.lpfnWndProc = proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "AsciiEye";
    RegisterClassA(&wc);
    HWND wnd = CreateWindowA("AsciiEye", "Eye - Crimson", WS_OVERLAPPEDWINDOW,
                             100, 80, 1100, 720, NULL, NULL, inst, NULL);
    ShowWindow(wnd, show);

    HDC screen = GetDC(wnd), mem = CreateCompatibleDC(screen);
    HBITMAP bmp = NULL;
    HGDIOBJ oldBmp = NULL;
    int bw = 0, bh = 0, frames = 0;
    LARGE_INTEGER freq, start, last, now, mark;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&start);
    last = mark = start;
    MSG m = {};

    while (m.message != WM_QUIT) {
        if (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageA(&m);
            continue;
        }
        QueryPerformanceCounter(&now);
        double passed = double(now.QuadPart - last.QuadPart) / freq.QuadPart;
        if (passed < 1.0 / 60 || IsIconic(wnd)) { Sleep(1); continue; }
        float dt = std::min((float)passed, 0.1f);
        float t = float(double(now.QuadPart - start.QuadPart) / freq.QuadPart);
        last = now;

        RECT rc; GetClientRect(wnd, &rc);
        if (rc.right < 16 || rc.bottom < 16) { Sleep(10); continue; }
        if (rc.right != bw || rc.bottom != bh) {
            BITMAPINFO bi = {};
            bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bi.bmiHeader.biWidth = rc.right;
            bi.bmiHeader.biHeight = -rc.bottom;       // сверху вниз
            bi.bmiHeader.biPlanes = 1;
            bi.bmiHeader.biBitCount = 32;
            void* bits = NULL;
            HBITMAP nb = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
            if (!nb) { Sleep(50); continue; }
            HGDIOBJ prev = SelectObject(mem, nb);
            if (!oldBmp) oldBmp = prev;
            if (bmp) DeleteObject(bmp);
            bmp = nb;
            pix = (unsigned*)bits;
            bw = rc.right; bh = rc.bottom;
            fontDirty = true;
        }
        if (fontDirty) { buildAtlas(mem, bw, bh); fontDirty = false; }
        update(wnd, t, dt);
        draw(bw, bh, t);
        BitBlt(screen, 0, 0, bw, bh, mem, 0, 0, SRCCOPY);

        ++frames;
        double span = double(now.QuadPart - mark.QuadPart) / freq.QuadPart;
        if (span >= 1) {
            char title[64];
            wsprintfA(title, "Eye - %d FPS", (int)(frames / span + 0.5));
            SetWindowTextA(wnd, title);
            frames = 0; mark = now;
        }
    }
    if (oldBmp) SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
    return 0;
}
