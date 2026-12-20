// Regression tests for the bugs fixed in this version.
// No framework needed. Build and run from the project folder (see README "Tests"):
//   g++ -std=c++17 -I. Tests/regression_tests.cpp -o regression_tests && ./regression_tests
// The tests work inside a temporary folder, so your real data/ folder is never touched.
#include <iostream>
#include <filesystem>
#include <fstream>
#include <limits>
#include <type_traits>
#include "../Managers/MenuManager.h"
#include "../Managers/AuthManager.h"
#include "../Managers/OrderManager.h"
#include "../Managers/PaymentManager.h"
#include "../Managers/WaitlistManager.h"
#include "../Managers/ReservationManager.h"
#include "../Managers/FeedbackManager.h"
#include "../Utils/FileHandler.h"

namespace fs = std::filesystem;
static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; std::cout << "  FAIL line " << __LINE__ << ": " #cond "\n"; } } while (0)

// 1. copying a node-based structure would free its nodes twice, so it must not compile
static_assert(!std::is_copy_constructible<Stack<int>>::value, "Stack must not be copyable");
static_assert(!std::is_copy_constructible<Queue<int>>::value, "Queue must not be copyable");
static_assert(!std::is_copy_constructible<DoublyLinkedList<int>>::value, "DoublyLinkedList must not be copyable");
static_assert(!std::is_copy_constructible<CircularLinkedList<int>>::value, "CircularLinkedList must not be copyable");
static_assert(!std::is_copy_assignable<Stack<int>>::value, "Stack must not be assignable");

static void writeFile(const std::string& path, const std::string& text) {
    std::ofstream out(path);
    out << text;
}

static void testAccountsWithSpecialCharacters() {
    std::cout << "accounts: '|' and line breaks are rejected, so no account is lost on restart\n";
    AuthManager a;
    a.addStarterAccounts();
    CHECK(!a.addUser("bob", "pa|ss", Role::CHEF));
    CHECK(!a.addUser("bo|b", "pass", Role::CHEF));
    CHECK(!a.addUser("bob", "pa\nss", Role::CHEF));
    CHECK(a.addUser("bob", "pa ss!", Role::CHEF));
    CHECK(FileHandler::saveUsers(a));
    AuthManager b;
    int skipped = 0;
    CHECK(FileHandler::loadUsers(b, skipped));
    CHECK(skipped == 0);
    CHECK(b.userCount() == 6);   // 5 starter accounts (including the customer) + bob
    User u;
    CHECK(b.login("bob", "pa ss!", u));
}

static void testPriceValidation() {
    std::cout << "menu: NaN, infinity, zero and negative prices are rejected\n";
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    MenuManager m;
    CHECK(m.addItem("A", "x", nan) == -1);
    CHECK(m.addItem("A", "x", inf) == -1);
    CHECK(m.addItem("A", "x", 0) == -1);
    CHECK(m.addItem("A", "x", -5) == -1);
    CHECK(m.addItem("", "x", 10) == -1);
    int id = m.addItem("Soup", "Starter", 120);
    CHECK(id == 1);                       // rejected items did not use up ids
    CHECK(!m.updatePrice(id, nan));
    CHECK(!m.updatePrice(id, inf));
    CHECK(!m.updatePrice(id, -1));
    CHECK(m.getItem(id)->price == 120);
    CHECK(m.updatePrice(id, 130));
    CHECK(m.size() == 1);

    // a damaged menu file with nan / inf prices must not load them
    writeFile("data/menu.dat", "RESTAURANTHUB_MENU 1\n5\n1|Good|Main|100.00\n2|Bad|Main|nan\n3|Worse|Main|inf\n4|Neg|Main|-3\n");
    MenuManager loaded;
    int skipped = 0;
    CHECK(FileHandler::loadMenu(loaded, skipped));
    CHECK(loaded.size() == 1);
    CHECK(skipped == 3);
}

