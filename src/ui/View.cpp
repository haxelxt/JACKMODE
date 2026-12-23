#include "ui/View.h"
#include <commctrl.h>
#include <algorithm>
#include <cmath>
#include <format>

namespace mono {
namespace {
constexpr COLORREF paper = RGB(255,255,255), canvas = RGB(242,246,249);
constexpr COLORREF navy = RGB(18,33,53), ink = RGB(28,48,69), muted = RGB(79,101,122);
constexpr COLORREF edge = RGB(213,224,233), teal = RGB(0,112,107), mint = RGB(94,231,201);
constexpr COLORREF soft = RGB(222,246,241), pale = RGB(238,244,249), red = RGB(175,46,63);

RECT units(HWND dialog, int x, int y, int right, int bottom) {
    RECT rect{x,y,right,bottom};
    MapDialogRect(dialog, &rect);
    return rect;
}

void box(HDC dc, RECT rect, COLORREF fill, COLORREF line, int radius = 0) {
    auto brush = SelectObject(dc, GetStockObject(DC_BRUSH));
    auto pen = SelectObject(dc, GetStockObject(DC_PEN));
    SetDCBrushColor(dc, fill);
    SetDCPenColor(dc, line);
    RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, radius, radius);
    SelectObject(dc, brush);
    SelectObject(dc, pen);
}

void label(HDC dc, RECT rect, HFONT font, COLORREF color, const wchar_t* text, UINT flags = DT_LEFT) {
    auto old = SelectObject(dc, font);
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, text, -1, &rect, DT_SINGLELINE | DT_VCENTER | flags);
    SelectObject(dc, old);
}

constexpr int lastField = ID_DETAILS + 21;
bool heading(int id) {
    return id == ID_LIVE_TITLE || id == ID_LOCAL_TITLE || id == ID_MODE_TITLE
        || id == ID_LOG_TITLE || id == ID_DETAILS || id == ID_DETAILS + 11
        || id == ID_MIX_TITLE || id == ID_DIRECT_TITLE;
}
bool key(int id) {
    return id >= ID_DETAILS && id <= lastField && (id-ID_DETAILS)%11%2 == 1;
}
bool tab(int id) { return id >= ID_HYBRID_TAB && id <= ID_LOG; }
constexpr std::array combos{ID_ROUTE, ID_GAIN, ID_MIX_LEVEL, ID_DIRECT_LEVEL, ID_MIX_CUT, ID_DIRECT_CUT};
bool isCombo(int id) { return std::find(combos.begin(), combos.end(), id) != combos.end(); }

int owner(int id) {
    if (id >= ID_MIX_TITLE && id <= ID_USE_HYBRID) return ID_HYBRID_TAB;
    if (id >= ID_CORRELATION && id <= ID_RESCUE) return ID_DEBUG;
    if (id >= ID_DETAILS && id <= lastField) return ID_STATE;
    if (id >= ID_LOG_TITLE && id <= ID_LOG_COUNT) return ID_LOG;
    if (tab(id) || id == ID_BADGE || id == ID_HEADPHONES || id == ID_STATUS
        || id == ID_STOP || id == IDCANCEL) return 0;
    return ID_CONTROLS;
}
}

View::~View() {
    for (auto font : {bold_, heading_, brand_, small_, mono_}) DeleteObject(font);
}

void View::fonts() {
    SendDlgItemMessageW(dialog_, ID_ROUTE, CB_SETDROPPEDWIDTH, units(dialog_,0,0,280,0).right, 0);
    for (int id : combos)
        SendDlgItemMessageW(dialog_, id, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), units(dialog_,0,0,0,15).bottom);
    normal_ = reinterpret_cast<HFONT>(SendMessageW(dialog_, WM_GETFONT, 0, 0));
    LOGFONTW base{};
    GetObjectW(normal_, sizeof(base), &base);
    auto make = [&](HFONT& font, int percent, int weight, const wchar_t* face) {
        auto spec = base;
        spec.lfHeight = MulDiv(base.lfHeight, percent, 100);
        spec.lfWeight = weight;
        wcscpy_s(spec.lfFaceName, face);
        auto old = font;
        font = CreateFontIndirectW(&spec);
        if (old) DeleteObject(old);
    };
    make(bold_, 100, FW_SEMIBOLD, L"Segoe UI");
    make(heading_, 117, FW_SEMIBOLD, L"Segoe UI");
    make(brand_, 148, FW_BOLD, L"Segoe UI");
    make(small_, 93, FW_NORMAL, L"Segoe UI");
    make(mono_, 100, FW_NORMAL, L"Consolas");
    for (auto child = GetWindow(dialog_, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        const int id = GetDlgCtrlID(child);
        HFONT font = nullptr;
        if (heading(id)) font = heading_;
        else if (id == ID_HISTORY) font = mono_;
        else if (key(id) || id == ID_MODE_HINT || id == ID_LOG_COUNT) font = small_;
        else if (id == ID_EAR_TITLE || id == ID_GAIN_TITLE || (id >= ID_DETAILS && id <= lastField)) font = bold_;
        if (font) SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
    }
}

