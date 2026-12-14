#pragma once
#include <iostream>
#include <string>
#include <vector>
#include "MenuItem.h"

// the most of one dish a single order may hold (also stops integer overflow)
constexpr int MAX_ITEM_QUANTITY = 999;

// rough kitchen speed, used for the "waiting time" estimate
constexpr int BASE_PREP_MINUTES = 5;     // every order takes at least this long
constexpr int MINUTES_PER_ITEM = 2;      // plus this much for each dish

enum class OrderStatus { PENDING, PREPARING, READY, PAID };

inline std::string statusToString(OrderStatus s) {
    switch (s) {
    case OrderStatus::PENDING:   return "Pending";
    case OrderStatus::PREPARING: return "Preparing";
    case OrderStatus::READY:     return "Ready";
    case OrderStatus::PAID:      return "Paid";
    }
    return "Unknown";
}

struct OrderItem {
    int menuItemId;
    std::string name;
    double price;
    int quantity;
};

class Order {
private:
    int id;
    int tableNumber;
    OrderStatus status;
    std::string customer;            // username of the customer who placed it ("" for orders taken by a waiter)
    std::vector<OrderItem> items;

public:
    Order() : id(0), tableNumber(0), status(OrderStatus::PENDING) {}
    Order(int orderId, int table) : id(orderId), tableNumber(table), status(OrderStatus::PENDING) {}

    int getId() const { return id; }
    int getTableNumber() const { return tableNumber; }
    OrderStatus getStatus() const { return status; }
    void setStatus(OrderStatus s) { status = s; }
    const std::string& getCustomer() const { return customer; }
    void setCustomer(const std::string& name) { customer = name; }
    const std::vector<OrderItem>& getItems() const { return items; }

    // add an item; if it is already in the order, increase its quantity
    void addItem(const MenuItem& item, int qty = 1) {
        for (OrderItem& line : items) {
            if (line.menuItemId == item.id) {
                line.quantity += qty;
                return;
            }
        }
        items.push_back(OrderItem{ item.id, item.name, item.price, qty });
    }

    // how many of this dish are in the order (0 if none)
    int quantityOf(int menuItemId) const {
        for (const OrderItem& line : items) {
            if (line.menuItemId == menuItemId) return line.quantity;
        }
        return 0;
    }

    // like addItem, but refuses a quantity below 1 or a total of the dish above MAX_ITEM_QUANTITY
    bool addItemLimited(const MenuItem& item, int qty) {
        if (qty < 1 || qty > MAX_ITEM_QUANTITY) return false;
        if (quantityOf(item.id) + qty > MAX_ITEM_QUANTITY) return false;
        addItem(item, qty);
        return true;
    }

    // remove some or all of an item; returns false if the item is not in the order
    bool removeItem(int menuItemId, int qty = 1) {
        for (std::size_t i = 0; i < items.size(); i++) {
            if (items[i].menuItemId == menuItemId) {
                if (qty >= items[i].quantity) {
                    items.erase(items.begin() + i);
                }
                else {
                    items[i].quantity -= qty;
                }
                return true;
            }
        }
        return false;
    }

    double subtotal() const {
        double sum = 0.0;
        for (const OrderItem& line : items) {
            sum += line.price * line.quantity;
        }
        return sum;
    }

    int itemCount() const {
        int n = 0;
        for (const OrderItem& line : items) {
            n += line.quantity;
        }
        return n;
    }

    // rough time the kitchen needs for this order
    int prepMinutes() const { return BASE_PREP_MINUTES + MINUTES_PER_ITEM * itemCount(); }

    bool isEmpty() const { return items.empty(); }
};

inline std::ostream& operator<<(std::ostream& os, const Order& order) {
    os << "Order #" << order.getId()
        << " (Table " << order.getTableNumber()
        << ", " << statusToString(order.getStatus());
    if (!order.getCustomer().empty()) os << ", customer " << order.getCustomer();
    os << ", " << order.itemCount() << " items"
        << ", subtotal " << order.subtotal() << ")";
    return os;
}