static void testMoneyRounding() {
    std::cout << "money: totals are rounded to cents and exact payment is accepted\n";
    Order order(101, 4);
    order.addItem(MenuItem(1, "Tea", "Drink", 0.10), 1);
    order.addItem(MenuItem(2, "Cake", "Dessert", 0.20), 1);   // 0.1 + 0.2 is 0.30000000000000004 in binary
    order.setStatus(OrderStatus::READY);
    PaymentManager p;
    Transaction bill = p.billFor(order);
    CHECK(bill.subtotal == 0.30);
    CHECK(bill.tax == 0.03);
    CHECK(bill.total == 0.33);

    Transaction receipt;
    CHECK(!p.pay(order, 0.32, receipt));    // one cent short
    CHECK(p.pay(order, 0.33, receipt));     // exact amount works
    CHECK(receipt.change == 0.0);

    Order odd(102, 1);
    odd.addItem(MenuItem(1, "Thing", "x", 33.33), 1);       // 33.33 + 10% = 36.663 -> 36.66
    odd.setStatus(OrderStatus::READY);
    Transaction b2 = p.billFor(odd);
    CHECK(b2.tax == 3.33);
    CHECK(b2.total == 36.66);
    CHECK(!Transaction(1, 1, 10.0, std::numeric_limits<double>::infinity()).isPaidInFull());
    CHECK(!Transaction(1, 1, 10.0, std::numeric_limits<double>::quiet_NaN()).isPaidInFull());
}

static void testNoDoublePayment() {
    std::cout << "payments: an order cannot be paid twice, even after a crash between the two saves\n";
    OrderManager orders;
    PaymentManager payments;
    int id = orders.startOrder(3);
    orders.addToDraft(MenuItem(1, "Tea", "Drink", 100), 1);
    orders.submitOrder();
    orders.startNextInKitchen();
    orders.markReady(id);

    Transaction receipt;
    CHECK(payments.pay(*orders.getOrder(id), 110, receipt));
    CHECK(payments.hasPaid(id));
    CHECK(!payments.pay(*orders.getOrder(id), 110, receipt));   // second attempt refused
    CHECK(payments.count() == 1);

    // simulate the crash: the payment was saved, the order list was not
    CHECK(FileHandler::saveOrders(orders));            // order still in the list
    CHECK(FileHandler::saveTransactions(payments));
    OrderManager orders2;
    PaymentManager payments2;
    int skipped = 0;
    CHECK(FileHandler::loadOrders(orders2, skipped));
    CHECK(FileHandler::loadTransactions(payments2, skipped));
    CHECK(orders2.activeCount() == 1);
    CHECK(payments2.hasPaid(id));
    int dropped = orders2.dropOrdersWhere([&](int oid) { return payments2.hasPaid(oid); });
    CHECK(dropped == 1);
    CHECK(orders2.activeCount() == 0);
    CHECK(payments2.totalRevenue() == 110.0);
}

static void testOrderLimits() {
    std::cout << "orders: table and quantity limits, active-order loading rules\n";
    OrderManager o;
    MenuItem tea(1, "Tea", "Drink", 10);
    CHECK(o.startOrder(0) == -1);
    CHECK(o.startOrder(-2) == -1);
    CHECK(!o.hasDraftOrder());
    CHECK(o.startOrder(5) == 101);
    CHECK(o.startOrder(0) == -1);                // a bad table number keeps the current draft
    CHECK(o.hasDraftOrder());
    CHECK(!o.addToDraft(tea, 0));
    CHECK(!o.addToDraft(tea, 1000));
    CHECK(!o.addToDraft(tea, 2147483647));
    CHECK(o.addToDraft(tea, 999));
    CHECK(!o.addToDraft(tea, 1));                // 1000 in total
    CHECK(o.currentDraft().itemCount() == 999);
    CHECK(o.undo());
    CHECK(o.currentDraft().isEmpty());
    CHECK(o.redo());
    CHECK(o.currentDraft().itemCount() == 999);

    // loading rules
    OrderManager l;
    Order paid(7, 1); paid.addItem(tea, 1); paid.setStatus(OrderStatus::PAID);
    Order noTable(8, 0); noTable.addItem(tea, 1);
    Order good(9, 2); good.addItem(tea, 1);
    CHECK(!l.loadActiveOrder(paid));
    CHECK(!l.loadActiveOrder(noTable));
    CHECK(l.loadActiveOrder(good));
    CHECK(!l.loadActiveOrder(good));             // duplicate id
    CHECK(l.activeCount() == 1);
}

