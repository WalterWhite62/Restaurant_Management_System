#pragma once
#include "GuiCommon.h"

// The kitchen board: three columns, one card per order.
// Only the first card in "Waiting" can be started, because the kitchen is a queue (first in, first out).
class ChefFrame : public RoleFrame {
public:
    ChefFrame(const Actor& me, LogoutHandler onLogout)
        : RoleFrame(me, wxSize(1180, 700), onLogout), timer_(this) {
        wxBoxSizer* root = new wxBoxSizer(wxVERTICAL);

        wxBoxSizer* top = new wxBoxSizer(wxHORIZONTAL);
        summary_ = new wxStaticText(body(), wxID_ANY, "");
        Gui::style(summary_, 11, true, Gui::textColour());
        top->Add(summary_, 1, wxALIGN_CENTER_VERTICAL);
        wxButton* refresh = new wxButton(body(), wxID_ANY, "Refresh");
        top->Add(refresh, 0);
        root->Add(top, 0, wxEXPAND | wxALL, 16);

        wxBoxSizer* columns = new wxBoxSizer(wxHORIZONTAL);
        pending_ = MakeColumn(columns, Gui::warnColour());
        preparing_ = MakeColumn(columns, Gui::infoColour());
        ready_ = MakeColumn(columns, Gui::goodColour());
        root->Add(columns, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10);
        body()->SetSizer(root);

        refresh->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Rebuild(); });
        Bind(wxEVT_TIMER, &ChefFrame::OnTimer, this);
        timer_.Start(15000);                       // keeps the cooking times up to date
        Rebuild();
    }

