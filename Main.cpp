#include <iostream>
#include <iomanip>
#include <string>
#include <vector>
#include <cstdlib>
#include <cmath>
#include <thread>
#include <chrono>
#include <ctime>
#include "Managers/MenuManager.h"
#include "Managers/OrderManager.h"
#include "Managers/WaitlistManager.h"
#include "Managers/PaymentManager.h"
#include "Managers/AuthManager.h"
#include "Managers/ReservationManager.h"
#include "Managers/FeedbackManager.h"
#include "Utils/FileHandler.h"
#include "Utils/Database.h"
using namespace std;

// ---------- input helpers (so bad input doesn't crash the program) ----------

string readLine(const string& prompt) {
    cout << prompt;
    string line;
    if (!getline(cin, line)) exit(0);       // input closed
    return line;
}

int readInt(const string& prompt) {
    while (true) {
        string line = readLine(prompt);
        try {
            size_t used = 0;
            int value = stoi(line, &used);
            if (used == line.size()) return value;
        }
        catch (...) {}
        cout << "Please enter a whole number.\n";
    }
}

double readDouble(const string& prompt) {
    while (true) {
        string line = readLine(prompt);
        try {
            size_t used = 0;
            double value = stod(line, &used);
            if (used == line.size() && isfinite(value)) return value;   // "nan" and "inf" are not numbers we accept
        }
        catch (...) {}
        cout << "Please enter a number.\n";
    }
}

bool readYesNo(const string& prompt) {
    while (true) {
        string answer = readLine(prompt);
        if (answer == "y" || answer == "Y" || answer == "yes" || answer == "Yes") return true;
        if (answer == "n" || answer == "N" || answer == "no" || answer == "No") return false;
        cout << "Please answer y or n.\n";
    }
}

// today's date as YYYYMMDD and the current hour (0-23)
void localNow(int& date, int& hour) {
    time_t now = time(nullptr);
    tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    date = (local.tm_year + 1900) * 10000 + (local.tm_mon + 1) * 100 + local.tm_mday;
    hour = local.tm_hour;
}

void printOrderDetails(const Order& order) {
    cout << order << "\n";
    for (const OrderItem& line : order.getItems()) {
        cout << "   " << line.quantity << " x " << line.name
            << " @ " << line.price << " = " << line.price * line.quantity << "\n";
    }
}

void printMenu(MenuManager& menu) {
    if (menu.size() == 0) {
        cout << "The menu is empty.\n";
        return;
    }
    cout << "Menu (cheapest first):\n";
    menu.printByPrice();
}

// ---------- saving after a change ----------

void persistOrders(OrderManager& orders) {
    if (!FileHandler::saveOrders(orders)) cout << "Warning: could not save orders to disk.\n";
}

void persistWaitlist(WaitlistManager& waitlist) {
    if (!FileHandler::saveWaitlist(waitlist)) cout << "Warning: could not save the waitlist to disk.\n";
}

void persistPayments(PaymentManager& payments) {
    if (!FileHandler::saveTransactions(payments)) cout << "Warning: could not save payments to disk.\n";
}

void persistReservations(ReservationManager& reservations) {
    if (!FileHandler::saveReservations(reservations)) cout << "Warning: could not save the bookings to disk.\n";
}

void persistComplaints(FeedbackManager& feedback) {
    if (!FileHandler::saveComplaints(feedback)) cout << "Warning: could not save the complaints to disk.\n";
}

void persistReviews(FeedbackManager& feedback) {
    if (!FileHandler::saveReviews(feedback)) cout << "Warning: could not save the reviews to disk.\n";
}

// ---------- customer ----------

// what the customer's Add dish / Remove dish should change: the order being built, or else
// the newest placed order that the kitchen has not started yet (-1 if there is none)
int newestPendingOrderId(const vector<Order>& mine) {
    int id = -1;
    for (const Order& o : mine) {
        if (o.getStatus() == OrderStatus::PENDING) id = o.getId();
    }
    return id;
}

void printEditProblem(EditResult result) {
    switch (result) {
    case EditResult::OK:             break;
    case EditResult::NOT_FOUND:      cout << "That order no longer exists.\n"; break;
    case EditResult::NOT_YOURS:      cout << "That is not your order.\n"; break;
    case EditResult::ALREADY_STARTED: cout << "The kitchen has already started that order, so it can no longer be changed.\n"; break;
    case EditResult::BAD_QUANTITY:   cout << "Quantity must be from 1 to 999 (per dish, in total).\n"; break;
    case EditResult::NOT_IN_ORDER:   cout << "That dish is not in the order.\n"; break;
    case EditResult::WOULD_EMPTY:    cout << "That would leave the order empty. Use Cancel order instead.\n"; break;
    }
}