static void testManyOrders() {
    std::cout << "orders: a few thousand active orders are looked up in one pass per call\n";
    OrderManager o;
    MenuItem tea(1, "Tea", "Drink", 10);
    for (int i = 0; i < 4000; i++) {
        o.startOrder(1 + i % 20);
        o.addToDraft(tea, 1);
        o.submitOrder();
    }
    CHECK(o.activeCount() == 4000);
    CHECK(o.allActiveOrders().size() == 4000);
    CHECK(o.getOrder(101) != nullptr);
    CHECK(o.getOrder(4100) != nullptr);
    CHECK(o.getOrder(4101) == nullptr);
    Order out;
    CHECK(o.removeOrder(2000, out));
    CHECK(out.getId() == 2000);
    CHECK(o.activeCount() == 3999);
}

static void testSafeSave() {
    std::cout << "files: saving replaces the old file in one step and leaves no temp file\n";
    MenuManager m;
    m.addItem("A", "x", 10);
    CHECK(FileHandler::saveMenu(m));
    m.addItem("B", "x", 20);
    CHECK(FileHandler::saveMenu(m));
    CHECK(!fs::exists("data/menu.dat.tmp"));
    MenuManager again;
    int skipped = 0;
    CHECK(FileHandler::loadMenu(again, skipped));
    CHECK(again.size() == 2 && skipped == 0);

    // damaged order files
    writeFile("data/orders.dat",
        "RESTAURANTHUB_ORDERS 1\n200\n"
        "ORDER|101|0|Pending\nITEM|1|Tea|10.00|1\n"          // table 0: skipped with its item
        "ORDER|102|2|Paid\nITEM|1|Tea|10.00|1\n"             // paid orders do not belong here
        "ORDER|103|3|Pending\nITEM|1|Tea|nan|1\nITEM|2|Cake|5.00|1000\nITEM|3|Pie|8.00|2\n");
    OrderManager o;
    CHECK(FileHandler::loadOrders(o, skipped));
    CHECK(o.activeCount() == 1);
    CHECK(o.getOrder(103) != nullptr);
    CHECK(o.getOrder(103)->itemCount() == 2);                // only the Pie line survived
}


// ============================ customer features ============================