void View::init(HWND dialog) {
    dialog_ = dialog;
    fonts();
    for (auto child = GetWindow(dialog, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        wchar_t name[32]{};
        GetClassNameW(child, name, 32);
        if ((!lstrcmpiW(name, L"Button") && GetDlgCtrlID(child) != ID_MATCH) || !lstrcmpiW(name, L"ComboBox"))
            SetWindowSubclass(child, controlProc, 1, reinterpret_cast<DWORD_PTR>(this));
    }
    SendDlgItemMessageW(dialog, ID_HISTORY, EM_SETLIMITTEXT, 1024*1024, 0);

    select(ID_CONTROLS);
}

void View::select(int page) {
    page_ = page;
    for (auto child = GetWindow(dialog_, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        const int section = owner(GetDlgCtrlID(child));
        const bool shared = section == ID_STATE && page == ID_DEBUG;
        if (section) ShowWindow(child, section == page || shared ? SW_SHOWNA : SW_HIDE);
    }
    if (page == ID_LOG) showLog();

    RedrawWindow(dialog_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

void View::details(const Fields& values) {
    for (int i = 0; i <= 21; ++i) {
        if (fields_[i] == values[i]) continue;
        fields_[i] = values[i];
        SetDlgItemTextW(dialog_, ID_DETAILS + i, values[i].c_str());
    }
}

void View::status(Tone tone, const std::wstring& text, const std::wstring& message) {
    tone_ = tone;
    SetDlgItemTextW(dialog_, ID_BADGE, text.c_str());
    InvalidateRect(GetDlgItem(dialog_, ID_BADGE), nullptr, FALSE);
    SetDlgItemTextW(dialog_, ID_STATUS, message.c_str());
}

void View::log(const std::wstring& text) {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    entries_.push_back(std::format(L"{:02}:{:02}:{:02}   {}\r\n", now.wHour, now.wMinute, now.wSecond, text));
    if (entries_.size() > 200) entries_.pop_front();
    if (page_ == ID_LOG) showLog();
}

void View::showLog() {
    std::wstring content;
    for (const auto& entry : entries_) content += entry;
    auto edit = GetDlgItem(dialog_, ID_HISTORY);
    SetWindowTextW(edit, content.c_str());
    SendMessageW(edit, EM_SETSEL, content.size(), content.size());
    SendMessageW(edit, EM_SCROLLCARET, 0, 0);
    const auto count = std::format(L"{} / 200 eventi  ·  In memoria", entries_.size());
    SetDlgItemTextW(dialog_, ID_LOG_COUNT, count.c_str());
    for (int id : {ID_COPY, ID_CLEAR}) EnableWindow(GetDlgItem(dialog_, id), !entries_.empty());
}

void View::clear() {
    entries_.clear();
    SetFocus(GetDlgItem(dialog_, ID_HISTORY));
    showLog();
}

void View::copy() {
    auto edit = GetDlgItem(dialog_, ID_HISTORY);
    DWORD first{}, last{};
    SendMessageW(edit, EM_GETSEL, reinterpret_cast<WPARAM>(&first), reinterpret_cast<LPARAM>(&last));
    SendMessageW(edit, EM_SETSEL, 0, -1);
    SendMessageW(edit, WM_COPY, 0, 0);
    SendMessageW(edit, EM_SETSEL, first, last);
}

void View::paint(HDC dc) const {
    auto rect = [&](int x, int y, int r, int b) { return units(dialog_, x,y,r,b); };
    RECT area{};
    GetClientRect(dialog_, &area);
    box(dc, area, canvas, canvas);
    box(dc, rect(0,0,472,36), navy, navy);
    int bars[] = {4,10,19,12,6};
    for (int i = 0; i < 5; ++i) {
        int x = 16 + 4*i, y = 18 - bars[i]/2;
        box(dc, rect(x,y,x+2,y+bars[i]), mint, mint, 4);
    }
    label(dc, rect(41,0,144,36), brand_, paper, L"MonoSpace");
    label(dc, rect(16,37,58,64), bold_, muted, L"Uscita");
    auto card = [&](int x, int y, int r, int b) {
        box(dc, rect(x,y,r,b), paper, edge, rect(0,0,11,0).right);
    };
    if (page_ == ID_CONTROLS) {
        card(14,64,262,173);
        card(14,181,262,264);
        card(272,64,458,264);
    } else if (page_ == ID_HYBRID_TAB) {
        card(14,64,232,196);
        card(240,64,458,196);
        card(14,204,458,264);
    } else if (page_ == ID_LOG) {
        card(14,64,458,264);
    } else {
        card(14,64,232,264);
        card(240,64,458,264);
        for (int y : {93,125,157,189,221}) {
            for (int x : {27,253}) {
                auto line = rect(x,y,x+192,y+1);
                line.bottom = line.top + 1;
                box(dc, line, pale, pale);
            }
        }
    }
}

void View::meters(float correlation, float dominance, float rescue) {
    meters_ = {correlation, dominance, rescue};
    for (int id = ID_CORRELATION; id <= ID_RESCUE; ++id)
        InvalidateRect(GetDlgItem(dialog_, id), nullptr, FALSE);
}

void View::indicator(const DRAWITEMSTRUCT& item) const {
    auto dc = item.hDC;
    auto r = item.rcItem;
    if (item.CtlID != ID_BADGE) {
        box(dc, r, paper, paper);
        const bool centered = item.CtlID == ID_CORRELATION;
        const auto value = meters_[item.CtlID - ID_CORRELATION];
        InflateRect(&r, 0, -r.bottom/3);
        box(dc, r, pale, pale, 6);
        const LONG zero = centered ? r.right/2 : 0;
        const LONG tip = zero + std::lround((r.right-zero) * static_cast<double>(value));
        if (tip != zero) {
            RECT level{std::min(tip,zero), r.top, std::max(tip,zero), r.bottom};
            const auto color = value < 0.f ? RGB(192,111,30) : teal;
            box(dc, level, color, color, 5);
        }
        if (centered) box(dc, {zero-1,r.top-2,zero+1,r.bottom+2}, muted, muted);
        return;
    }
    box(dc, r, canvas, canvas);
    auto fill = tone_ == Tone::on ? soft : tone_ == Tone::error ? RGB(255,230,232) :
                tone_ == Tone::busy ? RGB(255,239,205) : RGB(225,233,241);
    auto color = tone_ == Tone::on ? teal : tone_ == Tone::error ? red :
                 tone_ == Tone::busy ? RGB(135,81,8) : muted;
    box(dc, r, fill, fill, r.bottom);
    wchar_t text[80]{};
    GetWindowTextW(item.hwndItem, text, 80);
    label(dc, r, bold_, color, text, DT_CENTER);
}

HBRUSH View::colors(HDC dc, HWND child) const {
    int id = GetDlgCtrlID(child);
    bool background = id == ID_STATUS || id == ID_HEADPHONES;
    COLORREF color = background ? canvas : paper;
    SetBkColor(dc, color);
    SetDCBrushColor(dc, color);
    SetTextColor(dc, id == ID_STATUS && tone_ == Tone::error ? red :
        key(id) || id == ID_LIVE_HINT || id == ID_MODE_HINT || id == ID_LOG_COUNT
        || id == ID_MIX_HINT || id == ID_DIRECT_HINT ? muted : ink);
    return static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
}

void View::drawControl(HWND child, HDC dc) const {
    int id = GetDlgCtrlID(child);
    RECT r{};
    GetClientRect(child, &r);
    const bool combo = isCombo(id);
    const auto flags = combo ? 0 : SendMessageW(child, BM_GETSTATE, 0, 0);
    const bool disabled = !IsWindowEnabled(child);
    const bool hovered = (flags & (BST_HOT | BST_PUSHED)) != 0;
    const bool mode = id >= ID_REF && id <= ID_MODE_LAST;
    const bool ear = id == ID_LEFT || id == ID_RIGHT;
    const bool selected = (mode || ear) && (flags & BST_CHECKED);
    const bool primary = id == ID_LIVE || id == ID_PLAY || id == ID_USE_HYBRID;
    const bool footer = id == ID_STOP || id == IDCANCEL;
    const bool stop = id == ID_STOP && !disabled;
    const bool active = tab(id) && id == page_;
    const bool strong = active || selected || primary || stop;
    wchar_t text[100]{};
    GetWindowTextW(child, text, 100);
    auto ui = SendMessageW(child, WM_QUERYUISTATE, 0, 0);
    UINT align = (ui & UISF_HIDEACCEL) ? DT_HIDEPREFIX : 0;
    if (combo) {
        const auto radius = units(dialog_,0,0,7,0).right;
        box(dc, r, paper, paper);
        box(dc, r, disabled ? pale : paper, GetFocus() == child ? teal : edge, radius);
        RECT inner = r;
        inner.left += radius;
        inner.right -= 3 * radius;
        if (id == ID_ROUTE && !text[0]) wcscpy_s(text, L"Nessuna sorgente");
        label(dc, inner, normal_, disabled ? muted : ink, text, DT_NOPREFIX | DT_END_ELLIPSIS);
        const auto x = r.right - 2*radius, y = r.bottom/2;
        POINT points[]{{x-radius/3,y-radius/6}, {x,y+radius/6}, {x+radius/3,y-radius/6}};
        auto pen = SelectObject(dc, GetStockObject(DC_PEN));
        SetDCPenColor(dc, muted);
        Polyline(dc, points, 3);
        SelectObject(dc, pen);
    } else if (tab(id)) {
        auto fill = hovered ? RGB(37,56,78) : navy;
        box(dc, r, fill, fill);
        if (active) {
            auto line = r;
            line.top = r.bottom - std::max(3L, r.bottom/16);
            InflateRect(&line, -r.right/6, 0);
            box(dc, line, mint, mint);
        }
        label(dc, r, bold_, active ? paper : RGB(194,209,224), text, align | DT_CENTER);
    } else {
        const auto radius = units(dialog_,0,0,7,0).right;
        box(dc, r, footer ? canvas : paper, footer ? canvas : paper);
        const auto fill = disabled ? (selected ? soft : pale) : stop ? (hovered ? RGB(150,33,48) : red) :
            primary ? (hovered ? RGB(0,87,83) : teal) : selected ? soft : hovered ? pale : paper;
        const auto border = (mode || primary || stop || disabled) ? fill : selected ? teal : edge;
        box(dc, r, fill, border, radius);
        const auto color = disabled ? (selected ? teal : RGB(102,119,135)) : primary || stop ? paper : selected ? teal : ink;
        auto inner = r;
        if (mode) {
            inner.left += radius;
            if (selected) {
                auto dot = inner;
                dot.left = dot.right - 2*radius;
                dot.right -= radius;
                InflateRect(&dot, 0, -(r.bottom-radius)/2);
                box(dc, dot, teal, teal, radius);
            }
        }
        label(dc, inner, strong ? bold_ : normal_, color, text, align | (mode ? DT_LEFT : DT_CENTER));
    }
    if (GetFocus() == child && !(ui & UISF_HIDEFOCUS)) {
        InflateRect(&r, -3, -3);
        DrawFocusRect(dc, &r);
    }
}

LRESULT CALLBACK View::controlProc(HWND child, UINT message, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
    auto* view = reinterpret_cast<View*>(data);
    if (message == WM_PAINT) {
        PAINTSTRUCT ps{};
        auto dc = BeginPaint(child, &ps);
        view->drawControl(child, dc);
        EndPaint(child, &ps);
        return 0;
    }
    if (message == WM_PRINTCLIENT || (message == WM_PRINT && isCombo(GetDlgCtrlID(child)))) {
        view->drawControl(child, reinterpret_cast<HDC>(w));
        return 0;
    }
    if (message == WM_ERASEBKGND) return TRUE;
    if (message == WM_NCDESTROY) RemoveWindowSubclass(child, controlProc, 1);
    auto result = DefSubclassProc(child, message, w, l);
    if (message == CB_SETCURSEL || message == CB_RESETCONTENT || message == WM_KEYUP ||
        message == BM_SETCHECK || message == WM_SETFOCUS || message == WM_KILLFOCUS ||
        message == WM_ENABLE || message == BM_SETSTATE || message == WM_UPDATEUISTATE)
        InvalidateRect(child, nullptr, FALSE);
    return result;
}
}
