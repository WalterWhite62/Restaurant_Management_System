# RestaurantHub

A role-based restaurant management system written in C++ where every core feature is powered by a **hand-written data structure** (no `std::stack`, `std::queue`, `std::list` or `std::unordered_map` in the logic). Built to practise data structures and algorithms on a project that behaves like a real application: staff log in, take orders, cook them, and get paid.

> **Status:** working console application. Menu, accounts, active orders, the waitlist, payment history, table bookings, complaints and reviews are saved to the `data/` folder after every change and restored on start-up. Regression tests are in `Tests/`. A SQLite layer is set up (`Utils/Database.h`) but not used for storage yet; a GUI is on the [roadmap](#roadmap).

---

## Features

| Role | What they can do |
|---|---|
| **Admin** | Add, update and remove menu items; list the menu sorted by price; filter by price range; create accounts (staff or customer); read and resolve **complaints**; read **reviews** and the average rating |
| **Waiter** | Build an order with **undo / redo**; submit it to the kitchen; view active orders; manage the customer **waitlist** (add, seat, skip, remove); see the **table bookings** for a date |
| **Chef** | Take the next order from the kitchen queue (first in, first out); mark orders ready |
| **Cashier** | Bill ready orders (10% tax), take payment and give change; view transaction history (newest first); see total revenue (tips are counted separately) |
| **Customer** | **Place an order** (choose a table and dishes, then send it to the kitchen); **add** or **remove a dish** (on the order being built, or on a placed order the kitchen has not started); **book a table**; see the **waiting time** for their order; send a **complaint** and follow its status; leave a **review** (1-5 stars); **pay the bill** (sub-menus **Bill** and **Tip**); **cancel an order** until the chef starts it |

An order moves through a fixed lifecycle, and each step is only allowed for the right role:

```
draft (waiter or customer) -> pending (submitted) -> preparing (chef) -> ready (chef) -> paid and removed (cashier or the customer)
```

A customer can change or cancel their own order only while it is **pending**. Once the chef starts it, it is locked. Customers can only touch their own orders, and orders taken by a waiter belong to nobody, so no customer can change or cancel them.

### Customer notes

- **Tables.** The restaurant has 10 tables (seats: 2, 2, 2, 2, 4, 4, 4, 4, 6, 8), set in `Managers/ReservationManager.h`. A booking gets the **smallest free table** that fits the party, starts between 12:00 and 21:00, and holds the table for **2 hours**. Past times and overlapping bookings are refused.
- **Waiting time.** An estimate that assumes the kitchen cooks one order at a time: 5 minutes per order plus 2 per dish (`Models/Order.h`), counting the orders ahead of yours. It is a rough guide, not a promise.
- **Tips.** Chosen as 5%, 10%, 15% or any amount up to the subtotal. The tip is added to what the customer pays, but it is **not** counted as revenue.
- **Complaints and reviews.** Text is limited to 300 characters; `|` and line breaks are turned into spaces so the saved files stay readable.

---

## Data structures and where they are used

Every structure is a template class in `DataStructures/`, written from scratch.

| Structure | Used for | Key operations | Time complexity |
|---|---|---|---|
| **Stack** | Undo / redo while building an order; transaction history | `push`, `pop`, `peek` | O(1) |
| **Queue** | Kitchen queue (first come, first served) | `enqueue`, `dequeue`, `peek` | O(1) |
| **Doubly linked list** | Active (unpaid) orders, with removal from the middle for cancellations; complaints and reviews | `pushBack`, `popFront`, `removeAt`, `at`, `forEach` | O(1) at the ends; O(n) by index (walks from the nearer end); `forEach` visits everything in one O(n) pass |
| **Circular linked list** | Customer waitlist with a "skip to the back" rotation | `addBack`, `removeFront`, `rotate` | O(1); `removeAt` is O(n) |
| **Binary search tree** | Menu kept sorted by price; price-range queries; table bookings sorted by time (a range query finds clashes) | `insert`, `find`, `remove`, `inOrder`, `rangeQuery` | O(log n) average, O(n) worst case (unbalanced); `rangeQuery` is O(h + k) |
| **Hash map** (BST buckets) | Menu lookup by id; staff accounts by username | `insert`, `find`, `remove` | O(1) average; resizes at 75% load |

### Design notes

- **Hash map with BST buckets.** Each bucket is a BST instead of a linked chain, so even a badly distributed hash degrades to O(log n) per bucket, not O(n). The table doubles in size when it passes 75% load and re-hashes every key.
- **Two structures kept in sync.** `MenuManager` stores items in a hash map (fast lookup by id) *and* a BST keyed by `(price, id)` (sorted view and range queries). The `(price, id)` pair means two dishes with the same price do not overwrite each other. Changing a price removes the old tree entry and inserts a new one.
- **Undo / redo with two stacks.** Each action is pushed onto the undo stack. Undoing pops it, reverses it, and pushes it onto the redo stack. A new action clears the redo stack, because redoing an abandoned timeline would be wrong.
- **The kitchen queue holds order ids, not orders.** The real orders live in the doubly linked list, so the queue cannot hold stale copies. A cancelled order's id is simply skipped when it reaches the front.
- **Printing a stack without losing it.** A stack cannot be iterated, so `PaymentManager::printHistory` pops everything into a second stack and then back.
- **Safe memory handling.** Every node-based structure frees its nodes in its destructor, and copying is disabled (`= delete`) on every class that owns raw pointers (all six data structures and the managers), to prevent double deletes. A compile-time test in `Tests/` makes sure this stays true.
- **Money is rounded to cents.** Tax and totals are rounded to whole cents, so paying the exact amount always works (no floating-point surprises).
- **Crash-safe saving.** Each save writes a temporary file and then replaces the real file in one step (`std::filesystem::rename`). If the program stops between saving a payment and saving the order list, the next start-up removes any order that already has a payment, so it can never be paid twice.

---

## Project structure

```
MyRestaurantHub/
|-- DataStructures/        Stack.h, Queue.h, DoublyLinkedList.h,
|                          CircularLinkedList.h, BST.h, HashMap.h
|-- Models/                MenuItem.h, Order.h, Customer.h,
|                          Transaction.h, User.h, Reservation.h, Feedback.h
|-- Managers/              MenuManager.h, OrderManager.h, WaitlistManager.h,
|                          PaymentManager.h, AuthManager.h,
|                          ReservationManager.h, FeedbackManager.h
|-- Utils/                 FileHandler.h (saving and loading),
|                          Database.h (SQLite wrapper, not used for storage yet)
|-- ThirdParty/sqlite/     SQLite amalgamation
|-- Tests/                 regression_tests.cpp
|-- Main.cpp               Login and the five role menus
`-- README.md
```

Layers depend only downwards, which keeps each part easy to test and replace:

```
Main.cpp (console menus)  ->  Managers (business logic)  ->  Models + DataStructures
```

- **DataStructures** know nothing about restaurants.
- **Models** are plain data classes (items, orders, customers, transactions, users).
- **Managers** combine the two and expose the operations the menus need.
- **Main.cpp** is the only file that reads from or prints to the console, so a different front end can reuse the managers unchanged.

---

## Build and run

**Requirements:** Visual Studio 2022 with the **Desktop development with C++** workload, or any C++17 compiler (see Linux/macOS below).

1. Clone the repository.
2. Open `MyRestaurantHub.sln` in Visual Studio.
3. Select **Debug** and **x64**.
4. Press **Ctrl+F5** to build and run.

All code is header-only apart from `Main.cpp`, so there are no extra libraries to install. The project is set to C++17 (needed for `std::filesystem`).

**Linux / macOS (g++ or clang++):**

```
gcc -O2 -c ThirdParty/sqlite/sqlite3.c -o sqlite3.o
g++ -std=c++17 -O2 -I. Main.cpp sqlite3.o -o restauranthub -ldl -lpthread
./restauranthub
```

### Tests

```
g++ -std=c++17 -I. Tests/regression_tests.cpp -o regression_tests
./regression_tests
```

The tests run in a temporary folder and never touch your real `data/` folder. They cover copy protection, account and price validation, money rounding, double payment (including crash recovery), order limits, safe saving, and all the customer features (orders, cancelling, waiting time, tips, bookings, complaints, reviews).

### Default accounts

| Username | Password | Role |
|---|---|---|
| `admin` | `admin123` | Admin |
| `waiter` | `waiter123` | Waiter |
| `chef` | `chef123` | Chef |
| `cashier` | `cashier123` | Cashier |
| `customer` | `customer123` | Customer |

Starter accounts are only created when there is no `data/users.dat`. **If you already have a `data/users.dat` from an earlier version, there is no customer account yet:** log in as admin and choose *Add an account* with role 5, or delete `data/users.dat` to get the starter accounts again.

The admin can create more accounts from the admin menu (usernames and passwords may not contain `|` or line breaks). After three wrong logins in a row the program waits 5 seconds before asking again.

### Try this walkthrough

1. Log in as **waiter**, start an order for a table (1 or higher), add a few items (1 to 999 of each dish), try **undo** and **redo**, then **submit** it.
2. Log out and log in as **chef**. Start the next order, then mark it ready.
3. Log in as **cashier**. Pay the order (try an amount that is too small first), then check the history and revenue.
4. Log in as **customer**. Place an order, add and remove dishes, check the waiting time, and try to cancel it before and after the chef starts it. Book a table, send a complaint and leave a review. When the chef has marked your order ready, choose **Pay bill**, add a **Tip**, then view the **Bill** and pay.
5. Log in as **admin** and read the complaint and review (resolve the complaint), then as **waiter** and look at the table bookings.

---

## Known limitations

- **Plain-text passwords.** They are stored as typed in `data/users.dat`. Fine for a learning project, not for a real system, which would store salted hashes.
- **The BST is not self-balancing.** Inserting keys in sorted order degrades it to a linked list (and deep recursion). An AVL or red-black tree would guarantee O(log n).
- **Pointers returned by `find` and `getItem` are short-lived.** A later insert can resize the hash map and move the data, so use the pointer right away.
- **Waiters share one draft order.** Each customer builds their own order, but all waiters share a single draft.
- **Customers cannot cancel a booking** once it is made, and there is no self-registration: an admin creates customer accounts.
- **The waiting time is a rough estimate.** It does not track when the chef actually started cooking.
- **Old bookings are kept** in `data/reservations.dat`; nothing deletes past ones.
- **No file locking.** Run only one copy of the program at a time, or the copies will overwrite each other's data files.
- **Single-threaded and console only.**

---

## Roadmap

- [x] Save and load data to disk
- [x] Regression tests for the managers, saving and loading
- [ ] Unit tests for every data structure
- [ ] SQLite storage in place of flat files (schema and wrapper exist in `Utils/Database.h`)
- [ ] Benchmarks against `std::unordered_map` and `std::map`
- [ ] Sales reports and analytics
- [ ] Graphical interface (wxWidgets) on top of the same managers
- [ ] Self-balancing tree

---

## What this project demonstrates

- Implementing core data structures from scratch with templates, including manual memory management
- Choosing a structure to fit each requirement and explaining the trade-offs
- Layered design: data structures, models, business logic and user interface kept separate
- Defensive input handling and clear error behaviour (exceptions for misuse, return values for expected failures)
