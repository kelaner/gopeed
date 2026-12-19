#include "floating_ball.h"

#include <commctrl.h>
#include <gdiplus.h>
#include <flutter/method_channel.h>
#include <flutter/standard_method_codec.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

namespace {
using namespace Gdiplus;
constexpr int kDiameterDip = 90;
constexpr float kArtworkSize = 112.f;
constexpr wchar_t kClass[] = L"GopeedFloatingBall";
constexpr wchar_t kKey[] = L"Software\\Gopeed\\FloatingBall";

std::wstring Wide(const std::string& text) {
  int n = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
  std::wstring result(n, L'\0');
  if (n) MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, result.data(), n);
  return result;
}

void Label(Graphics& g, const wchar_t* text, float top, float size) {
  FontFamily family(L"Segoe UI");
  StringFormat format;
  format.SetAlignment(StringAlignmentCenter);
  format.SetFormatFlags(StringFormatFlagsNoWrap);
  RectF bounds;
  Font font(&family, size, FontStyleBold, UnitPixel);
  g.MeasureString(text, -1, &font, PointF(0, 0), &bounds);
  const float scale = std::min(1.f, 90.f / std::max(1.f, bounds.Width));
  Font fitted(&family, size * scale, FontStyleBold, UnitPixel);
  SolidBrush shadow(Color(195, 0, 18, 48)), white(Color(255, 255, 255));
  top += size * (1 - scale) / 2;
  g.DrawString(text, -1, &fitted, PointF(56, top + 1.4f), &format, &shadow);
  g.DrawString(text, -1, &fitted, PointF(56, top), &format, &white);
}

void Paint(Graphics& g, float level, float phase, int percent, const wchar_t* rate) {
  const bool done = percent == 100;
  g.SetSmoothingMode(SmoothingModeAntiAlias);
  g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
  GraphicsPath sphere;
  sphere.AddEllipse(1, 1, 110, 110);
  PathGradientBrush glass(&sphere);
  glass.SetCenterColor(Color(202, 58, 92, 121));
  Color rim(239, 6, 24, 49);
  int count = 1;
  glass.SetSurroundColors(&rim, &count);
  g.FillPath(&glass, &sphere);
  g.SetClip(&sphere);
  const float y = 112 * (1 - level);
  for (int layer = 0; layer < 2; ++layer) {
    GraphicsPath wave;
    wave.StartFigure();
    PointF previous(0, 113);
    for (int x = 0; x <= 112; x += 2) {
      const float height = std::min({1.f, level * 16, (1 - level) * 16});
      PointF point(static_cast<float>(x), y + height *
          (3 * std::sin(x * .06f + phase * (layer ? 1.f : -.72f)) + std::sin(x * .1f - phase)));
      wave.AddLine(previous, point);
      previous = point;
    }
    wave.AddLine(previous, PointF(112, 113));
    wave.CloseFigure();
    LinearGradientBrush water(PointF(0, y - 5), PointF(0, 115),
        layer ? Color(255, 18, 175, 227) : Color(158, 129, 248, 255), Color(7, 46, 150));
    Color colors[] = {done ? Color(25, 207, 174) : Color(14, 170, 232),
                      done ? Color(0, 103, 122) : Color(5, 56, 155), Color(0, 192, 240)};
    REAL positions[] = {0, .55f, 1};
    if (layer) water.SetInterpolationColors(colors, positions, 3);
    g.FillPath(&water, &wave);
    Pen crest(Color(130, 181, 251, 255), .85f);
    if (level > .01f && level < .99f) g.DrawPath(&crest, &wave);
  }
  LinearGradientBrush light(PointF(0, 3), PointF(5, 43), Color(158, 255, 255, 255), Color(0, 210, 245, 255));
  GraphicsPath reflection;
  reflection.AddBezier(10, 42, 18, 7, 58, -8, 88, 17);
  reflection.AddBezier(88, 17, 110, 41, 49, 14, 10, 42);
  g.FillPath(&light, &reflection);
  SolidBrush white(Color(190, 255, 255, 255));
  auto state = g.Save();
  g.TranslateTransform(32, 16);
  g.RotateTransform(-31.f);
  g.FillEllipse(&white, -10, -3, 20, 6);
  g.FillEllipse(&white, -16, -1, 4, 4);
  g.Restore(state);
  GraphicsPath glow;
  glow.AddEllipse(29, 88, 72, 23);
  PathGradientBrush caustic(&glow);
  caustic.SetCenterColor(Color(220, 190, 255, 255));
  Color clear(0, 0, 255, 255);
  caustic.SetSurroundColors(&clear, &count);
  g.FillPath(&caustic, &glow);
  g.ResetClip();
  Pen edge(Color(108, 212, 247, 255), 1.2f), bevel(Color(60, 160, 229, 255), 5.f);
  g.DrawEllipse(&bevel, 2, 2, 108, 108);
  g.DrawArc(&edge, 7, 7, 98, 98, 24, 54);
  g.DrawArc(&edge, 6, 6, 100, 100, 296, 42);
  std::wstring title = percent < 0 ? L"\u2014" : std::to_wstring(percent) + L"%";
  Label(g, title.c_str(), 26, 31.4f);
  Label(g, rate, 65, 12.6f);
}

