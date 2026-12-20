#pragma once
#include <string>
#include <vector>
#include "../Managers/MenuManager.h"
#include "../Managers/OrderManager.h"
#include "../Managers/WaitlistManager.h"
#include "../Managers/PaymentManager.h"
#include "../Managers/AuthManager.h"
#include "../Managers/ReservationManager.h"
#include "../Managers/FeedbackManager.h"
#include "../Managers/CheckoutService.h"
#include "../Managers/TableService.h"
#include "FileHandler.h"
#include "Repository.h"
#include "SqliteRepository.h"
#include "Logging.h"
#include "BackupManager.h"

// Everything the application needs, created and loaded the same way Main.cpp does it,
// so the GUI runs on exactly the same managers, rules and database as the console program.
class AppContext {
private:
    // runs before the database is opened: data folder, log file, startup backup
    static std::string prepare(const std::string& databasePath) {
        FileHandler::ensureDataDir();
        Logger::configure("logs/restaurant.log");
        const BackupResult backup = BackupManager::createBackup("data", "backups");
        if (backup.success) Logger::info("Startup backup created at " + backup.path);
        else Logger::warning("Startup backup skipped: " + backup.message);
        return databasePath;
    }

    void say(const std::string& text) { startupMessages.push_back(text); }

public:
    MenuManager menu;
    OrderManager orders;
    WaitlistManager waitlist;
    PaymentManager payments;
    AuthManager auth;
    ReservationManager reservations;
    FeedbackManager feedback;
    CheckoutService checkout;
    TableService tables;
    std::vector<std::string> startupMessages;      // what happened while loading

private:
    SqliteRepository sqlite_;
    FileRepository legacy_;
    Repository* repo_;

public:
    explicit AppContext(const std::string& databasePath = "data/restaurant.db")
        : checkout(orders, payments), tables(orders, reservations),
        sqlite_(prepare(databasePath)), repo_(nullptr) {
        feedback.attachVisitRecords(orders, payments);   // complaints and reviews are checked against real visits
        repo_ = &sqlite_;
        Logger::info("Restaurant Hub (GUI) starting; SQLite repository selected.");

        // import the old flat-file installation once, only when the SQLite database is empty
        Repository* source = sqlite_.hasStoredData() ? static_cast<Repository*>(&sqlite_)
            : static_cast<Repository*>(&legacy_);

        // menu
        int skipped = 0;
        if (source->loadMenu(menu, skipped)) {
            say("Loaded " + std::to_string(menu.size()) + " menu item(s) from storage.");
            if (skipped > 0) say("(" + std::to_string(skipped) + " damaged line(s) were skipped.)");
        }
        else {
            menu.addItem("Biryani", "Main", 500);
            menu.addItem("Karahi", "Main", 300);
            menu.addItem("Naan", "Bread", 50);
            menu.addItem("Lassi", "Drink", 150);
            repo_->saveMenu(menu);
            say("No saved menu found, so starter items were added.");
        }

        // accounts
        int skippedUsers = 0;
        bool wasPlainText = false;
        if (!source->loadUsers(auth, skippedUsers, &wasPlainText) || auth.userCount() == 0) {
            auth.addStarterAccounts();
            repo_->saveUsers(auth);
            say("No saved accounts found, so starter accounts were created.");
        }
        else {
            say("Loaded " + std::to_string(auth.userCount()) + " account(s) from storage.");
            if (skippedUsers > 0) say("(" + std::to_string(skippedUsers) + " damaged line(s) were skipped.)");
            if (wasPlainText) {
                repo_->saveUsers(auth);          // store the upgraded salted password hashes
                say("Passwords in the accounts file were converted to salted hashes.");
            }
        }

        // orders, waitlist and payments
        int skippedOrders = 0, skippedWaitlist = 0, skippedPayments = 0;
        const bool hadOrders = source->loadOrders(orders, skippedOrders);
        const bool hadWaitlist = source->loadWaitlist(waitlist, skippedWaitlist);
        const bool hadPayments = source->loadTransactions(payments, skippedPayments);

        // bookings, complaints and reviews
        int skippedBookings = 0, skippedComplaints = 0, skippedReviews = 0;
        const bool hadBookings = source->loadReservations(reservations, skippedBookings);
        const bool hadComplaints = source->loadComplaints(feedback, skippedComplaints);
        const bool hadReviews = source->loadReviews(feedback, skippedReviews);
        if (hadBookings || hadComplaints || hadReviews) {
            say("Restored " + std::to_string(reservations.count()) + " booking(s), "
                + std::to_string(feedback.complaintCount()) + " complaint(s) and "
                + std::to_string(feedback.reviewCount()) + " review(s) from storage.");
        }

        // a crash between saving a payment and saving the order list could leave a paid order behind
        const int alreadyPaid = orders.dropOrdersWhere([&](int id) { return payments.hasPaid(id); });
        if (alreadyPaid > 0) {
            repo_->saveOrders(orders);
            say("Removed " + std::to_string(alreadyPaid) + " order(s) that were already paid.");
        }

        if (hadOrders || hadWaitlist || hadPayments) {
            say("Restored " + std::to_string(orders.activeCount()) + " active order(s), "
                + std::to_string(waitlist.size()) + " waiting customer(s) and "
                + std::to_string(payments.count()) + " payment(s) from storage.");
        }

        // commit imported legacy data and normalise all loaded state into SQLite
        repo_->saveMenu(menu);
        repo_->saveUsers(auth);
        repo_->saveOrders(orders);
        repo_->saveWaitlist(waitlist);
        repo_->saveReservations(reservations);
        repo_->saveComplaints(feedback);
        repo_->saveReviews(feedback);
        repo_->saveSettlement(payments, orders);
    }

    AppContext(const AppContext&) = delete;
    AppContext& operator=(const AppContext&) = delete;

    // one-line helpers: the screens call these after every change, like the persist...() functions in Main.cpp
    bool saveMenu() { return repo_->saveMenu(menu); }
    bool saveUsers() { return repo_->saveUsers(auth); }
    bool saveOrders() { return repo_->saveOrders(orders); }
    bool saveWaitlist() { return repo_->saveWaitlist(waitlist); }
    bool saveReservations() { return repo_->saveReservations(reservations); }
    bool saveComplaints() { return repo_->saveComplaints(feedback); }
    bool saveReviews() { return repo_->saveReviews(feedback); }
    bool saveSettlement() { return repo_->saveSettlement(payments, orders); }
};