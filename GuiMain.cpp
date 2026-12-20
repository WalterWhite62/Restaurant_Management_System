#include "GuiCommon.h"
#include <filesystem>
#include "ChefFrame.h"
#include "CashierFrame.h"

// ---------- login window ----------

class LoginFrame : public wxFrame {
public:
    LoginFrame()
        : wxFrame(nullptr, wxID_ANY, "RestaurantHub - Log in", wxDefaultPosition, wxSize(460, 560),
            wxDEFAULT_FRAME_STYLE & ~(wxRESIZE_BORDER | wxMAXIMIZE_BOX)) {
        panel_ = new wxPanel(this);
        wxBoxSizer* root = new wxBoxSizer(wxVERTICAL);

        // coloured banner
        wxPanel* banner = new wxPanel(panel_);
        banner->SetBackgroundColour(Gui::accentColour());
        wxBoxSizer* bannerSizer = new wxBoxSizer(wxVERTICAL);
        wxStaticText* title = new wxStaticText(banner, wxID_ANY, "RestaurantHub");
        Gui::style(title, 24, true, *wxWHITE);
        wxStaticText* subtitle = new wxStaticText(banner, wxID_ANY, "Restaurant management system");
        Gui::style(subtitle, 10, false, wxColour(255, 240, 230));
        bannerSizer->AddSpacer(26);
        bannerSizer->Add(title, 0, wxALIGN_CENTER);
        bannerSizer->Add(subtitle, 0, wxALIGN_CENTER | wxTOP, 4);
        bannerSizer->AddSpacer(26);
        banner->SetSizer(bannerSizer);
        root->Add(banner, 0, wxEXPAND);

        // form
        wxBoxSizer* form = new wxBoxSizer(wxVERTICAL);
        form->Add(new wxStaticText(panel_, wxID_ANY, "Username"), 0, wxBOTTOM, 4);
        usernameBox_ = new wxTextCtrl(panel_, wxID_ANY, "", wxDefaultPosition, wxSize(-1, 32), wxTE_PROCESS_ENTER);
        form->Add(usernameBox_, 0, wxEXPAND | wxBOTTOM, 14);
        form->Add(new wxStaticText(panel_, wxID_ANY, "Password"), 0, wxBOTTOM, 4);
        passwordBox_ = new wxTextCtrl(panel_, wxID_ANY, "", wxDefaultPosition, wxSize(-1, 32),
            wxTE_PASSWORD | wxTE_PROCESS_ENTER);
        form->Add(passwordBox_, 0, wxEXPAND | wxBOTTOM, 18);

        wxButton* loginButton = new wxButton(panel_, wxID_ANY, "Log in", wxDefaultPosition, wxSize(-1, 38));
        form->Add(loginButton, 0, wxEXPAND);

        messageLabel_ = new wxStaticText(panel_, wxID_ANY, "");
        form->Add(messageLabel_, 0, wxEXPAND | wxTOP, 12);

        form->AddStretchSpacer(1);

        wxButton* signUpButton = new wxButton(panel_, wxID_ANY, "New customer? Create an account",
            wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
        form->Add(signUpButton, 0, wxALIGN_CENTER);

        wxStaticText* hint = new wxStaticText(panel_, wxID_ANY,
            "Starter accounts: admin, waiter, chef, cashier, customer (password: name + 123)");
        hint->SetForegroundColour(wxColour(130, 130, 130));
        form->Add(hint, 0, wxALIGN_CENTER | wxTOP, 8);

        root->Add(form, 1, wxEXPAND | wxALL, 32);
        panel_->SetSizer(root);

        CreateStatusBar();
        AppContext& ctx = wxGetApp().context();
        SetStatusText(wxString::Format("Loaded %d menu item(s) and %d account(s)",
            static_cast<int>(ctx.menu.size()),
            static_cast<int>(ctx.auth.userCount())));

        loginButton->Bind(wxEVT_BUTTON, &LoginFrame::OnLogin, this);
        passwordBox_->Bind(wxEVT_TEXT_ENTER, &LoginFrame::OnLogin, this);
        usernameBox_->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) { passwordBox_->SetFocus(); });
        signUpButton->Bind(wxEVT_BUTTON, &LoginFrame::OnSignUp, this);

        usernameBox_->SetFocus();
        Centre();
    }

    // called when somebody logs out and this window comes back
    void ShowAgain() {
        ShowMessage("", false);
        usernameBox_->Clear();
        passwordBox_->Clear();
        Show(true);
        Raise();
        usernameBox_->SetFocus();
    }

private:
    void ShowMessage(const wxString& text, bool isError) {
        messageLabel_->SetForegroundColour(isError ? wxColour(200, 40, 40) : wxColour(30, 130, 80));
        messageLabel_->SetLabel(text);
        messageLabel_->Wrap(380);
        panel_->Layout();
    }

    void OnLogin(wxCommandEvent& event);
    void OnSignUp(wxCommandEvent& event);

    wxPanel* panel_;
    wxTextCtrl* usernameBox_;
    wxTextCtrl* passwordBox_;
    wxStaticText* messageLabel_;
};

// ---------- a stand-in for the screens that are not built yet ----------