// Fade the outer 7% of the radius. Layered windows require premultiplied BGRA.
void FeatherRim(BYTE* pixels, int size) {
  const float radius = size * .5f;
  const float inner = radius * .93f;
  for (int y = 0; y < size; ++y) {
    const float dy = y + .5f - radius;
    for (int x = 0; x < size; ++x) {
      const float dx = x + .5f - radius;
      const float squared = dx * dx + dy * dy;
      if (squared <= inner * inner) continue;
      const float t = std::max(0.f, (radius - std::sqrt(squared)) / (radius - inner));
      const float opacity = t * t * (3 - 2 * t);
      BYTE* pixel = pixels + (y * size + x) * 4;
      for (int i = 0; i < 4; ++i) pixel[i] = static_cast<BYTE>(pixel[i] * opacity + .5f);
    }
  }
}

// One unowned popup so minimizing the Flutter runner cannot hide it.
class Ball {
 public:
  explicit Ball(HWND main) : main_(main) {}
  ~Ball() {
    if (window_) DestroyWindow(window_);
    if (token_) GdiplusShutdown(token_);
  }

  void Hide() {
    if (!window_) return;
    KillTimer(window_, 1);
    SendMessage(tip_, TTM_POP, 0, 0);
    ShowWindow(window_, SW_HIDE);
  }

  bool Show(int percent, const std::string& rate, const std::string& detail) {
    if (!window_ && !Create()) return false;
    percent_ = percent;
    rate_ = Wide(rate);
    detail_ = Wide(detail);
    tool_.lpszText = detail_.data();
    SendMessage(tip_, TTM_UPDATETIPTEXT, 0, reinterpret_cast<LPARAM>(&tool_));
    if (!IsWindowVisible(window_)) {
      level_ = Target();
      Fit();
      Draw();
      ShowWindow(window_, SW_SHOWNOACTIVATE);
      SetTimer(window_, 1, 33, nullptr);
    }
    return true;
  }

 private:
  float Target() const { return percent_ < 0 ? .5f : percent_ / 100.f; }