// show the order the customer is still building (it has no number until it is sent)
void printCart(const Order& cart) {
    cout << "Your order for table " << cart.getTableNumber() << " (not sent yet): "
        << cart.itemCount() << " item(s), subtotal " << cart.subtotal() << "\n";
    for (const OrderItem& line : cart.getItems()) {
        cout << "   " << line.quantity << " x " << line.name << " @ " << line.price
            << " = " << line.price * line.quantity << "\n";
    }
}

// keep asking for dishes until the customer enters 0
void chooseDishes(MenuManager& menu, Order& cart) {
    if (menu.size() == 0) { cout << "The menu is empty.\n"; return; }
    printMenu(menu);
    while (true) {
        int id = readInt("Dish id (0 = done): ");
        if (id == 0) break;
        MenuItem* found = menu.getItem(id);
        if (found == nullptr) { cout << "No such dish.\n"; continue; }
        MenuItem item = *found;                          // copy it right away
        int qty = readInt("Quantity: ");
        if (cart.addItemLimited(item, qty)) cout << "Added " << qty << " x " << item.name << ".\n";
        else cout << "Quantity must be from 1 to 999 (per dish, in total).\n";
    }
}

void printWaitingTimes(const string& username, OrderManager& orders) {
    vector<Order> mine = orders.ordersOf(username);
    if (mine.empty()) { cout << "You have no active orders.\n"; return; }
    for (const Order& o : mine) {
        WaitEstimate e = orders.estimateFor(o.getId());
        cout << "Order #" << o.getId() << " (" << statusToString(o.getStatus()) << "): ";
        if (o.getStatus() == OrderStatus::READY) {
            cout << "ready to be served. You can pay your bill now.\n";
        }
        else if (o.getStatus() == OrderStatus::PREPARING) {
            cout << "being prepared, about " << e.minutes << " minute(s) to go.\n";
        }
        else {
            cout << e.ordersAhead << " order(s) ahead of you, about " << e.minutes << " minute(s).\n";
        }
    }
    cout << "(Rough estimates: the kitchen needs about " << BASE_PREP_MINUTES << " minutes per order plus "
        << MINUTES_PER_ITEM << " per dish.)\n";
}

void printBill(const Transaction& bill) {
    cout << "Subtotal: " << bill.subtotal << "\n"
        << "Tax (" << DEFAULT_TAX_RATE * 100 << "%): " << bill.tax << "\n";
    if (bill.tip > 0) cout << "Tip: " << bill.tip << "\n";
    cout << "Total due: " << bill.amountDue() << "\n";
}

// the two sub-menus of "Pay bill": the bill itself, and the tip
void payBillMenu(const string& username, int orderId, OrderManager& orders, PaymentManager& payments) {
    while (true) {
        cout << "\n--- PAY BILL (order #" << orderId << ") ---\n"
            << "1. Bill\n"
            << "2. Tip\n"
            << "0. Back\n";
        int choice = readInt("Choose: ");
        if (choice == 0) return;

        Order* order = orders.getOrder(orderId);
        if (order == nullptr || order->getCustomer() != username || order->getStatus() != OrderStatus::READY) {
            cout << "That order can no longer be paid here.\n";
            return;
        }

        if (choice == 1) {
            printOrderDetails(*order);
            Transaction bill = payments.billFor(*order);
            printBill(bill);
            double paid = readDouble("Amount you are paying (0 to go back): ");
            if (paid == 0) continue;
            Transaction receipt;
            if (payments.pay(*order, paid, receipt)) {
                cout << "Payment accepted. Change: " << receipt.change << "\n";
                if (receipt.tip > 0) cout << "Thank you for the tip of " << receipt.tip << "!\n";
                cout << "Thank you for dining with us.\n";
                Order finished;
                orders.removeOrder(orderId, finished);
                persistPayments(payments);               // record the money first,
                persistOrders(orders);                   // then update the order list
                return;
            }
            cout << "That is not enough to cover " << bill.amountDue() << ".\n";
        }
        else if (choice == 2) {
            double subtotal = roundToCents(order->subtotal());
            cout << "Add a tip on the subtotal of " << subtotal << " (the maximum is the subtotal itself):\n"
                << "1. 5%  (" << roundToCents(subtotal * 0.05) << ")\n"
                << "2. 10% (" << roundToCents(subtotal * 0.10) << ")\n"
                << "3. 15% (" << roundToCents(subtotal * 0.15) << ")\n"
                << "4. Another amount\n"
                << "5. No tip\n";
            int pick = readInt("Choose: ");
            double tip = 0;
            if (pick == 1) tip = roundToCents(subtotal * 0.05);
            else if (pick == 2) tip = roundToCents(subtotal * 0.10);
            else if (pick == 3) tip = roundToCents(subtotal * 0.15);
            else if (pick == 4) tip = readDouble("Tip amount: ");
            else if (pick == 5) tip = 0;
            else { cout << "Invalid choice.\n"; continue; }
            if (payments.setTip(*order, tip)) cout << "Tip set to " << tip << ". Choose Bill to see the new total.\n";
            else cout << "The tip must be between 0 and " << subtotal << ".\n";
        }
        else {
            cout << "Invalid choice.\n";
        }
    }
}

