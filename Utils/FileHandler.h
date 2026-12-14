#pragma once
#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <cmath>
#include <filesystem>
#include <system_error>
#include "../Managers/MenuManager.h"
#include "../Managers/AuthManager.h"
#include "../Managers/OrderManager.h"
#include "../Managers/WaitlistManager.h"
#include "../Managers/PaymentManager.h"
#include "../Managers/ReservationManager.h"
#include "../Managers/FeedbackManager.h"

namespace FileHandler {

    inline void ensureDataDir() {
        std::error_code ec;
        std::filesystem::create_directories("data", ec);   // does nothing if the folder already exists
    }

    // move the finished temp file over the real one in a single step, so a crash can never
    // leave the data file missing (std::filesystem::rename replaces an existing file on every platform)
    inline bool replaceFile(const std::string& tempName, const std::string& finalName) {
        std::error_code ec;
        std::filesystem::rename(tempName, finalName, ec);
        return !ec;
    }

    // the '|' character separates fields, so it must not appear inside one
    inline std::string clean(std::string text) {
        for (char& c : text) {
            if (c == '|' || c == '\n' || c == '\r') c = ' ';
        }
        return text;
    }

    // ---------- shared helpers ----------

    // split on '|' and keep empty fields (also an empty last one, as in "a|b|")
    inline std::vector<std::string> splitFields(const std::string& line) {
        std::vector<std::string> fields;
        std::size_t start = 0;
        while (true) {
            std::size_t bar = line.find('|', start);
            if (bar == std::string::npos) {
                fields.push_back(line.substr(start));
                break;
            }
            fields.push_back(line.substr(start, bar - start));
            start = bar + 1;
        }
        return fields;
    }

    inline bool statusFromString(const std::string& text, OrderStatus& status) {
        if (text == "Pending") { status = OrderStatus::PENDING;   return true; }
        if (text == "Preparing") { status = OrderStatus::PREPARING; return true; }
        if (text == "Ready") { status = OrderStatus::READY;     return true; }
        if (text == "Paid") { status = OrderStatus::PAID;      return true; }
        return false;
    }

    inline bool roleFromString(const std::string& text, Role& role) {
        if (text == "Admin") { role = Role::ADMIN;   return true; }
        if (text == "Waiter") { role = Role::WAITER;  return true; }
        if (text == "Chef") { role = Role::CHEF;    return true; }
        if (text == "Cashier") { role = Role::CASHIER; return true; }
        if (text == "Customer") { role = Role::CUSTOMER; return true; }
        return false;
    }

    // ---------- menu ----------

    // saved format:
    //   RESTAURANTHUB_MENU 1
    //   <next id>
    //   id|name|category|price      (one line per item)
    inline bool saveMenu(MenuManager& menu) {
        ensureDataDir();
        const std::string finalName = "data/menu.dat";
        const std::string tempName = "data/menu.dat.tmp";

        {
            std::ofstream out(tempName.c_str());
            if (!out) return false;
            out << "RESTAURANTHUB_MENU 1\n";
            out << menu.nextIdValue() << "\n";
            out << std::fixed << std::setprecision(2);
            for (const MenuItem& item : menu.allItems()) {
                out << item.id << '|' << clean(item.name) << '|'
                    << clean(item.category) << '|' << item.price << '\n';
            }
            if (!out) return false;
        }   // the file is closed here, so everything is written

        return replaceFile(tempName, finalName);
    }

