#pragma once
#include "ui/Controls.h"
#include <windows.h>
#include <array>
#include <deque>
#include <string>

namespace mono {
enum class Tone { neutral, busy, on, error };

class View {
public:
    using Fields = std::array<std::wstring, 22>;
    ~View();
    void init(HWND dialog);
    void fonts();
    void select(int tab);
    int page() const { return page_; }
    void details(const Fields& values);
    void meters(float correlation, float dominance, float rescue);
    void status(Tone tone, const std::wstring& label, const std::wstring& message);
    void log(const std::wstring& text);
    void clear();
    void copy();
    void paint(HDC dc) const;
    void indicator(const DRAWITEMSTRUCT& item) const;
    HBRUSH colors(HDC dc, HWND child) const;

private:
    static LRESULT CALLBACK controlProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    void drawControl(HWND child, HDC dc) const;
    void showLog();

    HWND dialog_{};
    int page_{ID_CONTROLS};
    Tone tone_{};
    HFONT normal_{}, bold_{}, heading_{}, brand_{}, small_{}, mono_{};
    std::deque<std::wstring> entries_;
    Fields fields_{};
    std::array<float, 3> meters_{};
};
}