  bool Create() {
    GdiplusStartupInput input;
    if (!token_ && GdiplusStartup(&token_, &input, nullptr) != Ok) return false;
    WNDCLASS wc{};
    wc.style = CS_DBLCLKS;
    wc.hInstance = GetModuleHandle(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_HAND);
    wc.lpszClassName = kClass;
    wc.lpfnWndProc = Proc;
    RegisterClass(&wc);
    RECT area{};
    SystemParametersInfo(SPI_GETWORKAREA, 0, &area, 0);
    POINT pos{area.right - 180, area.top + 100};
    DWORD bytes = sizeof(pos);
    POINT saved{};
    if (RegGetValue(HKEY_CURRENT_USER, kKey, L"Position", RRF_RT_REG_BINARY,
                    nullptr, &saved, &bytes) == ERROR_SUCCESS && bytes == sizeof(saved)) pos = saved;
    window_ = CreateWindowEx(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        kClass, L"Gopeed", WS_POPUP, pos.x, pos.y, kDiameterDip, kDiameterDip, nullptr, nullptr, wc.hInstance, nullptr);
    if (!window_) return false;
    SetWindowLongPtr(window_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    tip_ = CreateWindowEx(WS_EX_TOPMOST, TOOLTIPS_CLASS, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
        0, 0, 0, 0, window_, nullptr, wc.hInstance, nullptr);
    tool_.cbSize = sizeof(tool_);
    tool_.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
    tool_.hwnd = window_;
    tool_.uId = reinterpret_cast<UINT_PTR>(window_);
    SendMessage(tip_, TTM_SETMAXTIPWIDTH, 0, 430);
    SendMessage(tip_, TTM_ADDTOOL, 0, reinterpret_cast<LPARAM>(&tool_));
    return true;
  }

  void Fit() {
    RECT r;
    GetWindowRect(window_, &r);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfo(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST), &info)) return;
    auto a = info.rcWork;
    int size = MulDiv(kDiameterDip, GetDpiForWindow(window_), 96);
    SetWindowPos(window_, HWND_TOPMOST,
        std::clamp(r.left, a.left, std::max(a.left, a.right - size)),
        std::clamp(r.top, a.top, std::max(a.top, a.bottom - size)), size, size, SWP_NOACTIVATE);
  }

  void Draw() {
    RECT r;
    GetWindowRect(window_, &r);
    int size = r.right - r.left;
    if (size <= 0) return;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = size;
    info.bmiHeader.biHeight = -size;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* pixels = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP image = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    if (image) {
      {
        Bitmap bitmap(size, size, size * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(pixels));
        Graphics g(&bitmap);
        g.Clear(Color(0, 0, 0, 0));
        g.ScaleTransform(size / kArtworkSize, size / kArtworkSize);
        level_ += .18f * (Target() - level_);
        Paint(g, level_, static_cast<float>(GetTickCount64() % 10000000) * .0014f, percent_, rate_.c_str());
      }
      FeatherRim(static_cast<BYTE*>(pixels), size);
      auto old = SelectObject(dc, image);
      POINT src{}, dst{r.left, r.top};
      SIZE extent{size, size};
      BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
      UpdateLayeredWindow(window_, nullptr, &dst, &extent, dc, &src, 0, &blend, ULW_ALPHA);
      SelectObject(dc, old);
      DeleteObject(image);
    }
    DeleteDC(dc);
  }

  static LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
    auto self = reinterpret_cast<Ball*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    if (self) {
      switch (msg) {
        case WM_TIMER:
          if (w == 1 && IsWindowVisible(hwnd)) self->Draw();
          return 0;
        case WM_LBUTTONDOWN:
          GetCursorPos(&self->cursor_);
          GetWindowRect(hwnd, &self->start_);
          SetCapture(hwnd);
          return 0;
        case WM_MOUSEMOVE:
          if (GetCapture() == hwnd) {
            POINT p;
            GetCursorPos(&p);
            SetWindowPos(hwnd, nullptr, self->start_.left + p.x - self->cursor_.x,
                self->start_.top + p.y - self->cursor_.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
          }
          return 0;
        case WM_LBUTTONUP: {
          if (GetCapture() != hwnd) return 0;
          ReleaseCapture();
          self->Fit();
          RECT r;
          GetWindowRect(hwnd, &r);
          POINT p{r.left, r.top};
          RegSetKeyValue(HKEY_CURRENT_USER, kKey, L"Position", REG_BINARY, &p, sizeof(p));
          return 0;
        }
        case WM_LBUTTONDBLCLK:
          ShowWindow(self->main_, IsIconic(self->main_) ? SW_RESTORE : SW_SHOW);
          SetForegroundWindow(self->main_);
          return 0;
        case WM_DISPLAYCHANGE:
        case WM_SETTINGCHANGE:
        case WM_DPICHANGED:
          self->Fit();
          return 0;
        case WM_CLOSE:
          self->Hide();
          return 0;
      }
    }
    return DefWindowProc(hwnd, msg, w, l);
  }

  HWND main_, window_ = nullptr, tip_ = nullptr;
  TOOLINFO tool_{};
  ULONG_PTR token_ = 0;
  RECT start_{};
  POINT cursor_{};
  int percent_ = 0;
  float level_ = 0;
  std::wstring rate_, detail_;
};
}  // namespace

void RegisterFloatingBall(flutter::BinaryMessenger* messenger, HWND main) {
  flutter::MethodChannel<flutter::EncodableValue> channel(
      messenger, "gopeed/floating_ball", &flutter::StandardMethodCodec::GetInstance());
  channel.SetMethodCallHandler([ball = std::make_shared<Ball>(main)](const auto& call, auto result) {
    if (call.method_name() == "hide") {
      ball->Hide();
    } else if (call.method_name() == "show") {
      const auto* args = std::get_if<flutter::EncodableList>(call.arguments());
      if (!args || args->size() != 3) return result->Error("invalid_arguments");
      auto percent = std::get_if<int32_t>(&args->at(0));
      auto rate = std::get_if<std::string>(&args->at(1));
      auto detail = std::get_if<std::string>(&args->at(2));
      if (!percent || !rate || !detail || !ball->Show(*percent, *rate, *detail)) return result->Error("ball_failed");
    } else {
      return result->NotImplemented();
    }
    result->Success();
  });
}