private:
    struct Column {
        wxStaticText* title = nullptr;
        wxScrolledWindow* list = nullptr;
    };

    Column MakeColumn(wxSizer* into, const wxColour& colour) {
        Column col;
        wxPanel* holder = new wxPanel(body());
        holder->SetBackgroundColour(Gui::columnColour());
        wxBoxSizer* sizer = new wxBoxSizer(wxVERTICAL);

        wxPanel* header = new wxPanel(holder);
        header->SetBackgroundColour(colour);
        wxBoxSizer* headerSizer = new wxBoxSizer(wxHORIZONTAL);
        col.title = new wxStaticText(header, wxID_ANY, "");
        Gui::style(col.title, 12, true, *wxWHITE);
        headerSizer->Add(col.title, 1, wxALL, 10);
        header->SetSizer(headerSizer);
        sizer->Add(header, 0, wxEXPAND);

        col.list = new wxScrolledWindow(holder, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL);
        col.list->SetScrollRate(0, 12);
        col.list->SetBackgroundColour(Gui::columnColour());
        col.list->SetSizer(new wxBoxSizer(wxVERTICAL));
        sizer->Add(col.list, 1, wxEXPAND | wxALL, 8);

        holder->SetSizer(sizer);
        into->Add(holder, 1, wxEXPAND | wxALL, 6);
        return col;
    }

    // rebuild every card from the current orders
    void Rebuild() {
        AppContext& c = ctx();
        const std::vector<Order> waiting = c.orders.ordersByStatus(OrderStatus::PENDING);
        const std::vector<Order> cooking = c.orders.ordersByStatus(OrderStatus::PREPARING);
        const std::vector<Order> done = c.orders.ordersByStatus(OrderStatus::READY);

        Freeze();
        Fill(pending_, "Waiting", waiting, OrderStatus::PENDING);
        Fill(preparing_, "Preparing", cooking, OrderStatus::PREPARING);
        Fill(ready_, "Ready", done, OrderStatus::READY);
        summary_->SetLabel(wxString::Format(
            "%d waiting   |   %d being prepared   |   %d ready   |   the kitchen cooks up to %d at once",
            static_cast<int>(waiting.size()), static_cast<int>(cooking.size()),
            static_cast<int>(done.size()), c.orders.getKitchenStations()));
        body()->Layout();
        Thaw();
    }

    void Fill(Column& col, const wxString& name, const std::vector<Order>& list, OrderStatus status) {
        col.title->SetLabel(wxString::Format("%s  (%d)", name, static_cast<int>(list.size())));
        wxSizer* sizer = col.list->GetSizer();
        sizer->Clear(true);                         // removes the old cards

        if (list.empty()) {
            wxStaticText* none = new wxStaticText(col.list, wxID_ANY, "Nothing here");
            Gui::style(none, 10, false, Gui::mutedColour());
            sizer->Add(none, 0, wxALL, 12);
        }
        int position = 0;
        for (const Order& order : list) {
            position++;
            sizer->Add(MakeCard(col.list, order, status, position), 0, wxEXPAND | wxBOTTOM, 10);
        }
        col.list->FitInside();
        col.list->Layout();
    }

    wxPanel* MakeCard(wxWindow* parent, const Order& order, OrderStatus status, int position) {
        wxPanel* card = new wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_SIMPLE);
        card->SetBackgroundColour(*wxWHITE);
        wxBoxSizer* sizer = new wxBoxSizer(wxVERTICAL);

        wxBoxSizer* top = new wxBoxSizer(wxHORIZONTAL);
        wxStaticText* title = new wxStaticText(card, wxID_ANY, wxString::Format("Order #%d", order.getId()));
        Gui::style(title, 12, true, Gui::textColour());
        wxStaticText* table = new wxStaticText(card, wxID_ANY, wxString::Format("Table %d", order.getTableNumber()));
        Gui::style(table, 11, true, Gui::accentColour());
        top->Add(title, 1);
        top->Add(table, 0);
        sizer->Add(top, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 12);

        wxStaticText* who = new wxStaticText(card, wxID_ANY,
            order.getCustomer().empty() ? wxString("Taken by a waiter") : "Customer: " + ws(order.getCustomer()));
        Gui::style(who, 9, false, Gui::mutedColour());
        sizer->Add(who, 0, wxLEFT | wxRIGHT | wxBOTTOM, 12);

        for (const OrderItem& line : order.getItems()) {
            wxStaticText* item = new wxStaticText(card, wxID_ANY,
                wxString::Format("%d  x  %s", line.quantity, ws(line.name)));
            Gui::style(item, 10, false, Gui::textColour());
            sizer->Add(item, 0, wxLEFT | wxRIGHT, 12);
        }

        // what the kitchen needs to know, depending on the column
        wxString info;
        if (status == OrderStatus::PENDING) {
            const WaitEstimate e = ctx().orders.estimateFor(order.getId());
            info = (position == 1) ? wxString("Next in line") : wxString::Format("%d order(s) ahead", e.ordersAhead);
            info += wxString::Format("   |   about %d min", e.minutes);
        }
        else if (status == OrderStatus::PREPARING) {
            const long long started = order.getStartedAt();
            const int elapsed = started > 0 ? static_cast<int>((std::time(nullptr) - started) / 60) : 0;
            info = wxString::Format("Cooking for %d min   |   about %d min in total", elapsed, order.prepMinutes());
        }
        else {
            info = "Ready. Waiting for the cashier.";
        }
        wxStaticText* infoLabel = new wxStaticText(card, wxID_ANY, info);
        Gui::style(infoLabel, 9, true, Gui::mutedColour());
        sizer->Add(infoLabel, 0, wxALL, 12);

        if (status == OrderStatus::PENDING && position == 1) {
            wxButton* start = new wxButton(card, wxID_ANY, "Start cooking");
            start->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { StartNext(); });
            sizer->Add(start, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 12);
        }
        else if (status == OrderStatus::PENDING) {
            wxStaticText* wait = new wxStaticText(card, wxID_ANY, "Waits for the orders before it");
            Gui::style(wait, 9, false, Gui::mutedColour());
            sizer->Add(wait, 0, wxLEFT | wxRIGHT | wxBOTTOM, 12);
        }
        else if (status == OrderStatus::PREPARING) {
            const int id = order.getId();
            wxButton* done = new wxButton(card, wxID_ANY, "Mark ready");
            done->Bind(wxEVT_BUTTON, [this, id](wxCommandEvent&) { MarkReady(id); });
            sizer->Add(done, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 12);
        }

        card->SetSizer(sizer);
        return card;
    }

    void StartNext() {
        AppContext& c = ctx();
        const int id = c.orders.startNextInKitchen(me());
        if (id == -1) {
            say("No orders are waiting.", true);
        }
        else {
            persisted(c.saveOrders(), "the orders");
            say(wxString::Format("Started order #%d.", id));
        }
        CallAfter(&ChefFrame::Rebuild);             // rebuild after this click has finished
    }

    void MarkReady(int id) {
        AppContext& c = ctx();
        if (c.orders.markReady(me(), id)) {
            persisted(c.saveOrders(), "the orders");
            say(wxString::Format("Order #%d is ready.", id));
        }
        else {
            say("That order is not being prepared.", true);
        }
        CallAfter(&ChefFrame::Rebuild);
    }

    void OnTimer(wxTimerEvent&) { Rebuild(); }

    wxStaticText* summary_ = nullptr;
    Column pending_, preparing_, ready_;
    wxTimer timer_;
};