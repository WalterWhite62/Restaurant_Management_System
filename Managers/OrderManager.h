#pragma once
#include <iostream>

#include <string>
#include <vector>
#include <functional>
#include <cmath>
#include "../DataStructures/DoublyLinkedList.h"
#include "../DataStructures/Queue.h"
#include "../DataStructures/Stack.h"
#include "../Models/Order.h"
#include "../Models/MenuItem.h"

// results for the customer actions below
enum class CancelResult { OK, NOT_FOUND, NOT_YOURS, ALREADY_STARTED };
enum class EditResult { OK, NOT_FOUND, NOT_YOURS, ALREADY_STARTED, BAD_QUANTITY, NOT_IN_ORDER, WOULD_EMPTY };

// a rough answer to "how long until my order is served?"
struct WaitEstimate {
    bool found = false;
    OrderStatus status = OrderStatus::PENDING;
    int ordersAhead = 0;     // orders the kitchen still has to finish before this one
    int minutes = 0;         // 0 when the order is already ready
};

class OrderManager {
private:
    enum class ActionType { ADD, REMOVE };

    // one undoable step while building an order
    struct Action {
        ActionType type;
        MenuItem item;
        int quantity;
    };

    DoublyLinkedList<Order> activeOrders;   // submitted orders that are not paid yet
    Queue<int> kitchenQueue;                // order ids waiting for the kitchen
    Stack<Action> undoStack;
    Stack<Action> redoStack;
    Order draft;                            // the order the waiter is building right now
    bool hasDraft;
    int nextOrderId;

    static void clearStack(Stack<Action>& s) {
        while (!s.isEmpty()) s.pop();
    }

    // position of an order in the active list, or -1
    int indexOf(int orderId) {
        int position = 0, found = -1;
        activeOrders.forEach([&](Order& order) {      // one pass over the list
            if (found == -1 && order.getId() == orderId) found = position;
            position++;
            });
        return found;
    }

    // find a customer's own order that the kitchen has not started yet; says what is wrong otherwise
    Order* editableOrder(int orderId, const std::string& customer, EditResult& problem) {
        Order* order = getOrder(orderId);
        if (order == nullptr) { problem = EditResult::NOT_FOUND; return nullptr; }
        if (customer.empty() || order->getCustomer() != customer) { problem = EditResult::NOT_YOURS; return nullptr; }
        if (order->getStatus() != OrderStatus::PENDING) { problem = EditResult::ALREADY_STARTED; return nullptr; }
        problem = EditResult::OK;
        return order;
    }

public:
    OrderManager() : hasDraft(false), nextOrderId(101) {}

    // copying would share raw pointers inside the data structures, so it is blocked
    OrderManager(const OrderManager&) = delete;
    OrderManager& operator=(const OrderManager&) = delete;

    // ---------- building an order (undo / redo) ----------

    // returns the new order id, or -1 if the table number is not valid (the current draft is kept)
    int startOrder(int tableNumber) {
        if (tableNumber < 1) return -1;
        draft = Order(nextOrderId++, tableNumber);
        hasDraft = true;
        clearStack(undoStack);
        clearStack(redoStack);
        return draft.getId();
    }

    // qty must be 1..MAX_ITEM_QUANTITY, and the total of that dish in the order may not pass the maximum
    bool addToDraft(const MenuItem& item, int qty = 1) {
        if (!hasDraft || qty < 1 || qty > MAX_ITEM_QUANTITY) return false;
        int alreadyInOrder = 0;
        for (const OrderItem& line : draft.getItems()) {
            if (line.menuItemId == item.id) alreadyInOrder = line.quantity;
        }
        if (alreadyInOrder + qty > MAX_ITEM_QUANTITY) return false;
        draft.addItem(item, qty);
        undoStack.push(Action{ ActionType::ADD, item, qty });
        clearStack(redoStack);               // a new action ends the redo history
        return true;
    }

    bool removeFromDraft(int menuItemId, int qty = 1) {
        if (!hasDraft || qty < 1) return false;
        for (const OrderItem& line : draft.getItems()) {
            if (line.menuItemId == menuItemId) {
                // copy what we need before the line is changed or erased
                int removed = (qty < line.quantity) ? qty : line.quantity;
                MenuItem item(line.menuItemId, line.name, "", line.price);
                draft.removeItem(menuItemId, removed);
                undoStack.push(Action{ ActionType::REMOVE, item, removed });
                clearStack(redoStack);
                return true;
            }
        }
        return false;
    }