    // returns false if there is no valid menu file (for example on the first run)
    inline bool loadMenu(MenuManager& menu, int& skippedLines) {
        skippedLines = 0;
        std::ifstream in("data/menu.dat");
        if (!in) return false;

        std::string header;
        std::getline(in, header);
        if (header != "RESTAURANTHUB_MENU 1") return false;

        std::string line;
        if (!std::getline(in, line)) return false;
        int nextId = 0;
        try { nextId = std::stoi(line); }
        catch (...) { return false; }

        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::stringstream fields(line);
            std::string idText, name, category, priceText;
            if (!std::getline(fields, idText, '|') ||
                !std::getline(fields, name, '|') ||
                !std::getline(fields, category, '|') ||
                !std::getline(fields, priceText)) {
                skippedLines++;
                continue;
            }
            try {
                int id = std::stoi(idText);
                double price = std::stod(priceText);
                if (id < 1 || !MenuManager::validPrice(price) || name.empty() || menu.getItem(id) != nullptr) {
                    skippedLines++;
                    continue;
                }
                menu.loadItem(MenuItem(id, name, category, price));
            }
            catch (...) {
                skippedLines++;   // a damaged line should not stop the rest from loading
            }
        }
        menu.reserveIds(nextId);
        return true;
    }

    // ---------- staff accounts ----------

    // saved format:
    //   RESTAURANTHUB_USERS 1
    //   username|password|Role      (one line per account)
    inline bool saveUsers(AuthManager& auth) {
        ensureDataDir();
        const std::string finalName = "data/users.dat";
        const std::string tempName = "data/users.dat.tmp";

        {
            std::ofstream out(tempName.c_str());
            if (!out) return false;
            out << "RESTAURANTHUB_USERS 1\n";
            for (const User& user : auth.allUsers()) {
                out << user.getUsername() << '|' << user.getPassword() << '|'
                    << roleToString(user.getRole()) << '\n';
            }
            if (!out) return false;
        }

        return replaceFile(tempName, finalName);
    }

    // returns false if there is no valid accounts file (for example on the first run)
    inline bool loadUsers(AuthManager& auth, int& skippedLines) {
        skippedLines = 0;
        std::ifstream in("data/users.dat");
        if (!in) return false;

        std::string header;
        std::getline(in, header);
        if (header != "RESTAURANTHUB_USERS 1") return false;

        std::string line;
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::stringstream fields(line);
            std::string username, password, roleText;
            Role role = Role::WAITER;
            if (!std::getline(fields, username, '|') ||
                !std::getline(fields, password, '|') ||
                !std::getline(fields, roleText) ||
                !roleFromString(roleText, role) ||
                !auth.addUser(username, password, role)) {
                skippedLines++;   // a damaged or duplicate line should not stop the rest
            }
        }
        return true;
    }

    // ---------- active orders ----------

    // saved format:
    //   RESTAURANTHUB_ORDERS 1
    //   <next order id>
    //   ORDER|id|table|Status|customer      (customer is empty for orders taken by a waiter;
    //                                         older files without that field still load)
    //   ITEM|menuItemId|name|price|quantity      (one line per item of the order above)
    inline bool saveOrders(OrderManager& orders) {
        ensureDataDir();
        const std::string finalName = "data/orders.dat";
        const std::string tempName = "data/orders.dat.tmp";

        {
            std::ofstream out(tempName.c_str());
            if (!out) return false;
            out << "RESTAURANTHUB_ORDERS 1\n";
            out << orders.nextOrderIdValue() << "\n";
            out << std::fixed << std::setprecision(2);
            for (const Order& order : orders.allActiveOrders()) {
                out << "ORDER|" << order.getId() << '|' << order.getTableNumber() << '|'
                    << statusToString(order.getStatus()) << '|' << clean(order.getCustomer()) << '\n';
                for (const OrderItem& line : order.getItems()) {
                    out << "ITEM|" << line.menuItemId << '|' << clean(line.name) << '|'
                        << line.price << '|' << line.quantity << '\n';
                }
            }
            if (!out) return false;
        }

        return replaceFile(tempName, finalName);
    }

    inline bool loadOrders(OrderManager& orders, int& skippedLines) {
        skippedLines = 0;
        std::ifstream in("data/orders.dat");
        if (!in) return false;

        std::string header;
        std::getline(in, header);
        if (header != "RESTAURANTHUB_ORDERS 1") return false;

        std::string line;
        if (!std::getline(in, line)) return false;
        int nextId = 0;
        try { nextId = std::stoi(line); }
        catch (...) { return false; }

        Order current;
        bool haveCurrent = false;

        // hand the order that was being read over to the manager
        auto finish = [&]() {
            if (haveCurrent && !orders.loadActiveOrder(current)) skippedLines++;
            haveCurrent = false;
            };

        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::vector<std::string> f = splitFields(line);
            try {
                if (f[0] == "ORDER" && (f.size() == 4 || f.size() == 5)) {
                    finish();
                    OrderStatus status = OrderStatus::PENDING;
                    if (!statusFromString(f[3], status)) { skippedLines++; continue; }
                    int orderId = std::stoi(f[1]);
                    int table = std::stoi(f[2]);
                    if (table < 1) { skippedLines++; continue; }
                    current = Order(orderId, table);
                    current.setStatus(status);
                    if (f.size() == 5) current.setCustomer(f[4]);
                    haveCurrent = true;
                }
                else if (f[0] == "ITEM" && f.size() == 5 && haveCurrent) {
                    int menuId = std::stoi(f[1]);
                    double price = std::stod(f[3]);
                    int qty = std::stoi(f[4]);
                    if (qty < 1 || qty > MAX_ITEM_QUANTITY || !std::isfinite(price) || price < 0) { skippedLines++; continue; }
                    current.addItem(MenuItem(menuId, f[2], "", price), qty);
                }
                else {
                    skippedLines++;
                }
            }
            catch (...) {
                skippedLines++;   // a damaged line should not stop the rest from loading
            }
        }
        finish();
        orders.reserveOrderIds(nextId);
        return true;
    }

    // ---------- waitlist ----------

    // saved format:
    //   RESTAURANTHUB_WAITLIST 1
    //   name|party size      (front of the line first)
    inline bool saveWaitlist(WaitlistManager& waitlist) {
        ensureDataDir();
        const std::string finalName = "data/waitlist.dat";
        const std::string tempName = "data/waitlist.dat.tmp";

        {
            std::ofstream out(tempName.c_str());
            if (!out) return false;
            out << "RESTAURANTHUB_WAITLIST 1\n";
            for (const Customer& c : waitlist.allCustomers()) {
                out << clean(c.name) << '|' << c.partySize << '\n';
            }
            if (!out) return false;
        }

        return replaceFile(tempName, finalName);
    }

    inline bool loadWaitlist(WaitlistManager& waitlist, int& skippedLines) {
        skippedLines = 0;
        std::ifstream in("data/waitlist.dat");
        if (!in) return false;

        std::string header;
        std::getline(in, header);
        if (header != "RESTAURANTHUB_WAITLIST 1") return false;

        std::string line;
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::vector<std::string> f = splitFields(line);
            try {
                if (f.size() != 2 || !waitlist.addCustomer(f[0], std::stoi(f[1]))) {
                    skippedLines++;
                }
            }
            catch (...) {
                skippedLines++;
            }
        }
        return true;
    }

    // ---------- payment history ----------

    // saved format:
    //   RESTAURANTHUB_TRANSACTIONS 1
    //   orderId|table|subtotal|tax|total|amount paid|change|tip      (oldest first;
    //                                                                 older files without the tip still load)
    inline bool saveTransactions(PaymentManager& payments) {
        ensureDataDir();
        const std::string finalName = "data/transactions.dat";
        const std::string tempName = "data/transactions.dat.tmp";

        {
            std::ofstream out(tempName.c_str());
            if (!out) return false;
            out << "RESTAURANTHUB_TRANSACTIONS 1\n";
            out << std::fixed << std::setprecision(2);
            for (const Transaction& t : payments.allTransactions()) {
                out << t.orderId << '|' << t.tableNumber << '|' << t.subtotal << '|'
                    << t.tax << '|' << t.total << '|' << t.amountPaid << '|' << t.change << '|' << t.tip << '\n';
            }
            if (!out) return false;
        }

        return replaceFile(tempName, finalName);
    }

    inline bool loadTransactions(PaymentManager& payments, int& skippedLines) {
        skippedLines = 0;
        std::ifstream in("data/transactions.dat");
        if (!in) return false;

        std::string header;
        std::getline(in, header);
        if (header != "RESTAURANTHUB_TRANSACTIONS 1") return false;

        std::string line;
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::vector<std::string> f = splitFields(line);
            try {
                if (f.size() != 7 && f.size() != 8) { skippedLines++; continue; }
                Transaction t;
                t.orderId = std::stoi(f[0]);
                t.tableNumber = std::stoi(f[1]);
                t.subtotal = std::stod(f[2]);
                t.tax = std::stod(f[3]);
                t.total = std::stod(f[4]);
                t.amountPaid = std::stod(f[5]);
                t.change = std::stod(f[6]);
                t.tip = (f.size() == 8) ? std::stod(f[7]) : 0.0;
                if (!std::isfinite(t.subtotal) || !std::isfinite(t.tax) || !std::isfinite(t.total) ||
                    !std::isfinite(t.amountPaid) || !std::isfinite(t.change) || !std::isfinite(t.tip) ||
                    t.total < 0 || t.tip < 0) {
                    skippedLines++;
                    continue;
                }
                payments.loadTransaction(t);
            }
            catch (...) {
                skippedLines++;
            }
        }
        return true;
    }

    // ---------- table bookings ----------

    // saved format:
    //   RESTAURANTHUB_RESERVATIONS 1
    //   <next booking id>
    //   id|customer|table|party size|YYYY-MM-DD|hour      (earliest first)
    inline bool saveReservations(ReservationManager& reservations) {
        ensureDataDir();
        const std::string finalName = "data/reservations.dat";
        const std::string tempName = "data/reservations.dat.tmp";

        {
            std::ofstream out(tempName.c_str());
            if (!out) return false;
            out << "RESTAURANTHUB_RESERVATIONS 1\n";
            out << reservations.nextIdValue() << "\n";
            for (const Reservation& r : reservations.allReservations()) {
                out << r.id << '|' << clean(r.customer) << '|' << r.table << '|' << r.partySize << '|'
                    << formatDate(r.date) << '|' << r.hour << '\n';
            }
            if (!out) return false;
        }
        return replaceFile(tempName, finalName);
    }

    inline bool loadReservations(ReservationManager& reservations, int& skippedLines) {
        skippedLines = 0;
        std::ifstream in("data/reservations.dat");
        if (!in) return false;

        std::string header;
        std::getline(in, header);
        if (header != "RESTAURANTHUB_RESERVATIONS 1") return false;

        std::string line;
        if (!std::getline(in, line)) return false;
        int nextId = 0;
        try { nextId = std::stoi(line); }
        catch (...) { return false; }

        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::vector<std::string> f = splitFields(line);
            try {
                int date = 0;
                if (f.size() != 6 || !parseDate(f[4], date) ||
                    !reservations.loadReservation(Reservation(std::stoi(f[0]), f[1], std::stoi(f[2]),
                        std::stoi(f[3]), date, std::stoi(f[5])))) {
                    skippedLines++;
                }
            }
            catch (...) {
                skippedLines++;
            }
        }
        reservations.reserveIds(nextId);
        return true;
    }

    // ---------- complaints ----------

    // saved format:
    //   RESTAURANTHUB_COMPLAINTS 1
    //   <next complaint id>
    //   id|customer|order id|Open or Resolved|text|reply      (oldest first)
    inline bool saveComplaints(FeedbackManager& feedback) {
        ensureDataDir();
        const std::string finalName = "data/complaints.dat";
        const std::string tempName = "data/complaints.dat.tmp";

        {
            std::ofstream out(tempName.c_str());
            if (!out) return false;
            out << "RESTAURANTHUB_COMPLAINTS 1\n";
            out << feedback.nextComplaintIdValue() << "\n";
            for (const Complaint& c : feedback.allComplaints()) {
                out << c.id << '|' << clean(c.customer) << '|' << c.orderId << '|'
                    << (c.resolved ? "Resolved" : "Open") << '|' << clean(c.text) << '|'
                    << clean(c.resolution) << '\n';
            }
            if (!out) return false;
        }
        return replaceFile(tempName, finalName);
    }

    inline bool loadComplaints(FeedbackManager& feedback, int& skippedLines) {
        skippedLines = 0;
        std::ifstream in("data/complaints.dat");
        if (!in) return false;

        std::string header;
        std::getline(in, header);
        if (header != "RESTAURANTHUB_COMPLAINTS 1") return false;

        std::string line;
        if (!std::getline(in, line)) return false;
        int nextId = 0;
        try { nextId = std::stoi(line); }
        catch (...) { return false; }

        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::vector<std::string> f = splitFields(line);
            try {
                if (f.size() != 6 || (f[3] != "Open" && f[3] != "Resolved")) { skippedLines++; continue; }
                Complaint c(std::stoi(f[0]), f[1], std::stoi(f[2]), f[4]);
                c.resolved = (f[3] == "Resolved");
                c.resolution = f[5];
                if (!feedback.loadComplaint(c)) skippedLines++;
            }
            catch (...) {
                skippedLines++;
            }
        }
        feedback.reserveIds(nextId, 0);
        return true;
    }

    // ---------- reviews ----------

    // saved format:
    //   RESTAURANTHUB_REVIEWS 1
    //   <next review id>
    //   id|customer|rating|comment      (oldest first)
    inline bool saveReviews(FeedbackManager& feedback) {
        ensureDataDir();
        const std::string finalName = "data/reviews.dat";
        const std::string tempName = "data/reviews.dat.tmp";

        {
            std::ofstream out(tempName.c_str());
            if (!out) return false;
            out << "RESTAURANTHUB_REVIEWS 1\n";
            out << feedback.nextReviewIdValue() << "\n";
            for (const Review& r : feedback.allReviews()) {
                out << r.id << '|' << clean(r.customer) << '|' << r.rating << '|' << clean(r.comment) << '\n';
            }
            if (!out) return false;
        }
        return replaceFile(tempName, finalName);
    }

    inline bool loadReviews(FeedbackManager& feedback, int& skippedLines) {
        skippedLines = 0;
        std::ifstream in("data/reviews.dat");
        if (!in) return false;

        std::string header;
        std::getline(in, header);
        if (header != "RESTAURANTHUB_REVIEWS 1") return false;

        std::string line;
        if (!std::getline(in, line)) return false;
        int nextId = 0;
        try { nextId = std::stoi(line); }
        catch (...) { return false; }

        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::vector<std::string> f = splitFields(line);
            try {
                if (f.size() != 4 ||
                    !feedback.loadReview(Review(std::stoi(f[0]), f[1], std::stoi(f[2]), f[3]))) {
                    skippedLines++;
                }
            }
            catch (...) {
                skippedLines++;
            }
        }
        feedback.reserveIds(0, nextId);
        return true;
    }
}
