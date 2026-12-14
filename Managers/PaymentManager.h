#pragma once
#include <iostream>
#include <vector>
#include "../DataStructures/Stack.h"
#include "../DataStructures/HashMap.h"
#include "../Models/Order.h"
#include "../Models/Transaction.h"

class PaymentManager {
private:
    Stack<Transaction> history;     // the newest payment is on top
    HashMap<int, bool> paidOrders;  // ids of orders that already have a payment (stops double payment)
    HashMap<int, double> pendingTips; // tips chosen for orders that are not paid yet
    double revenue;                 // bills only; tips are kept apart
    double tipTotal;
    int paymentCount;

public:
    PaymentManager() : revenue(0.0), tipTotal(0.0), paymentCount(0) {}

    PaymentManager(const PaymentManager&) = delete;
    PaymentManager& operator=(const PaymentManager&) = delete;

    // ---------- tips ----------

    // choose the tip for an order (0 to 100% of its subtotal); returns false if the amount is not allowed
    bool setTip(const Order& order, double tip) {
        if (!std::isfinite(tip) || tip < 0) return false;
        double rounded = roundToCents(tip);
        if (rounded > roundToCents(order.subtotal())) return false;
        pendingTips.insert(order.getId(), rounded);
        return true;
    }

    // the tip chosen so far for this order (0 if none)
    double tipFor(int orderId) {
        double* tip = pendingTips.find(orderId);
        return tip ? *tip : 0.0;
    }

    // ---------- paying ----------

    // what the customer owes: subtotal, 10% tax, the chosen tip and the total (nothing paid yet)
    Transaction billFor(const Order& order) {
        return Transaction(order.getId(), order.getTableNumber(), order.subtotal(), 0.0, tipFor(order.getId()));
    }

    // has this order already been paid?
    bool hasPaid(int orderId) const { return paidOrders.contains(orderId); }

    // returns false if the order is not ready, was already paid, or the amount is too small
    bool pay(const Order& order, double amountPaid, Transaction& receipt) {
        if (order.getStatus() != OrderStatus::READY) return false;
        if (hasPaid(order.getId())) return false;
        Transaction t(order.getId(), order.getTableNumber(), order.subtotal(), amountPaid, tipFor(order.getId()));
        if (!t.isPaidInFull()) return false;
        history.push(t);
        paidOrders.insert(t.orderId, true);
        pendingTips.remove(t.orderId);
        revenue += t.total;
        tipTotal += t.tip;
        paymentCount++;
        receipt = t;
        return true;
    }

    // print newest first; the stack has no way to look inside, so pop into a second stack and back
    void printHistory() {
        Stack<Transaction> temp;
        while (!history.isEmpty()) {
            Transaction t = history.pop();
            std::cout << t << std::endl;
            temp.push(t);
        }
        while (!temp.isEmpty()) {
            history.push(temp.pop());
        }
    }

    // every transaction, oldest first (for saving); the stack is left as it was
    std::vector<Transaction> allTransactions() {
        std::vector<Transaction> newestFirst;
        while (!history.isEmpty()) {
            newestFirst.push_back(history.pop());
        }
        for (int i = (int)newestFirst.size() - 1; i >= 0; i--) {
            history.push(newestFirst[i]);        // push the oldest first, so the newest ends on top
        }
        return std::vector<Transaction>(newestFirst.rbegin(), newestFirst.rend());
    }

    // put a saved transaction back (load them oldest first)
    void loadTransaction(const Transaction& t) {
        history.push(t);
        paidOrders.insert(t.orderId, true);
        revenue += t.total;
        tipTotal += t.tip;
        paymentCount++;
    }

    double totalRevenue() const { return revenue; }
    double totalTips() const { return tipTotal; }
    int count() const { return paymentCount; }
};