void customerMenu(const string& username, MenuManager& menu, OrderManager& orders, PaymentManager& payments,
    ReservationManager& reservations, FeedbackManager& feedback) {
    Order cart;               // the order being built, not sent to the kitchen yet
    bool hasCart = false;

    while (true) {
        cout << "\n--- CUSTOMER ---\n"
            << "1. Place order\n"
            << "2. Add dish\n"
            << "3. Remove dish\n"
            << "4. Book a table\n"
            << "5. Waiting time for my order\n"
            << "6. Complaint\n"
            << "7. Review\n"
            << "8. Pay bill\n"
            << "9. Cancel order\n"
            << "0. Back\n";
        int choice = readInt("Choose: ");

        if (choice == 0) {
            if (hasCart && !cart.isEmpty() &&
                !readYesNo("Your order has not been sent to the kitchen and will be lost. Go back anyway? (y/n): ")) {
                continue;
            }
            return;
        }

        if (choice == 1) {                                   // ----- place order -----
            if (!hasCart) {
                int table = readInt("Your table number (1-" + to_string(reservations.tableCount()) + "): ");
                if (table < 1 || table > reservations.tableCount()) {
                    cout << "There is no such table.\n";
                    continue;
                }
                cart = Order(0, table);
                hasCart = true;
                cout << "Order started for table " << table << ". Choose your dishes.\n";
            }
            if (cart.isEmpty()) chooseDishes(menu, cart);
            if (cart.isEmpty()) {
                cout << "Nothing ordered yet. Choose Place order again when you are ready.\n";
                continue;
            }
            printCart(cart);
            if (!readYesNo("Send this order to the kitchen? (y/n): ")) {
                cout << "Your order is kept. Use Add dish or Remove dish, then choose Place order to send it.\n";
                continue;
            }
            int id = orders.placeOrder(cart.getTableNumber(), username, cart);
            if (id == -1) {
                cout << "Sorry, the order could not be placed.\n";
                continue;
            }
            hasCart = false;
            cart = Order();
            persistOrders(orders);
            WaitEstimate e = orders.estimateFor(id);
            cout << "Order #" << id << " sent to the kitchen. Estimated wait: about " << e.minutes << " minute(s).\n";
        }
        else if (choice == 2) {                              // ----- add dish -----
            if (hasCart) {
                cout << "Adding to the order you are building.\n";
                chooseDishes(menu, cart);
                continue;
            }
            vector<Order> mine = orders.ordersOf(username);
            int target = newestPendingOrderId(mine);
            if (target == -1) {
                cout << (mine.empty() ? "You have no order yet. Choose Place order first.\n"
                    : "The kitchen has already started your order, so it can no longer be changed. Place a new order instead.\n");
                continue;
            }
            cout << "Adding to your order #" << target << " (the kitchen has not started it yet).\n";
            printMenu(menu);
            int id = readInt("Dish id: ");
            MenuItem* found = menu.getItem(id);
            if (found == nullptr) { cout << "No such dish.\n"; continue; }
            MenuItem item = *found;
            int qty = readInt("Quantity: ");
            EditResult r = orders.addDishToOrder(target, username, item, qty);
            if (r == EditResult::OK) { cout << "Added.\n"; persistOrders(orders); }
            else printEditProblem(r);
        }
        else if (choice == 3) {                              // ----- remove dish -----
            if (hasCart) {
                if (cart.isEmpty()) { cout << "Your order is empty.\n"; continue; }
                printCart(cart);
                int id = readInt("Dish id to remove: ");
                int qty = readInt("Quantity to remove: ");
                if (qty < 1) cout << "Quantity must be at least 1.\n";
                else cout << (cart.removeItem(id, qty) ? "Removed.\n" : "That dish is not in the order.\n");
                continue;
            }
            vector<Order> mine = orders.ordersOf(username);
            int target = newestPendingOrderId(mine);
            if (target == -1) {
                cout << (mine.empty() ? "You have no order yet. Choose Place order first.\n"
                    : "The kitchen has already started your order, so it can no longer be changed.\n");
                continue;
            }
            printOrderDetails(*orders.getOrder(target));
            int id = readInt("Dish id to remove: ");
            int qty = readInt("Quantity to remove: ");
            EditResult r = orders.removeDishFromOrder(target, username, id, qty);
            if (r == EditResult::OK) { cout << "Removed.\n"; persistOrders(orders); }
            else printEditProblem(r);
        }
        else if (choice == 4) {                              // ----- book a table -----
            int today = 0, nowHour = 0;
            localNow(today, nowHour);
            vector<Reservation> mine = reservations.forCustomer(username, today);
            if (!mine.empty()) {
                cout << "Your upcoming bookings:\n";
                for (const Reservation& r : mine) cout << "  " << r << "\n";
            }
            cout << "Booking hours: start times from " << ReservationManager::OPEN_HOUR << ":00 to "
                << ReservationManager::LAST_START_HOUR << ":00. A booking holds the table for "
                << ReservationManager::DINING_HOURS << " hours. Tables seat up to "
                << ReservationManager::largestTable() << ".\n";
            int party = readInt("Party size: ");
            string dateText = readLine("Date (YYYY-MM-DD): ");
            int date = 0;
            if (!parseDate(dateText, date)) { cout << "That is not a valid date. Use the form YYYY-MM-DD.\n"; continue; }
            int hour = readInt("Start hour (" + to_string(ReservationManager::OPEN_HOUR) + "-"
                + to_string(ReservationManager::LAST_START_HOUR) + "): ");
            Reservation made;
            switch (reservations.book(username, party, date, hour, today, nowHour, made)) {
            case BookResult::OK:
                cout << "Booked! " << made << ".\n";
                persistReservations(reservations);
                break;
            case BookResult::BAD_PARTY:
                cout << "Party size must be from 1 to " << ReservationManager::largestTable() << ".\n"; break;
            case BookResult::BAD_DATE:
                cout << "That is not a valid date.\n"; break;
            case BookResult::BAD_HOUR:
                cout << "Bookings start between " << ReservationManager::OPEN_HOUR << " and "
                    << ReservationManager::LAST_START_HOUR << ".\n"; break;
            case BookResult::PAST:
                cout << "That time has already passed.\n"; break;
            case BookResult::NO_TABLE:
                cout << "Sorry, no table for " << party << " is free then. Please try another time.\n"; break;
            }
        }
        else if (choice == 5) {                              // ----- waiting time -----
            printWaitingTimes(username, orders);
        }
        else if (choice == 6) {                              // ----- complaint -----
            int orderId = readInt("Order number it is about (0 if it is not about one order): ");
            if (orderId < 0) { cout << "That is not a valid order number.\n"; continue; }
            string text = readLine("Please describe the problem: ");
            int id = feedback.addComplaint(username, orderId, text);
            if (id == -1) {
                cout << "Please write what went wrong.\n";
            }
            else {
                cout << "Thank you. Complaint #" << id << " has been recorded; the manager will look at it.\n";
                persistComplaints(feedback);
            }
            vector<Complaint> mine = feedback.complaintsOf(username);
            cout << "Your complaints:\n";
            for (const Complaint& c : mine) cout << "  " << c << "\n";
        }
        else if (choice == 7) {                              // ----- review -----
            int rating = readInt("Rating from 1 (poor) to 5 (excellent): ");
            if (rating < 1 || rating > 5) { cout << "The rating must be from 1 to 5.\n"; continue; }
            string comment = readLine("Comment (optional): ");
            int id = feedback.addReview(username, rating, comment);
            if (id == -1) {
                cout << "Sorry, the review could not be saved.\n";
            }
            else {
                persistReviews(feedback);
                cout << "Thank you for your review! Average rating: " << feedback.averageRating()
                    << " from " << feedback.reviewCount() << " review(s).\n";
            }
        }
        else if (choice == 8) {                              // ----- pay bill -----
            vector<Order> mine = orders.ordersOf(username);
            vector<int> payable;
            for (const Order& o : mine) {
                if (o.getStatus() == OrderStatus::READY) payable.push_back(o.getId());
            }
            if (payable.empty()) {
                cout << (mine.empty() ? "You have no orders to pay.\n"
                    : "Your order is not ready yet. You can pay once it has been served.\n");
                continue;
            }
            int id = payable[0];
            if (payable.size() > 1) {
                cout << "Orders ready to pay:\n";
                for (int pid : payable) cout << "  #" << pid << "\n";
                id = readInt("Order id to pay: ");
                bool found = false;
                for (int pid : payable) if (pid == id) found = true;
                if (!found) { cout << "That is not one of your ready orders.\n"; continue; }
            }
            payBillMenu(username, id, orders, payments);
        }
        else if (choice == 9) {                              // ----- cancel order -----
            if (hasCart && !cart.isEmpty()) {
                if (readYesNo("Throw away the order you are building (not sent yet)? (y/n): ")) {
                    hasCart = false;
                    cart = Order();
                    cout << "Your unsent order was cancelled.\n";
                    continue;
                }
            }
            vector<Order> mine = orders.ordersOf(username);
            vector<int> cancellable;
            for (const Order& o : mine) {
                if (o.getStatus() == OrderStatus::PENDING) cancellable.push_back(o.getId());
            }
            if (cancellable.empty()) {
                cout << (mine.empty() ? "You have no order to cancel.\n"
                    : "The kitchen has already started your order, so it cannot be cancelled now.\n");
                continue;
            }
            cout << "Orders you can still cancel:\n";
            for (int cid : cancellable) printOrderDetails(*orders.getOrder(cid));
            int id = readInt("Order id to cancel (0 = keep them): ");
            if (id == 0) continue;
            if (!readYesNo("Cancel order #" + to_string(id) + "? (y/n): ")) continue;
            switch (orders.cancelOrder(id, username)) {
            case CancelResult::OK:
                cout << "Order #" << id << " was cancelled.\n";
                persistOrders(orders);
                break;
            case CancelResult::NOT_FOUND:      cout << "No such order.\n"; break;
            case CancelResult::NOT_YOURS:      cout << "That is not your order.\n"; break;
            case CancelResult::ALREADY_STARTED: cout << "The kitchen has already started that order, so it cannot be cancelled.\n"; break;
            }
        }
        else {
            cout << "Invalid choice.\n";
        }
    }
}