    bool undo() {
        if (!hasDraft || undoStack.isEmpty()) return false;
        Action a = undoStack.pop();
        if (a.type == ActionType::ADD) draft.removeItem(a.item.id, a.quantity);
        else                           draft.addItem(a.item, a.quantity);
        redoStack.push(a);
        return true;
    }

    bool redo() {
        if (!hasDraft || redoStack.isEmpty()) return false;
        Action a = redoStack.pop();
        if (a.type == ActionType::ADD) draft.addItem(a.item, a.quantity);
        else                           draft.removeItem(a.item.id, a.quantity);
        undoStack.push(a);
        return true;
    }

    const Order& currentDraft() const { return draft; }
    bool hasDraftOrder() const { return hasDraft; }

    // send the draft to the kitchen; returns the order id, or -1 if there is nothing to send
    int submitOrder() {
        if (!hasDraft || draft.isEmpty()) return -1;
        draft.setStatus(OrderStatus::PENDING);
        activeOrders.pushBack(draft);
        kitchenQueue.enqueue(draft.getId());
        int id = draft.getId();
        hasDraft = false;
        clearStack(undoStack);
        clearStack(redoStack);
        return id;
    }

    // ---------- customer orders ----------

    // send a finished order built by a customer straight to the kitchen queue;
    // returns the new order id, or -1 if the table, the customer or a dish is not valid
    int placeOrder(int table, const std::string& customer, const Order& cart) {
        if (table < 1 || customer.empty() || cart.isEmpty()) return -1;
        for (const OrderItem& line : cart.getItems()) {
            if (line.quantity < 1 || line.quantity > MAX_ITEM_QUANTITY) return -1;
            if (!std::isfinite(line.price) || line.price < 0) return -1;
        }
        Order order(nextOrderId++, table);
        order.setCustomer(customer);
        for (const OrderItem& line : cart.getItems()) {
            order.addItem(MenuItem(line.menuItemId, line.name, "", line.price), line.quantity);
        }
        activeOrders.pushBack(order);
        kitchenQueue.enqueue(order.getId());
        return order.getId();
    }

    // the active orders that belong to one customer, oldest first
    std::vector<Order> ordersOf(const std::string& customer) {
        std::vector<Order> result;
        activeOrders.forEach([&](Order& order) {
            if (order.getCustomer() == customer) result.push_back(order);
            });
        return result;
    }

    // a customer may cancel their own order until the chef starts it
    CancelResult cancelOrder(int orderId, const std::string& customer) {
        Order* order = getOrder(orderId);
        if (order == nullptr) return CancelResult::NOT_FOUND;
        if (customer.empty() || order->getCustomer() != customer) return CancelResult::NOT_YOURS;
        if (order->getStatus() != OrderStatus::PENDING) return CancelResult::ALREADY_STARTED;
        Order removed;
        removeOrder(orderId, removed);       // its id stays in the kitchen queue and is skipped later
        return CancelResult::OK;
    }

    // add a dish to a placed order that the kitchen has not started
    EditResult addDishToOrder(int orderId, const std::string& customer, const MenuItem& item, int qty) {
        EditResult problem;
        Order* order = editableOrder(orderId, customer, problem);
        if (order == nullptr) return problem;
        return order->addItemLimited(item, qty) ? EditResult::OK : EditResult::BAD_QUANTITY;
    }

    // remove some or all of a dish from a placed order that the kitchen has not started;
    // taking out the very last dish is refused (cancel the order instead)
    EditResult removeDishFromOrder(int orderId, const std::string& customer, int menuItemId, int qty) {
        EditResult problem;
        Order* order = editableOrder(orderId, customer, problem);
        if (order == nullptr) return problem;
        if (qty < 1) return EditResult::BAD_QUANTITY;
        int inOrder = order->quantityOf(menuItemId);
        if (inOrder == 0) return EditResult::NOT_IN_ORDER;
        if (qty >= inOrder && order->getItems().size() == 1) return EditResult::WOULD_EMPTY;
        order->removeItem(menuItemId, qty);
        return EditResult::OK;
    }