static void testCustomerOrders() {
    std::cout << "customer: place, own, cancel, add dish, remove dish\n";
    OrderManager o;
    MenuItem tea(1, "Tea", "Drink", 100), cake(2, "Cake", "Dessert", 50);
    Order cart(0, 3);
    CHECK(cart.addItemLimited(tea, 2));
    CHECK(!cart.addItemLimited(tea, 998));          // would make 1000
    CHECK(!cart.addItemLimited(cake, 0));

    CHECK(o.placeOrder(0, "alice", cart) == -1);    // bad table
    CHECK(o.placeOrder(3, "", cart) == -1);         // no customer
    CHECK(o.placeOrder(3, "alice", Order(0, 3)) == -1);   // empty order
    CHECK(o.activeCount() == 0);

    CHECK(o.placeOrder(3, "alice", cart) == 101);
    CHECK(o.placeOrder(4, "bob", cart) == 102);
    CHECK(o.placeOrder(3, "alice", cart) == 103);
    CHECK(o.ordersOf("alice").size() == 2);
    CHECK(o.ordersOf("bob").size() == 1);
    CHECK(o.ordersOf("nobody").empty());
    CHECK(o.getOrder(101)->getCustomer() == "alice");
    CHECK(o.kitchenQueueSize() == 3);

    // changing a placed order that the kitchen has not started
    CHECK(o.addDishToOrder(103, "alice", cake, 1) == EditResult::OK);
    CHECK(o.getOrder(103)->itemCount() == 3);
    CHECK(o.addDishToOrder(103, "bob", cake, 1) == EditResult::NOT_YOURS);
    CHECK(o.addDishToOrder(999, "alice", cake, 1) == EditResult::NOT_FOUND);
    CHECK(o.addDishToOrder(103, "alice", cake, 0) == EditResult::BAD_QUANTITY);
    CHECK(o.addDishToOrder(103, "alice", cake, 1000) == EditResult::BAD_QUANTITY);
    CHECK(o.removeDishFromOrder(103, "alice", 2, 0) == EditResult::BAD_QUANTITY);
    CHECK(o.removeDishFromOrder(103, "alice", 2, 1) == EditResult::OK);
    CHECK(o.removeDishFromOrder(103, "alice", 2, 1) == EditResult::NOT_IN_ORDER);
    CHECK(o.removeDishFromOrder(103, "alice", 1, 5) == EditResult::WOULD_EMPTY);   // the last dish: cancel instead
    CHECK(o.removeDishFromOrder(103, "alice", 1, 1) == EditResult::OK);
    CHECK(o.getOrder(103)->itemCount() == 1);

    // cancelling
    CHECK(o.cancelOrder(102, "alice") == CancelResult::NOT_YOURS);
    CHECK(o.cancelOrder(999, "alice") == CancelResult::NOT_FOUND);
    CHECK(o.cancelOrder(102, "") == CancelResult::NOT_YOURS);
    CHECK(o.cancelOrder(102, "bob") == CancelResult::OK);
    CHECK(o.activeCount() == 2);
    CHECK(o.kitchenQueueSize() == 2);               // the cancelled order is not counted as waiting

    // the kitchen skips the cancelled order
    CHECK(o.startNextInKitchen() == 101);
    CHECK(o.startNextInKitchen() == 103);
    CHECK(o.startNextInKitchen() == -1);
    CHECK(o.kitchenQueueSize() == 0);

    // too late once the chef has started
    CHECK(o.cancelOrder(101, "alice") == CancelResult::ALREADY_STARTED);
    CHECK(o.addDishToOrder(101, "alice", cake, 1) == EditResult::ALREADY_STARTED);
    CHECK(o.removeDishFromOrder(101, "alice", 1, 1) == EditResult::ALREADY_STARTED);

    // orders taken by a waiter belong to nobody, so no customer can touch them
    int waiterOrder = o.startOrder(7);
    o.addToDraft(tea, 1);
    o.submitOrder();
    CHECK(o.getOrder(waiterOrder)->getCustomer().empty());
    CHECK(o.cancelOrder(waiterOrder, "alice") == CancelResult::NOT_YOURS);
    CHECK(o.cancelOrder(waiterOrder, "") == CancelResult::NOT_YOURS);
}

static void testWaitEstimate() {
    std::cout << "customer: waiting-time estimate\n";
    OrderManager o;
    MenuItem tea(1, "Tea", "Drink", 10);
    Order two(0, 1), one(0, 1), three(0, 1);
    two.addItemLimited(tea, 2);      // 5 + 2*2 = 9 minutes
    one.addItemLimited(tea, 1);      // 5 + 2   = 7
    three.addItemLimited(tea, 3);    // 5 + 6   = 11
    int a = o.placeOrder(1, "alice", two);
    int b = o.placeOrder(2, "bob", one);
    int c = o.placeOrder(3, "carol", three);

    WaitEstimate ea = o.estimateFor(a), eb = o.estimateFor(b), ec = o.estimateFor(c);
    CHECK(ea.found && ea.ordersAhead == 0 && ea.minutes == 9);
    CHECK(eb.ordersAhead == 1 && eb.minutes == 16);
    CHECK(ec.ordersAhead == 2 && ec.minutes == 27);

    CHECK(o.startNextInKitchen() == a);
    CHECK(o.estimateFor(b).minutes == 16);          // a is still being cooked
    CHECK(o.markReady(a));
    WaitEstimate ready = o.estimateFor(a);
    CHECK(ready.status == OrderStatus::READY && ready.minutes == 0 && ready.ordersAhead == 0);
    CHECK(o.estimateFor(b).ordersAhead == 0 && o.estimateFor(b).minutes == 7);   // a is done
    CHECK(o.cancelOrder(b, "bob") == CancelResult::OK);
    CHECK(o.estimateFor(c).ordersAhead == 0 && o.estimateFor(c).minutes == 11);
    CHECK(!o.estimateFor(999).found);
}