// ---------- staff screens for the customer features ----------

void adminComplaints(FeedbackManager& feedback) {
    vector<Complaint> all = feedback.allComplaints();
    if (all.empty()) { cout << "There are no complaints.\n"; return; }
    for (const Complaint& c : all) cout << c << "\n";
    cout << feedback.openComplaintCount() << " open complaint(s).\n";
    if (feedback.openComplaintCount() == 0) return;
    int id = readInt("Complaint id to resolve (0 = back): ");
    if (id == 0) return;
    string reply = readLine("Reply to the customer (optional): ");
    switch (feedback.resolveComplaint(id, reply)) {
    case ResolveResult::OK:
        cout << "Marked as resolved.\n";
        persistComplaints(feedback);
        break;
    case ResolveResult::NOT_FOUND:        cout << "No such complaint.\n"; break;
    case ResolveResult::ALREADY_RESOLVED: cout << "That complaint is already resolved.\n"; break;
    }
}

void adminReviews(FeedbackManager& feedback) {
    vector<Review> all = feedback.allReviews();
    if (all.empty()) { cout << "There are no reviews yet.\n"; return; }
    for (const Review& r : all) cout << r << "\n";
    cout << "Average rating: " << feedback.averageRating() << " from " << all.size() << " review(s).\n";
}