    // rough waiting time, assuming the kitchen cooks one order at a time in the order they arrived
    WaitEstimate estimateFor(int orderId) {
        WaitEstimate estimate;
        int minutes = 0, ahead = 0;
        bool finished = false;
        activeOrders.forEach([&](Order& order) {
            if (finished) return;
            if (order.getId() == orderId) {
                estimate.found = true;
                estimate.status = order.getStatus();
                if (order.getStatus() != OrderStatus::READY) minutes += order.prepMinutes();
                finished = true;
            }
            else if (order.getStatus() == OrderStatus::PENDING || order.getStatus() == OrderStatus::PREPARING) {
                minutes += order.prepMinutes();
                ahead++;
            }
            });
        if (estimate.found) {
            estimate.ordersAhead = (estimate.status == OrderStatus::READY) ? 0 : ahead;
            estimate.minutes = minutes;
        }
        return estimate;
    }

    // ---------- kitchen (queue) ----------

    // take the next waiting order, mark it as preparing, return its id (-1 if none)
    int startNextInKitchen() {
        while (!kitchenQueue.isEmpty()) {
            int id = kitchenQueue.dequeue();
            int index = indexOf(id);
            if (index != -1) {                    // skip orders that were cancelled
                activeOrders.at(index).setStatus(OrderStatus::PREPARING);
                return id;
            }
        }
        return -1;
    }

    bool markReady(int orderId) {
        Order* order = getOrder(orderId);
        if (order == nullptr || order->getStatus() != OrderStatus::PREPARING) return false;
        order->setStatus(OrderStatus::READY);
        return true;
    }

    // how many orders are really waiting (cancelled orders still sitting in the queue are not counted)
    int kitchenQueueSize() {
        int waiting = 0;
        activeOrders.forEach([&](Order& order) {
            if (order.getStatus() == OrderStatus::PENDING) waiting++;
            });
        return waiting;
    }

    // ---------- active orders (doubly linked list) ----------

    // returns nullptr if not found; use the pointer right away, since the list can change
    Order* getOrder(int orderId) {
        int index = indexOf(orderId);
        return (index == -1) ? nullptr : &activeOrders.at(index);
    }

    // take an order out of the active list (a cancellation, or after payment)
    bool removeOrder(int orderId, Order& removedOrder) {
        int index = indexOf(orderId);
        if (index == -1) return false;
        removedOrder = activeOrders.removeAt(index);
        return true;
    }

    int activeCount() const { return activeOrders.size(); }

    void printActive() {
        activeOrders.forEach([](Order& order) { std::cout << order << std::endl; });
    }
    // ---------- for saving and loading ----------

    // every active order, in the order they were submitted
    std::vector<Order> allActiveOrders() {
        std::vector<Order> result;
        activeOrders.forEach([&](Order& order) { result.push_back(order); });
        return result;
    }

    int nextOrderIdValue() const { return nextOrderId; }

    // put a saved order back; pending orders rejoin the kitchen queue in saved order
    bool loadActiveOrder(const Order& order) {
        if (order.isEmpty() || order.getTableNumber() < 1) return false;
        if (order.getStatus() == OrderStatus::PAID) return false;     // paid orders never stay in the active list
        if (indexOf(order.getId()) != -1) return false;
        activeOrders.pushBack(order);
        if (order.getStatus() == OrderStatus::PENDING) {
            kitchenQueue.enqueue(order.getId());
        }
        if (order.getId() >= nextOrderId) nextOrderId = order.getId() + 1;
        return true;
    }

    // remove every active order whose id makes isPaid return true; returns how many were removed
    int dropOrdersWhere(const std::function<bool(int)>& isPaid) {
        int removed = 0;
        for (const Order& order : allActiveOrders()) {
            if (isPaid(order.getId())) {
                Order ignored;
                if (removeOrder(order.getId(), ignored)) removed++;
            }
        }
        return removed;
    }

    // make sure new ids continue after the saved ones
    void reserveOrderIds(int next) {
        if (next > nextOrderId) nextOrderId = next;
    }
};