static void testTips() {
    std::cout << "customer: tips are validated, kept out of revenue, saved and loaded\n";
    Order order(101, 2);
    order.addItem(MenuItem(1, "Thing", "x", 100), 1);
    order.setStatus(OrderStatus::READY);
    PaymentManager p;
    CHECK(!p.setTip(order, -1));
    CHECK(!p.setTip(order, std::numeric_limits<double>::quiet_NaN()));
    CHECK(!p.setTip(order, std::numeric_limits<double>::infinity()));
    CHECK(!p.setTip(order, 100.01));                 // more than the subtotal
    CHECK(p.tipFor(101) == 0.0);
    CHECK(p.setTip(order, 3.333));
    CHECK(p.tipFor(101) == 3.33);                    // rounded to cents
    CHECK(p.setTip(order, 10));                      // choosing again replaces it
    Transaction bill = p.billFor(order);
    CHECK(bill.total == 110.0 && bill.tip == 10.0 && bill.amountDue() == 120.0);

    Transaction receipt;
    CHECK(!p.pay(order, 110, receipt));              // covers the bill but not the tip
    CHECK(p.pay(order, 125, receipt));
    CHECK(receipt.tip == 10.0 && receipt.change == 5.0);
    CHECK(p.totalRevenue() == 110.0);                // the tip is not revenue
    CHECK(p.totalTips() == 10.0);
    CHECK(p.tipFor(101) == 0.0);                     // used up

    CHECK(FileHandler::saveTransactions(p));
    PaymentManager q;
    int skipped = 0;
    CHECK(FileHandler::loadTransactions(q, skipped));
    CHECK(skipped == 0 && q.count() == 1 && q.totalRevenue() == 110.0 && q.totalTips() == 10.0);

    // a file written before tips existed (7 fields) still loads
    writeFile("data/transactions.dat", "RESTAURANTHUB_TRANSACTIONS 1\n7|2|100.00|10.00|110.00|110.00|0.00\n8|1|10.00|1.00|11.00|11.00|0.00|-5.00\n");
    PaymentManager old;
    CHECK(FileHandler::loadTransactions(old, skipped));
    CHECK(old.count() == 1 && old.totalTips() == 0.0 && skipped == 1);   // the negative tip is refused
}

static void testDates() {
    std::cout << "bookings: date handling\n";
    int d = 0;
    CHECK(parseDate("2026-12-05", d) && d == 20261205);
    CHECK(!parseDate("2026-02-29", d));
    CHECK(parseDate("2028-02-29", d) && d == 20280229);
    CHECK(!parseDate("2026-13-01", d));
    CHECK(!parseDate("2026-00-10", d));
    CHECK(!parseDate("2026-04-31", d));
    CHECK(!parseDate("26-12-05", d));
    CHECK(!parseDate("2026-1-05", d));
    CHECK(!parseDate("abcd-ef-gh", d));
    CHECK(!parseDate("", d));
    CHECK(!parseDate("1999-12-31", d));
    CHECK(formatDate(20261205) == "2026-12-05");
    CHECK(formatHour(9) == "09:00");
}