void showReservationsForDate(ReservationManager& reservations) {
    int today = 0, nowHour = 0;
    localNow(today, nowHour);
    string text = readLine("Date (YYYY-MM-DD, blank for today): ");
    int date = today;
    if (!text.empty() && !parseDate(text, date)) { cout << "That is not a valid date.\n"; return; }
    vector<Reservation> found = reservations.onDate(date);
    if (found.empty()) { cout << "No bookings on " << formatDate(date) << ".\n"; return; }
    cout << "Bookings on " << formatDate(date) << ":\n";
    for (const Reservation& r : found) cout << "  " << r << " (" << r.customer << ")\n";
}

// ---------- admin ----------

void adminMenu(MenuManager& menu, AuthManager& auth, FeedbackManager& feedback) {
    auto save = [&]() {
        if (!FileHandler::saveMenu(menu)) cout << "Warning: could not save the menu to disk.\n";
        };

    while (true) {
        cout << "\n--- ADMIN ---\n"
            << "1. Add menu item\n"
            << "2. Show menu\n"
            << "3. Filter by price range\n"
            << "4. Update a price\n"
            << "5. Remove an item\n"
            << "6. Add an account (staff or customer)\n"
            << "7. Complaints\n"
            << "8. Reviews\n"
            << "0. Log out\n";
        int choice = readInt("Choose: ");

        if (choice == 0) return;

        if (choice == 1) {
            string name = readLine("Name: ");
            string category = readLine("Category: ");
            double price = readDouble("Price: ");
            if (name.empty() || price <= 0) {
                cout << "A name and a positive price are required.\n";
            }
            else {
                int id = menu.addItem(name, category, price);
                if (id == -1) {
                    cout << "A name and a positive price are required.\n";
                }
                else {
                    cout << "Added with id " << id << ".\n";
                    save();
                }
            }
        }
        else if (choice == 2) {
            printMenu(menu);
        }
        else if (choice == 3) {
            double low = readDouble("Lowest price: ");
            double high = readDouble("Highest price: ");
            vector<MenuItem> found = menu.itemsInPriceRange(low, high);
            if (found.empty()) cout << "No items in that range.\n";
            for (const MenuItem& m : found) cout << m << "\n";
        }
        else if (choice == 4) {
            printMenu(menu);
            int id = readInt("Item id: ");
            double price = readDouble("New price: ");
            if (price <= 0) {
                cout << "Price must be positive.\n";
            }
            else if (menu.updatePrice(id, price)) {
                cout << "Price updated.\n";
                save();
            }
            else {
                cout << "No such item.\n";
            }
        }
        else if (choice == 5) {
            printMenu(menu);
            int id = readInt("Item id to remove: ");
            if (menu.removeItem(id)) {
                cout << "Removed.\n";
                save();
            }
            else {
                cout << "No such item.\n";
            }
        }
        else if (choice == 6) {
            string username = readLine("New username: ");
            string password = readLine("Password: ");
            cout << "Role: 1 = Admin, 2 = Waiter, 3 = Chef, 4 = Cashier, 5 = Customer\n";
            int r = readInt("Role: ");
            if (r < 1 || r > 5) {
                cout << "Invalid role.\n";
            }
            else {
                Role role = (r == 1) ? Role::ADMIN : (r == 2) ? Role::WAITER
                    : (r == 3) ? Role::CHEF : (r == 4) ? Role::CASHIER : Role::CUSTOMER;
                if (auth.addUser(username, password, role)) {
                    cout << "Account created.\n";
                    if (!FileHandler::saveUsers(auth)) cout << "Warning: could not save accounts to disk.\n";
                }
                else {
                    cout << "Could not create it (empty fields, a '|' or line-break character, or that username already exists).\n";
                }
            }
        }
        else if (choice == 7) {
            adminComplaints(feedback);
        }
        else if (choice == 8) {
            adminReviews(feedback);
        }
        else {
            cout << "Invalid choice.\n";
        }
    }
}