class PlaceholderFrame : public RoleFrame {
public:
    PlaceholderFrame(const Actor& me, LogoutHandler onLogout)
        : RoleFrame(me, wxSize(760, 480), onLogout) {
        wxBoxSizer* sizer = new wxBoxSizer(wxVERTICAL);
        wxStaticText* heading = new wxStaticText(body(), wxID_ANY,
            "The " + ws(roleToString(me.role)) + " screen is built in the next batch.");
        Gui::style(heading, 15, true, Gui::textColour());
        sizer->Add(heading, 0, wxALL, 28);
        body()->SetSizer(sizer);
    }
};

// ---------- open the window that belongs to the role ----------

static void openRoleWindow(LoginFrame* login, const Actor& me) {
    RoleFrame::LogoutHandler back = [login]() { login->ShowAgain(); };
    RoleFrame* frame = nullptr;
    switch (me.role) {
    case Role::CHEF:    frame = new ChefFrame(me, back); break;
    case Role::CASHIER: frame = new CashierFrame(me, back); break;
    default:            frame = new PlaceholderFrame(me, back); break;   // waiter, customer, admin: next batches
    }
    frame->Show(true);
    frame->Layout();
    frame->SendSizeEvent();     // make sure the contents are laid out once the window is visible
}

// ---------- login and sign-up ----------

void LoginFrame::OnLogin(wxCommandEvent&) {
    AppContext& ctx = wxGetApp().context();
    const std::string username = utf8(usernameBox_->GetValue());
    const std::string password = utf8(passwordBox_->GetValue());

    if (username.empty()) {
        ShowMessage("Please enter your username.", true);
        usernameBox_->SetFocus();
        return;
    }

    // lockout is decided by AuthManager alone, per account
    const int lockSeconds = ctx.auth.remainingLockoutSeconds(username);
    if (lockSeconds > 0) {
        ShowMessage(wxString::Format("That account is temporarily locked after too many wrong passwords. "
            "Try again in %d second(s).", lockSeconds), true);
        passwordBox_->Clear();
        return;
    }

    User user;
    const LoginResult result = ctx.auth.authenticate(username, password, user);
    if (result != LoginResult::OK) {
        wxString message = "Wrong username or password.";
        if (result == LoginResult::INACTIVE) message = "That account is inactive.";
        else if (result == LoginResult::LOCKED_OUT) message = "That account is temporarily locked.";

        const int nowLocked = ctx.auth.remainingLockoutSeconds(username);
        if (result == LoginResult::BAD_CREDENTIALS && nowLocked > 0) {
            message += wxString::Format(" Too many failed attempts: locked for %d second(s).", nowLocked);
        }
        ShowMessage(message, true);
        passwordBox_->Clear();
        passwordBox_->SetFocus();
        return;
    }

    ShowMessage("", false);
    usernameBox_->Clear();
    passwordBox_->Clear();
    openRoleWindow(this, Actor(user));
    Hide();
}

void LoginFrame::OnSignUp(wxCommandEvent&) {
    AppContext& ctx = wxGetApp().context();

    wxTextEntryDialog nameDialog(this, "Choose a username:", "Create a customer account");
    if (nameDialog.ShowModal() != wxID_OK) return;
    wxPasswordEntryDialog passwordDialog(this, "Choose a password:", "Create a customer account");
    if (passwordDialog.ShowModal() != wxID_OK) return;

    const std::string username = utf8(nameDialog.GetValue());
    const std::string password = utf8(passwordDialog.GetValue());

    switch (ctx.auth.registerCustomer(username, password)) {
    case RegisterResult::OK:
        if (ctx.saveUsers()) ShowMessage("Account created! You can now log in as " + ws(username) + ".", false);
        else ShowMessage("The account was created but could not be saved to disk.", true);
        usernameBox_->SetValue(ws(username));
        passwordBox_->Clear();
        passwordBox_->SetFocus();
        break;
    case RegisterResult::EMPTY_FIELDS:
        ShowMessage("Username and password cannot be empty.", true);
        break;
    case RegisterResult::INVALID_CHARS:
        ShowMessage("Username and password cannot contain '|' or line breaks.", true);
        break;
    case RegisterResult::DUPLICATE_USERNAME:
        ShowMessage("That username is already taken.", true);
        break;
    }
}

// ---------- start and stop ----------

wxIMPLEMENT_APP(RestaurantApp);

bool RestaurantApp::OnInit() {
    try {
        ctx_.reset(new AppContext("data/restaurant.db"));
    }
    catch (const std::exception& e) {
        wxMessageBox(ws(std::string("Could not start the application:\n") + e.what()),
            "RestaurantHub", wxOK | wxICON_ERROR);
        return false;
    }
    // TEMPORARY: show where the database file really is (delete these two lines afterwards)
    wxMessageBox(ws("Database file:\n" + std::filesystem::absolute("data/restaurant.db").string()),
        "Where is the database?", wxOK | wxICON_INFORMATION);
    (new LoginFrame())->Show(true);
    return true;
}

int RestaurantApp::OnExit() {
    ctx_.reset();           // closes the database
    return wxApp::OnExit();
}