static void testReservations() {
    std::cout << "bookings: best-fit table, clashes, past times, saving\n";
    const int today = 20261203, nowHour = 15;
    ReservationManager r;
    Reservation made;
    CHECK(r.tableCount() == 10 && ReservationManager::largestTable() == 8);

    // the smallest free table that fits is chosen
    CHECK(r.book("alice", 2, 20261205, 19, today, nowHour, made) == BookResult::OK && made.table == 1 && made.id == 1);
    CHECK(r.book("bob", 2, 20261205, 19, today, nowHour, made) == BookResult::OK && made.table == 2);
    CHECK(r.book("carol", 2, 20261205, 19, today, nowHour, made) == BookResult::OK && made.table == 3);
    CHECK(r.book("dave", 2, 20261205, 19, today, nowHour, made) == BookResult::OK && made.table == 4);
    CHECK(r.book("erin", 2, 20261205, 19, today, nowHour, made) == BookResult::OK && made.table == 5);   // 2-seaters are full, so a 4-seater
    CHECK(r.book("frank", 3, 20261205, 19, today, nowHour, made) == BookResult::OK && made.table == 6);

    // validation
    CHECK(r.book("x", 0, 20261205, 19, today, nowHour, made) == BookResult::BAD_PARTY);
    CHECK(r.book("x", 9, 20261205, 19, today, nowHour, made) == BookResult::BAD_PARTY);
    CHECK(r.book("", 2, 20261205, 19, today, nowHour, made) == BookResult::BAD_PARTY);
    CHECK(r.book("x", 2, 20261340, 19, today, nowHour, made) == BookResult::BAD_DATE);
    CHECK(r.book("x", 2, 20261205, 11, today, nowHour, made) == BookResult::BAD_HOUR);
    CHECK(r.book("x", 2, 20261205, 22, today, nowHour, made) == BookResult::BAD_HOUR);
    CHECK(r.book("x", 2, 20261202, 19, today, nowHour, made) == BookResult::PAST);
    CHECK(r.book("x", 2, today, 15, today, nowHour, made) == BookResult::PAST);      // this hour has started
    CHECK(r.book("x", 2, today, 14, today, nowHour, made) == BookResult::PAST);
    CHECK(r.book("x", 2, today, 16, today, nowHour, made) == BookResult::OK);        // later today is fine

    // a booking holds the table for two hours, on both sides
    ReservationManager big;
    CHECK(big.book("a", 8, 20261205, 19, today, nowHour, made) == BookResult::OK && made.table == 10);
    CHECK(big.book("b", 8, 20261205, 20, today, nowHour, made) == BookResult::NO_TABLE);   // overlaps 19-21
    CHECK(big.book("b", 8, 20261205, 18, today, nowHour, made) == BookResult::NO_TABLE);   // 18-20 overlaps
    CHECK(big.book("b", 8, 20261205, 21, today, nowHour, made) == BookResult::OK);         // starts as the first ends
    CHECK(big.book("c", 8, 20261205, 17, today, nowHour, made) == BookResult::OK);         // ends as the first starts
    CHECK(big.book("d", 8, 20261206, 19, today, nowHour, made) == BookResult::OK);         // another day

    // lookups
    CHECK(r.forCustomer("alice", today).size() == 1);
    CHECK(r.forCustomer("alice", 20261206).empty());
    CHECK(r.forCustomer("nobody", today).empty());
    CHECK(r.onDate(20261205).size() == 6);
    CHECK(r.onDate(20261204).empty());
    std::vector<Reservation> day = big.onDate(20261205);
    CHECK(day.size() == 3 && day[0].hour == 17 && day[1].hour == 19 && day[2].hour == 21);   // earliest first

    // saving and loading
    CHECK(FileHandler::saveReservations(r));
    ReservationManager again;
    int skipped = 0;
    CHECK(FileHandler::loadReservations(again, skipped));
    CHECK(skipped == 0 && again.count() == r.count());
    CHECK(again.onDate(20261205).size() == 6);
    CHECK(again.book("zed", 2, 20261207, 13, today, nowHour, made) == BookResult::OK);
    CHECK(made.id == r.nextIdValue());               // ids carry on, none are reused

    writeFile("data/reservations.dat",
        "RESTAURANTHUB_RESERVATIONS 1\n10\n"
        "1|alice|10|8|2026-12-05|19\n"
        "2|bob|10|8|2026-12-05|20\n"            // clashes with booking 1
        "3|carol|10|9|2026-12-06|19\n"          // 9 people do not fit
        "4|dave|11|2|2026-12-06|19\n"           // no table 11
        "5|erin|1|2|2026-02-30|19\n"            // not a date
        "6|frank|1|2|2026-12-06|9\n"            // before opening
        "1|gina|2|2|2026-12-06|19\n"            // id 1 again
        "7|hank|1|2|2026-12-06|19\n");
    ReservationManager damaged;
    CHECK(FileHandler::loadReservations(damaged, skipped));
    CHECK(damaged.count() == 2 && skipped == 6);
}

