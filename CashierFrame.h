#pragma once
#include "GuiCommon.h"

// Billing (choose a ready order, set a tip, take the money) and the payment history.
class CashierFrame : public RoleFrame {
public:
    CashierFrame(const Actor& me, LogoutHandler onLogout)
        : RoleFrame(me, wxSize(1100, 720), onLogout) {
        wxBoxSizer* root = new wxBoxSizer(wxVERTICAL);
        wxNotebook* tabs = new wxNotebook(body(), wxID_ANY);
        tabs->AddPage(BuildBillingPage(tabs), "Billing", true);
        tabs->AddPage(BuildHistoryPage(tabs), "History and revenue");
        root->Add(tabs, 1, wxEXPAND | wxALL, 12);
        body()->SetSizer(root);
        RefreshAll();
    }

private:
    // ---------- building the two pages ----------

    wxPanel* BuildBillingPage(wxWindow* parent) {
        wxPanel* page = new wxPanel(parent);
        wxBoxSizer* row = new wxBoxSizer(wxHORIZONTAL);

        // left: the orders waiting to be paid
        wxBoxSizer* left = new wxBoxSizer(wxVERTICAL);
        wxStaticText* leftTitle = new wxStaticText(page, wxID_ANY, "Ready to be paid");
        Gui::style(leftTitle, 12, true, Gui::textColour());
        left->Add(leftTitle, 0, wxBOTTOM, 8);
        readyList_ = new wxListCtrl(page, wxID_ANY, wxDefaultPosition, wxDefaultSize,
            wxLC_REPORT | wxLC_SINGLE_SEL);
        readyList_->InsertColumn(0, "Order", wxLIST_FORMAT_LEFT, 64);
        readyList_->InsertColumn(1, "Table", wxLIST_FORMAT_LEFT, 56);
        readyList_->InsertColumn(2, "Customer", wxLIST_FORMAT_LEFT, 110);
        readyList_->InsertColumn(3, "Items", wxLIST_FORMAT_LEFT, 56);
        readyList_->InsertColumn(4, "Subtotal", wxLIST_FORMAT_RIGHT, 84);
        left->Add(readyList_, 1, wxEXPAND);
        wxButton* refresh = new wxButton(page, wxID_ANY, "Refresh list");
        left->Add(refresh, 0, wxTOP, 8);
        row->Add(left, 2, wxEXPAND | wxALL, 8);

        // right: the bill
        wxBoxSizer* right = new wxBoxSizer(wxVERTICAL);
        billTitle_ = new wxStaticText(page, wxID_ANY, "Choose an order on the left");
        Gui::style(billTitle_, 14, true, Gui::textColour());
        right->Add(billTitle_, 0, wxBOTTOM, 2);
        customerLabel_ = new wxStaticText(page, wxID_ANY, "");
        Gui::style(customerLabel_, 10, false, Gui::mutedColour());
        right->Add(customerLabel_, 0, wxBOTTOM, 8);

        lines_ = new wxListCtrl(page, wxID_ANY, wxDefaultPosition, wxSize(-1, 170), wxLC_REPORT | wxLC_SINGLE_SEL);
        lines_->InsertColumn(0, "Qty", wxLIST_FORMAT_LEFT, 50);
        lines_->InsertColumn(1, "Dish", wxLIST_FORMAT_LEFT, 220);
        lines_->InsertColumn(2, "Price", wxLIST_FORMAT_RIGHT, 80);
        lines_->InsertColumn(3, "Line total", wxLIST_FORMAT_RIGHT, 90);
        right->Add(lines_, 1, wxEXPAND | wxBOTTOM, 10);

        wxFlexGridSizer* totals = new wxFlexGridSizer(2, 6, 24);
        totals->AddGrowableCol(0, 1);
        AddTotalRow(page, totals, "Subtotal", subtotalValue_, false);
        AddTotalRow(page, totals, wxString::Format("Tax (%.0f%%)", DEFAULT_TAX_RATE * 100.0), taxValue_, false);
        AddTotalRow(page, totals, "Tip", tipValue_, false);
        AddTotalRow(page, totals, "Total due", dueValue_, true);
        right->Add(totals, 0, wxEXPAND | wxBOTTOM, 12);

        // tip
        wxBoxSizer* tipRow = new wxBoxSizer(wxHORIZONTAL);
        tipRow->Add(new wxStaticText(page, wxID_ANY, "Tip:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
        wxButton* noTip = new wxButton(page, wxID_ANY, "None", wxDefaultPosition, wxSize(56, -1));
        wxButton* tip5 = new wxButton(page, wxID_ANY, "5%", wxDefaultPosition, wxSize(48, -1));
        wxButton* tip10 = new wxButton(page, wxID_ANY, "10%", wxDefaultPosition, wxSize(48, -1));
        wxButton* tip15 = new wxButton(page, wxID_ANY, "15%", wxDefaultPosition, wxSize(48, -1));
        tipBox_ = new wxTextCtrl(page, wxID_ANY, "", wxDefaultPosition, wxSize(70, -1));
        wxButton* setTip = new wxButton(page, wxID_ANY, "Set amount", wxDefaultPosition, wxSize(86, -1));
        tipRow->Add(noTip, 0, wxRIGHT, 4);
        tipRow->Add(tip5, 0, wxRIGHT, 4);
        tipRow->Add(tip10, 0, wxRIGHT, 4);
        tipRow->Add(tip15, 0, wxRIGHT, 12);
        tipRow->Add(tipBox_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
        tipRow->Add(setTip, 0);
        right->Add(tipRow, 0, wxBOTTOM, 12);

        // payment
        wxBoxSizer* payRow = new wxBoxSizer(wxHORIZONTAL);
        payRow->Add(new wxStaticText(page, wxID_ANY, "Amount received:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
        paidBox_ = new wxTextCtrl(page, wxID_ANY, "", wxDefaultPosition, wxSize(110, -1));
        wxButton* exact = new wxButton(page, wxID_ANY, "Exact amount");
        payRow->Add(paidBox_, 0, wxRIGHT, 6);
        payRow->Add(exact, 0);
        right->Add(payRow, 0, wxBOTTOM, 12);

        wxButton* pay = new wxButton(page, wxID_ANY, "Take payment", wxDefaultPosition, wxSize(-1, 42));
        pay->SetBackgroundColour(Gui::goodColour());
        pay->SetForegroundColour(*wxWHITE);
        right->Add(pay, 0, wxEXPAND);

        row->Add(right, 3, wxEXPAND | wxALL, 8);
        page->SetSizer(row);

        readyList_->Bind(wxEVT_LIST_ITEM_SELECTED, &CashierFrame::OnSelect, this);
        refresh->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { RefreshAll(); });
        noTip->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { ApplyTipPercent(0.0); });
        tip5->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { ApplyTipPercent(0.05); });
        tip10->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { ApplyTipPercent(0.10); });
        tip15->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { ApplyTipPercent(0.15); });
        setTip->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnCustomTip(); });
        exact->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
            if (selectedId_ == 0) { say("Choose an order first.", true); return; }
            paidBox_->SetValue(money(bill_.amountDue()));
            });
        pay->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnPay(); });
        return page;
    }

    wxPanel* BuildHistoryPage(wxWindow* parent) {
        wxPanel* page = new wxPanel(parent);
        wxBoxSizer* col = new wxBoxSizer(wxVERTICAL);
        summaryLabel_ = new wxStaticText(page, wxID_ANY, "");
        Gui::style(summaryLabel_, 12, true, Gui::textColour());
        col->Add(summaryLabel_, 0, wxALL, 14);

        historyList_ = new wxListCtrl(page, wxID_ANY, wxDefaultPosition, wxDefaultSize,
            wxLC_REPORT | wxLC_SINGLE_SEL);
        historyList_->InsertColumn(0, "Order", wxLIST_FORMAT_LEFT, 80);
        historyList_->InsertColumn(1, "Table", wxLIST_FORMAT_LEFT, 60);
        historyList_->InsertColumn(2, "Customer", wxLIST_FORMAT_LEFT, 140);
        historyList_->InsertColumn(3, "Bill", wxLIST_FORMAT_RIGHT, 90);
        historyList_->InsertColumn(4, "Tip", wxLIST_FORMAT_RIGHT, 80);
        historyList_->InsertColumn(5, "Paid", wxLIST_FORMAT_RIGHT, 90);
        historyList_->InsertColumn(6, "Change", wxLIST_FORMAT_RIGHT, 90);
        col->Add(historyList_, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 14);
        page->SetSizer(col);
        return page;
    }

    void AddTotalRow(wxWindow* parent, wxFlexGridSizer* grid, const wxString& label,
        wxStaticText*& value, bool big) {
        wxStaticText* name = new wxStaticText(parent, wxID_ANY, label);
        value = new wxStaticText(parent, wxID_ANY, "-", wxDefaultPosition, wxSize(130, -1),
            wxALIGN_RIGHT | wxST_NO_AUTORESIZE);
        Gui::style(name, big ? 13 : 11, big, Gui::textColour());
        Gui::style(value, big ? 15 : 11, big, big ? Gui::accentColour() : Gui::textColour());
        grid->Add(name, 0, wxALIGN_CENTER_VERTICAL);
        grid->Add(value, 0, wxALIGN_RIGHT);
    }

    // ---------- showing the data ----------

    void RefreshAll() {
        RefreshReady();
        ShowBill();
        RefreshHistory();
    }

    void RefreshReady() {
        updating_ = true;                          // changing the selection from code must not start a bill
        readyList_->DeleteAllItems();
        readyIds_.clear();
        long keep = -1;
        for (const Order& o : ctx().orders.ordersByStatus(OrderStatus::READY)) {
            const long row = readyList_->InsertItem(readyList_->GetItemCount(), wxString::Format("#%d", o.getId()));
            readyList_->SetItem(row, 1, wxString::Format("%d", o.getTableNumber()));
            readyList_->SetItem(row, 2, o.getCustomer().empty() ? wxString("(waiter)") : ws(o.getCustomer()));
            readyList_->SetItem(row, 3, wxString::Format("%d", o.itemCount()));
            readyList_->SetItem(row, 4, money(o.subtotal()));
            readyIds_.push_back(o.getId());
            if (o.getId() == selectedId_) keep = row;
        }
        if (keep >= 0) readyList_->SetItemState(keep, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
        else selectedId_ = 0;
        updating_ = false;
    }

    void ClearBill() {
        order_ = Order();
        bill_ = Transaction();
        billTitle_->SetLabel("Choose an order on the left");
        customerLabel_->SetLabel("");
        lines_->DeleteAllItems();
        subtotalValue_->SetLabel("-");
        taxValue_->SetLabel("-");
        tipValue_->SetLabel("-");
        dueValue_->SetLabel("-");
        paidBox_->Clear();
        tipBox_->Clear();
    }

    void ShowBill() {
        if (selectedId_ == 0) { ClearBill(); return; }

        Order order;
        Transaction bill;
        const CheckoutResult r = ctx().checkout.quote(me(), selectedId_, order, bill);
        if (r != CheckoutResult::OK) {
            say(describe(r), true);
            selectedId_ = 0;
            ClearBill();
            return;
        }
        order_ = order;
        bill_ = bill;

        billTitle_->SetLabel(wxString::Format("Order #%d   -   Table %d", order.getId(), order.getTableNumber()));
        customerLabel_->SetLabel(order.getCustomer().empty() ? wxString("Order taken by a waiter")
            : "Customer: " + ws(order.getCustomer()));
        lines_->DeleteAllItems();
        for (const OrderItem& line : order.getItems()) {
            const long row = lines_->InsertItem(lines_->GetItemCount(), wxString::Format("%d", line.quantity));
            lines_->SetItem(row, 1, ws(line.name));
            lines_->SetItem(row, 2, money(line.price));
            lines_->SetItem(row, 3, money(line.price * line.quantity));
        }
        subtotalValue_->SetLabel(money(bill.subtotal));
        taxValue_->SetLabel(money(bill.tax));
        tipValue_->SetLabel(money(bill.tip));
        dueValue_->SetLabel(money(bill.amountDue()));
        say("");
    }

    void RefreshHistory() {
        AppContext& c = ctx();
        historyList_->DeleteAllItems();
        const std::vector<Transaction> all = c.payments.allTransactions();     // oldest first
        for (std::size_t i = all.size(); i-- > 0;) {                          // newest first on screen
            const Transaction& t = all[i];
            const long row = historyList_->InsertItem(historyList_->GetItemCount(), wxString::Format("#%d", t.orderId));
            historyList_->SetItem(row, 1, wxString::Format("%d", t.tableNumber));
            historyList_->SetItem(row, 2, t.customer.empty() ? wxString("(waiter)") : ws(t.customer));
            historyList_->SetItem(row, 3, money(t.total));
            historyList_->SetItem(row, 4, money(t.tip));
            historyList_->SetItem(row, 5, money(t.amountPaid));
            historyList_->SetItem(row, 6, money(t.change));
        }
        summaryLabel_->SetLabel(wxString::Format("Revenue %s   |   Tips %s (not counted in revenue)   |   %d payment(s)",
            money(c.payments.totalRevenue()), money(c.payments.totalTips()),
            c.payments.count()));
    }

    // ---------- actions ----------

    void OnSelect(wxListEvent& event) {
        if (updating_) return;
        const int index = event.GetIndex();
        if (index < 0 || index >= static_cast<int>(readyIds_.size())) return;
        selectedId_ = readyIds_[static_cast<std::size_t>(index)];
        ShowBill();
    }

    void ApplyTip(double tip) {
        if (selectedId_ == 0) { say("Choose an order first.", true); return; }
        const CheckoutResult r = ctx().checkout.setTip(me(), selectedId_, tip);
        if (r == CheckoutResult::BAD_TIP) {
            say(wxString::Format("The tip must be between 0 and %s.", money(roundToCents(order_.subtotal()))), true);
            return;
        }
        if (r != CheckoutResult::OK) { say(describe(r), true); RefreshAll(); return; }
        ShowBill();
    }

    void ApplyTipPercent(double fraction) {
        if (selectedId_ == 0) { say("Choose an order first.", true); return; }
        ApplyTip(roundToCents(roundToCents(order_.subtotal()) * fraction));
    }

    void OnCustomTip() {
        double tip = 0;
        if (!tipBox_->GetValue().Trim().ToCDouble(&tip) || !std::isfinite(tip) || tip < 0) {
            say("Enter the tip as a number, for example 50 or 12.50.", true);
            return;
        }
        ApplyTip(tip);
    }

    void OnPay() {
        if (selectedId_ == 0) { say("Choose an order first.", true); return; }
        double paid = 0;
        if (!paidBox_->GetValue().Trim().ToCDouble(&paid) || !std::isfinite(paid) || paid <= 0) {
            say("Enter the amount received, for example 2500 or 2500.00.", true);
            return;
        }

        Transaction receipt;
        const CheckoutResult r = ctx().checkout.settle(me(), selectedId_, paid, receipt);
        if (r == CheckoutResult::INSUFFICIENT) {
            say(wxString::Format("That is not enough to cover %s.", money(bill_.amountDue())), true);
            return;
        }
        if (r != CheckoutResult::OK) {
            say(describe(r), true);
            RefreshAll();
            return;
        }

        persisted(ctx().saveSettlement(), "the payment");          // money and order list saved together
        wxString message = wxString::Format("Payment accepted.\n\nChange to give back: %s", money(receipt.change));
        if (receipt.tip > 0) message += wxString::Format("\nThank you for the tip of %s!", money(receipt.tip));
        tell(message);
        selectedId_ = 0;
        RefreshAll();
        say(wxString::Format("Order #%d paid.", receipt.orderId));
    }

    // ---------- members ----------

    int selectedId_ = 0;
    bool updating_ = false;
    Order order_;
    Transaction bill_;
    std::vector<int> readyIds_;

    wxListCtrl* readyList_ = nullptr;
    wxListCtrl* lines_ = nullptr;
    wxListCtrl* historyList_ = nullptr;
    wxStaticText* billTitle_ = nullptr;
    wxStaticText* customerLabel_ = nullptr;
    wxStaticText* subtotalValue_ = nullptr;
    wxStaticText* taxValue_ = nullptr;
    wxStaticText* tipValue_ = nullptr;
    wxStaticText* dueValue_ = nullptr;
    wxStaticText* summaryLabel_ = nullptr;
    wxTextCtrl* tipBox_ = nullptr;
    wxTextCtrl* paidBox_ = nullptr;
};