// ---------- waitlist (reached from the waiter menu) ----------

void waitlistMenu(WaitlistManager& waitlist) {
    while (true) {
        cout << "\n--- WAITLIST ---\n"
            << "1. Add a customer\n"
            << "2. View the waitlist\n"
            << "3. Seat the next customer\n"
            << "4. Skip the next customer (send to the back)\n"
            << "5. Remove a customer by position\n"
            << "0. Back\n";
        int choice = readInt("Choose: ");

        if (choice == 0) return;

        if (choice == 1) {
            string name = readLine("Customer name: ");
            int size = readInt("Party size: ");
            if (waitlist.addCustomer(name, size)) {
                cout << "Added to the waitlist.\n";
                persistWaitlist(waitlist);
            }
            else {
                cout << "A name and a party size of at least 1 are required.\n";
            }
        }
        else if (choice == 2) {
            if (waitlist.size() == 0) cout << "The waitlist is empty.\n";
            else waitlist.print();
        }
        else if (choice == 3) {
            Customer seated;
            if (waitlist.seatNext(seated)) {
                cout << "Seat: " << seated << "\n";
                persistWaitlist(waitlist);
            }
            else {
                cout << "The waitlist is empty.\n";
            }
        }
        else if (choice == 4) {
            if (waitlist.skipNext()) {
                cout << "Moved to the back.\n";
                persistWaitlist(waitlist);
            }
            else {
                cout << "Need at least 2 customers to skip.\n";
            }
        }
        else if (choice == 5) {
            if (waitlist.size() == 0) { cout << "The waitlist is empty.\n"; continue; }
            waitlist.print();
            int position = readInt("Position to remove: ");
            Customer removed;
            if (waitlist.removeAt(position, removed)) {
                cout << "Removed " << removed << ".\n";
                persistWaitlist(waitlist);
            }
            else {
                cout << "No customer at that position.\n";
            }
        }
        else {
            cout << "Invalid choice.\n";
        }
    }
}

// ---------- waiter ----------

void waiterMenu(MenuManager& menu, OrderManager& orders, WaitlistManager& waitlist,
    ReservationManager& reservations) {
    while (true) {
        cout << "\n--- WAITER ---\n"
            << "1. Start a new order\n"
            << "2. Add an item to the order\n"
            << "3. Remove an item from the order\n"
            << "4. Undo\n"
            << "5. Redo\n"
            << "6. View current order\n"
            << "7. Submit order to the kitchen\n"
            << "8. View active orders\n"
            << "9. Waitlist\n"
            << "10. Table bookings\n"
            << "0. Log out\n";
        int choice = readInt("Choose: ");

        if (choice == 0) return;

        if (choice == 1) {
            if (orders.hasDraftOrder() && !orders.currentDraft().isEmpty() &&
                !readYesNo("You have an unsubmitted order. Discard it and start a new one? (y/n): ")) {
                cout << "Keeping the current order.\n";
                continue;
            }
            int table = readInt("Table number: ");
            int id = orders.startOrder(table);
            if (id == -1) {
                cout << "The table number must be 1 or higher.\n";
                continue;
            }
            cout << "Started order #" << id << " for table " << table << ".\n";
        }
        else if (choice == 2) {
            if (!orders.hasDraftOrder()) { cout << "Start an order first.\n"; continue; }
            printMenu(menu);
            int id = readInt("Item id: ");
            MenuItem* found = menu.getItem(id);
            if (found == nullptr) { cout << "No such item.\n"; continue; }
            MenuItem item = *found;                      // copy it right away
            int qty = readInt("Quantity: ");
            cout << (orders.addToDraft(item, qty) ? "Added.\n" : "Quantity must be from 1 to 999 (per dish, in total).\n");
        }
        else if (choice == 3) {
            if (!orders.hasDraftOrder()) { cout << "Start an order first.\n"; continue; }
            printOrderDetails(orders.currentDraft());
            int id = readInt("Item id to remove: ");
            int qty = readInt("Quantity to remove: ");
            cout << (orders.removeFromDraft(id, qty) ? "Removed.\n" : "That item is not in the order.\n");
        }
        else if (choice == 4) {
            cout << (orders.undo() ? "Undone.\n" : "Nothing to undo.\n");
        }
        else if (choice == 5) {
            cout << (orders.redo() ? "Redone.\n" : "Nothing to redo.\n");
        }
        else if (choice == 6) {
            if (!orders.hasDraftOrder()) cout << "No order in progress.\n";
            else printOrderDetails(orders.currentDraft());
        }
        else if (choice == 7) {
            int id = orders.submitOrder();
            if (id == -1) {
                cout << "Nothing to submit (start an order and add items first).\n";
            }
            else {
                cout << "Order #" << id << " sent to the kitchen.\n";
                persistOrders(orders);
            }
        }
        else if (choice == 8) {
            if (orders.activeCount() == 0) cout << "No active orders.\n";
            else orders.printActive();
        }
        else if (choice == 9) {
            waitlistMenu(waitlist);
        }
        else if (choice == 10) {
            showReservationsForDate(reservations);
        }
        else {
            cout << "Invalid choice.\n";
        }
    }
}