static void testFeedback() {
    std::cout << "feedback: complaints and reviews\n";
    FeedbackManager f;
    int c1 = f.addComplaint("alice", 0, "  The soup | was cold\n and late  ");
    CHECK(c1 == 1);
    std::vector<Complaint> all = f.allComplaints();
    CHECK(all.size() == 1);
    CHECK(all[0].text.find('|') == std::string::npos && all[0].text.find('\n') == std::string::npos);
    CHECK(all[0].text.front() != ' ' && all[0].text.back() != ' ');
    CHECK(f.addComplaint("alice", 0, "") == -1);
    CHECK(f.addComplaint("alice", 0, "   \n  ") == -1);
    CHECK(f.addComplaint("alice", -3, "bad order number") == -1);
    CHECK(f.addComplaint("", 0, "who am I") == -1);
    int c2 = f.addComplaint("bob", 102, "Wrong dish");
    CHECK(c2 == 2);

    std::string longText(1000, 'x');
    int c3 = f.addComplaint("alice", 0, longText);
    CHECK(f.allComplaints().back().text.size() == FeedbackManager::MAX_TEXT_LENGTH);
    std::string utf8 = "a";
    for (int i = 0; i < 200; i++) utf8 += "\xE2\x82\xAC";           // the euro sign, 3 bytes each
    int c4 = f.addComplaint("alice", 0, utf8);
    CHECK(c4 > 0);
    CHECK(f.allComplaints().back().text.size() % 3 == 1);           // cut between characters, not inside one

    CHECK(f.openComplaintCount() == 4);
    CHECK(f.complaintsOf("alice").size() == 3 && f.complaintsOf("bob").size() == 1);
    CHECK(f.resolveComplaint(c2, "We are sorry | refunded") == ResolveResult::OK);
    CHECK(f.resolveComplaint(c2, "again") == ResolveResult::ALREADY_RESOLVED);
    CHECK(f.resolveComplaint(99, "x") == ResolveResult::NOT_FOUND);
    CHECK(f.openComplaintCount() == 3);

    CHECK(f.addReview("alice", 0, "x") == -1);
    CHECK(f.addReview("alice", 6, "x") == -1);
    CHECK(f.addReview("", 5, "x") == -1);
    CHECK(f.averageRating() == 0.0);
    CHECK(f.addReview("alice", 5, "Great | food") == 1);
    CHECK(f.addReview("bob", 4, "") == 2);                          // the comment is optional
    CHECK(f.reviewCount() == 2 && f.averageRating() == 4.5);
    (void)c1; (void)c3;

    CHECK(FileHandler::saveComplaints(f));
    CHECK(FileHandler::saveReviews(f));
    FeedbackManager g;
    int skipped = 0;
    CHECK(FileHandler::loadComplaints(g, skipped) && skipped == 0);
    CHECK(FileHandler::loadReviews(g, skipped) && skipped == 0);
    CHECK(g.complaintCount() == 4 && g.reviewCount() == 2 && g.averageRating() == 4.5);
    CHECK(g.openComplaintCount() == 3);
    CHECK(g.allComplaints()[1].resolved && !g.allComplaints()[1].resolution.empty());
    CHECK(g.addComplaint("zed", 0, "new") == 5);                    // ids carry on
    CHECK(g.addReview("zed", 3, "ok") == 3);

    writeFile("data/complaints.dat",
        "RESTAURANTHUB_COMPLAINTS 1\n9\n"
        "1|alice|0|Open|fine|\n"
        "1|bob|0|Open|duplicate id|\n"
        "2|bob|0|Maybe|bad status|\n"
        "3|bob|-1|Open|bad order|\n"
        "4|bob|0|Open||\n"                       // no text
        "5|bob|0|Resolved|ok|thanks\n");
    writeFile("data/reviews.dat",
        "RESTAURANTHUB_REVIEWS 1\n9\n"
        "1|alice|5|fine\n"
        "2|bob|9|bad rating\n"
        "1|carl|3|duplicate id\n"
        "3|dana|4|\n");
    FeedbackManager h;
    CHECK(FileHandler::loadComplaints(h, skipped) && skipped == 4 && h.complaintCount() == 2);
    CHECK(FileHandler::loadReviews(h, skipped) && skipped == 2 && h.reviewCount() == 2);
}

