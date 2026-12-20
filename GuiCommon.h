#pragma once
// Everything the GUI windows share: the includes (in the right order), colours, small helpers,
// the application class and RoleFrame, the base class of every role window.

#include <wx/wx.h>
#include <wx/listctrl.h>
#include <wx/notebook.h>
#include <wx/scrolwin.h>
#include <wx/timer.h>

// Windows (pulled in by wxWidgets) defines ERROR as a macro, which breaks Logging.h
#ifdef ERROR
#undef ERROR
#endif

#include <cmath>
#include <ctime>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "Utils/AppContext.h"

// ---------- text helpers ----------

inline wxString ws(const std::string& text) {
    return wxString::FromUTF8(text.c_str());
}

inline std::string utf8(const wxString& text) {
    return std::string(text.utf8_str().data());
}

inline wxString money(double value) {
    return wxString::Format("%.2f", value);
}

// ---------- look and feel ----------

namespace Gui {
    inline wxColour accentColour() { return wxColour(255, 138, 61); }
    inline wxColour textColour() { return wxColour(33, 37, 48); }
    inline wxColour mutedColour() { return wxColour(115, 120, 135); }
    inline wxColour pageColour() { return wxColour(244, 245, 249); }
    inline wxColour columnColour() { return wxColour(232, 235, 242); }
    inline wxColour goodColour() { return wxColour(46, 160, 110); }
    inline wxColour warnColour() { return wxColour(232, 150, 30); }
    inline wxColour infoColour() { return wxColour(55, 125, 225); }
    inline wxColour badColour() { return wxColour(200, 50, 50); }

    // set size, weight and colour of a label in one call
    inline void style(wxWindow* window, int points, bool bold, const wxColour& colour) {
        wxFont font = window->GetFont();
        font.SetPointSize(points);
        font.SetWeight(bold ? wxFONTWEIGHT_BOLD : wxFONTWEIGHT_NORMAL);
        window->SetFont(font);
        window->SetForegroundColour(colour);
    }

    // today's date as YYYYMMDD and the current hour (0-23), like localNow() in Main.cpp
    inline void localNow(int& date, int& hour) {
        std::time_t now = std::time(nullptr);
        std::tm local{};
        localtime_s(&local, &now);
        date = (local.tm_year + 1900) * 10000 + (local.tm_mon + 1) * 100 + local.tm_mday;
        hour = local.tm_hour;
    }
}

// ---------- the same messages the console menus show ----------

inline wxString describe(EditResult r) {
    switch (r) {
    case EditResult::OK:              return "";
    case EditResult::NOT_FOUND:       return "That order no longer exists.";
    case EditResult::NOT_YOURS:       return "That is not your order.";
    case EditResult::ALREADY_STARTED: return "The kitchen has already started that order, so it can no longer be changed.";
    case EditResult::BAD_QUANTITY:    return "Quantity must be from 1 to 999 (per dish, in total).";
    case EditResult::NOT_IN_ORDER:    return "That dish is not in the order.";
    case EditResult::WOULD_EMPTY:     return "That would leave the order empty. Use Cancel order instead.";
    case EditResult::NOT_ALLOWED:     return "Your account is not allowed to do that.";
    }
    return "";
}

inline wxString describe(CheckoutResult r) {
    switch (r) {
    case CheckoutResult::OK:           return "";
    case CheckoutResult::NOT_FOUND:    return "No such active order.";
    case CheckoutResult::NOT_ALLOWED:  return "That order cannot be paid from this account.";
    case CheckoutResult::NOT_READY:    return "That order is not ready yet.";
    case CheckoutResult::ALREADY_PAID: return "That order has already been paid.";
    case CheckoutResult::INSUFFICIENT: return "That is not enough to cover the bill.";
    case CheckoutResult::BAD_TIP:      return "That tip is not allowed.";
    }
    return "";
}

inline wxString describe(CancelResult r) {
    switch (r) {
    case CancelResult::OK:              return "";
    case CancelResult::NOT_FOUND:       return "No such order.";
    case CancelResult::NOT_YOURS:       return "That is not your order.";
    case CancelResult::ALREADY_STARTED: return "The kitchen has already started that order, so it cannot be cancelled.";
    case CancelResult::NOT_ALLOWED:     return "Your account is not allowed to do that.";
    }
    return "";
}

// ---------- the application owns the shared context ----------

class RestaurantApp : public wxApp {
public:
    bool OnInit() override;
    int OnExit() override;
    AppContext& context() { return *ctx_; }

private:
    std::unique_ptr<AppContext> ctx_;
};

wxDECLARE_APP(RestaurantApp);

// ---------- the base class of every role window ----------
// It draws the orange top bar with the user's name and the Log out button, and gives each
// screen a body panel plus a few helpers. Closing the window logs out and shows the login again.

class RoleFrame : public wxFrame {
public:
    typedef std::function<void()> LogoutHandler;

    RoleFrame(const Actor& me, const wxSize& size, LogoutHandler onLogout)
        : wxFrame(nullptr, wxID_ANY, "RestaurantHub - " + ws(roleToString(me.role)),
            wxDefaultPosition, size),
        me_(me), onLogout_(onLogout) {
        wxPanel* root = new wxPanel(this);
        wxBoxSizer* rootSizer = new wxBoxSizer(wxVERTICAL);

        wxPanel* bar = new wxPanel(root);
        bar->SetBackgroundColour(Gui::accentColour());
        wxBoxSizer* barSizer = new wxBoxSizer(wxHORIZONTAL);
        wxStaticText* title = new wxStaticText(bar, wxID_ANY, "RestaurantHub");
        Gui::style(title, 16, true, *wxWHITE);
        wxStaticText* who = new wxStaticText(bar, wxID_ANY, ws(me.username) + "   |   " + ws(roleToString(me.role)));
        Gui::style(who, 10, false, wxColour(255, 240, 230));
        wxButton* logoutButton = new wxButton(bar, wxID_ANY, "Log out");
        barSizer->Add(title, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 18);
        barSizer->Add(who, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 20);
        barSizer->AddStretchSpacer(1);
        barSizer->Add(logoutButton, 0, wxALIGN_CENTER_VERTICAL | wxALL, 10);
        bar->SetSizer(barSizer);
        rootSizer->Add(bar, 0, wxEXPAND);

        body_ = new wxPanel(root);
        body_->SetBackgroundColour(Gui::pageColour());
        rootSizer->Add(body_, 1, wxEXPAND);
        root->SetSizer(rootSizer);

        CreateStatusBar();

        logoutButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Close(); });
        Bind(wxEVT_CLOSE_WINDOW, &RoleFrame::OnClose, this);
        Centre();
    }

protected:
    wxPanel* body() { return body_; }
    const Actor& me() const { return me_; }
    AppContext& ctx() { return wxGetApp().context(); }

    // a message in the status bar at the bottom
    void say(const wxString& text, bool isError = false) {
        (void)isError;
        SetStatusText(text);
    }

    // call with the result of a save: warns if the data could not be written
    void persisted(bool ok, const wxString& what) {
        if (!ok) say("Warning: could not save " + what + " to disk.", true);
    }

    void tell(const wxString& message, long icon = wxICON_INFORMATION) {
        wxMessageBox(message, "RestaurantHub", wxOK | icon, this);
    }

private:
    void OnClose(wxCloseEvent&) {
        if (onLogout_) onLogout_();
        Destroy();
    }

    Actor me_;
    LogoutHandler onLogout_;
    wxPanel* body_;
};