// ---------- chef ----------

void chefMenu(OrderManager& orders) {
    while (true) {
        cout << "\n--- CHEF ---\n"
            << "1. Start the next order in the queue\n"
            << "2. Mark an order as ready\n"
            << "3. How many orders are waiting?\n"
            << "0. Log out\n";
        int choice = readInt("Choose: ");

        if (choice == 0) return;

        if (choice == 1) {
            int id = orders.startNextInKitchen();
            if (id == -1) {
                cout << "No orders waiting.\n";
            }
            else {
                cout << "Now preparing:\n";
                printOrderDetails(*orders.getOrder(id));
                persistOrders(orders);
            }
        }
        else if (choice == 2) {
            int id = readInt("Order id: ");
            if (orders.markReady(id)) {
                cout << "Marked as ready.\n";
                persistOrders(orders);
            }
            else {
                cout << "That order is not being prepared.\n";
            }
        }
        else if (choice == 3) {
            cout << orders.kitchenQueueSize() << " order(s) waiting.\n";
        }
        else {
            cout << "Invalid choice.\n";
        }
    }
}

// ---------- cashier ----------

void cashierMenu(OrderManager& orders, PaymentManager& payments) {
    while (true) {
        cout << "\n--- CASHIER ---\n"
            << "1. Take a payment\n"
            << "2. Transaction history (newest first)\n"
            << "3. Total revenue\n"
            << "0. Log out\n";
        int choice = readInt("Choose: ");

        if (choice == 0) return;

        if (choice == 1) {
            if (orders.activeCount() == 0) { cout << "No active orders.\n"; continue; }
            orders.printActive();
            int id = readInt("Order id to pay: ");
            Order* order = orders.getOrder(id);
            if (order == nullptr) { cout << "No such active order.\n"; continue; }
            if (payments.hasPaid(id)) { cout << "That order has already been paid.\n"; continue; }
            if (order->getStatus() != OrderStatus::READY) {
                cout << "That order is not ready yet (status: " << statusToString(order->getStatus()) << ").\n";
                continue;
            }

            printOrderDetails(*order);
            Transaction bill = payments.billFor(*order);
            printBill(bill);

            double paid = readDouble("Amount paid: ");
            Transaction receipt;
            if (payments.pay(*order, paid, receipt)) {
                cout << "Payment accepted. Change: " << receipt.change << "\n";
                Order finished;
                orders.removeOrder(id, finished);        // the order leaves the active list
                persistPayments(payments);               // record the money first,
                persistOrders(orders);                   // then update the order list
            }
            else {
                cout << "That is not enough to cover " << bill.amountDue() << ".\n";
            }
        }
        else if (choice == 2) {
            if (payments.count() == 0) cout << "No payments yet.\n";
            else payments.printHistory();
        }
        else if (choice == 3) {
            cout << "Total revenue: " << payments.totalRevenue()
                << " from " << payments.count() << " payment(s).\n";
            if (payments.totalTips() > 0) cout << "Tips received (not included in revenue): " << payments.totalTips() << "\n";
        }
        else {
            cout << "Invalid choice.\n";
        }
    }
}

// ---------- main ----------