static void testCustomerAccountsAndOrderFiles() {
    std::cout << "customer: role, owner saved with orders, older files still load\n";
    AuthManager a;
    a.addStarterAccounts();
    User u;
    CHECK(a.login("customer", "customer123", u) && u.getRole() == Role::CUSTOMER);
    CHECK(roleToString(Role::CUSTOMER) == "Customer");
    CHECK(a.addUser("alice", "secret", Role::CUSTOMER));
    CHECK(FileHandler::saveUsers(a));
    AuthManager b;
    int skipped = 0;
    CHECK(FileHandler::loadUsers(b, skipped) && skipped == 0 && b.userCount() == 6);
    CHECK(b.login("alice", "secret", u) && u.getRole() == Role::CUSTOMER);

    OrderManager o;
    MenuItem tea(1, "Tea", "Drink", 10);
    Order cart(0, 2);
    cart.addItemLimited(tea, 2);
    int mine = o.placeOrder(2, "alice", cart);
    int waiter = o.startOrder(5);
    o.addToDraft(tea, 1);
    o.submitOrder();
    CHECK(FileHandler::saveOrders(o));
    OrderManager again;
    CHECK(FileHandler::loadOrders(again, skipped) && skipped == 0);
    CHECK(again.activeCount() == 2);
    CHECK(again.getOrder(mine)->getCustomer() == "alice");
    CHECK(again.getOrder(waiter)->getCustomer().empty());
    CHECK(again.kitchenQueueSize() == 2);
    CHECK(again.cancelOrder(mine, "alice") == CancelResult::OK);

    // an orders file from before customers existed (no owner field)
    writeFile("data/orders.dat", "RESTAURANTHUB_ORDERS 1\n200\nORDER|101|5|Ready\nITEM|1|Tea|10.00|1\n");
    OrderManager legacy;
    CHECK(FileHandler::loadOrders(legacy, skipped) && skipped == 0);
    CHECK(legacy.getOrder(101) != nullptr && legacy.getOrder(101)->getCustomer().empty());
}

int run_regression_tests() {
    // work in a fresh temporary folder
    fs::path dir = fs::temp_directory_path() / "restauranthub_tests";
    fs::remove_all(dir);
    fs::create_directories(dir);
    fs::current_path(dir);
    FileHandler::ensureDataDir();

    testAccountsWithSpecialCharacters();
    testPriceValidation();
    testMoneyRounding();
    testNoDoublePayment();
    testOrderLimits();
    testManyOrders();
    testSafeSave();
    testCustomerOrders();
    testWaitEstimate();
    testTips();
    testDates();
    testReservations();
    testFeedback();
    testCustomerAccountsAndOrderFiles();

    std::cout << "\n" << (checks - failures) << " of " << checks << " checks passed.\n";
    fs::current_path(fs::temp_directory_path());
    fs::remove_all(dir);
    return failures == 0 ? 0 : 1;
}