int main() {
    cout << fixed << setprecision(2);

    MenuManager menu;
    OrderManager orders;
    WaitlistManager waitlist;
    PaymentManager payments;
    AuthManager auth;
    ReservationManager reservations;
    FeedbackManager feedback;

    // database: open it, make sure the tables exist, and list them
    try {
        FileHandler::ensureDataDir();
        Database db("data/restauranthub.db");
        initializeSchema(db);
        cout << "Database ready: SQLite " << sqlite3_libversion()
            << ", schema version " << db.userVersion() << ".\n";

        Statement tables(db.handle(),
            "SELECT name FROM sqlite_master WHERE type = 'table' ORDER BY name");
        cout << "Tables:";
        while (tables.step()) cout << " " << tables.columnText(0);
        cout << "\n";
    }
    catch (const exception& e) {
        cout << "Database error: " << e.what() << "\n";
    }



    // menu
    int skipped = 0;
    if (FileHandler::loadMenu(menu, skipped)) {
        cout << "Loaded " << menu.size() << " menu item(s) from disk.\n";
        if (skipped > 0) cout << "(" << skipped << " damaged line(s) were skipped.)\n";
    }
    else {
        // first run: start with a few items, and save them
        menu.addItem("Biryani", "Main", 500);
        menu.addItem("Karahi", "Main", 300);
        menu.addItem("Naan", "Bread", 50);
        menu.addItem("Lassi", "Drink", 150);
        FileHandler::saveMenu(menu);
        cout << "No saved menu found, so starter items were added.\n";
    }

    // staff accounts
    int skippedUsers = 0;
    if (!FileHandler::loadUsers(auth, skippedUsers) || auth.userCount() == 0) {
        auth.addStarterAccounts();                 // first run: create the four starter accounts
        FileHandler::saveUsers(auth);
        cout << "No saved accounts found, so starter accounts were created.\n";
    }
    else {
        cout << "Loaded " << auth.userCount() << " account(s) from disk.\n";
        if (skippedUsers > 0) cout << "(" << skippedUsers << " damaged line(s) were skipped.)\n";
    }

    // the service itself: orders, waitlist and payments (nothing to report on a first run)
    int skippedOrders = 0, skippedWaitlist = 0, skippedPayments = 0;
    bool hadOrders = FileHandler::loadOrders(orders, skippedOrders);
    bool hadWaitlist = FileHandler::loadWaitlist(waitlist, skippedWaitlist);
    bool hadPayments = FileHandler::loadTransactions(payments, skippedPayments);
    // table bookings, complaints and reviews
    int skippedBookings = 0, skippedComplaints = 0, skippedReviews = 0;
    bool hadBookings = FileHandler::loadReservations(reservations, skippedBookings);
    bool hadComplaints = FileHandler::loadComplaints(feedback, skippedComplaints);
    bool hadReviews = FileHandler::loadReviews(feedback, skippedReviews);
    if (hadBookings || hadComplaints || hadReviews) {
        cout << "Restored " << reservations.count() << " booking(s), " << feedback.complaintCount()
            << " complaint(s) and " << feedback.reviewCount() << " review(s) from disk.\n";
        int damaged = skippedBookings + skippedComplaints + skippedReviews;
        if (damaged > 0) cout << "(" << damaged << " damaged line(s) were skipped.)\n";
    }

    // a crash between saving a payment and saving the order list could leave a paid order behind
    int alreadyPaid = orders.dropOrdersWhere([&](int id) { return payments.hasPaid(id); });
    if (alreadyPaid > 0) {
        cout << "Removed " << alreadyPaid << " order(s) that were already paid.\n";
        persistOrders(orders);
    }

    if (hadOrders || hadWaitlist || hadPayments) {
        cout << "Restored " << orders.activeCount() << " active order(s), "
            << waitlist.size() << " waiting customer(s) and "
            << payments.count() << " payment(s) from disk.\n";
        int damaged = skippedOrders + skippedWaitlist + skippedPayments;
        if (damaged > 0) cout << "(" << damaged << " damaged line(s) were skipped.)\n";
    }

    cout << "\n=== RESTAURANT HUB ===\n";
    int failedAttempts = 0;

    while (true) {
        cout << "\n--- LOGIN ---\n";
        string username = readLine("Username (leave blank to exit): ");
        if (username.empty()) break;
        string password = readLine("Password: ");

        User user;
        if (!auth.login(username, password, user)) {
            failedAttempts++;
            cout << "Wrong username or password.\n";
            if (failedAttempts >= 3) {
                cout << "Too many failed attempts. Please wait 5 seconds...\n";
                this_thread::sleep_for(chrono::seconds(5));
                failedAttempts = 0;
            }
            continue;
        }

        failedAttempts = 0;
        cout << "\nWelcome, " << user.getUsername() << " (" << roleToString(user.getRole()) << ").\n";

        switch (user.getRole()) {
        case Role::ADMIN:    adminMenu(menu, auth, feedback); break;
        case Role::WAITER:   waiterMenu(menu, orders, waitlist, reservations); break;
        case Role::CHEF:     chefMenu(orders); break;
        case Role::CASHIER:  cashierMenu(orders, payments); break;
        case Role::CUSTOMER: customerMenu(user.getUsername(), menu, orders, payments, reservations, feedback); break;
        }
        cout << "\nLogged out.\n";
    }

    cout << "Goodbye!\n";
    return 0;
}
