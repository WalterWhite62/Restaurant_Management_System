#pragma once
#include <iostream>
#include <string>
#include <vector>
#include <algorithm>
#include <climits>
#include <utility>
#include "../DataStructures/BST.h"
#include "../Models/Reservation.h"

// the restaurant's tables: table number 1 has TABLE_CAPACITIES[0] seats, and so on
inline constexpr int TABLE_CAPACITIES[] = { 2, 2, 2, 2, 4, 4, 4, 4, 6, 8 };
inline constexpr int TABLE_COUNT = static_cast<int>(sizeof(TABLE_CAPACITIES) / sizeof(TABLE_CAPACITIES[0]));

enum class BookResult { OK, BAD_PARTY, BAD_DATE, BAD_HOUR, PAST, NO_TABLE };

class ReservationManager {
public:
    static constexpr int OPEN_HOUR = 12;         // first booking starts at 12:00
    static constexpr int LAST_START_HOUR = 21;   // last booking starts at 21:00
    static constexpr int DINING_HOURS = 2;       // a booking holds its table for this many hours

private:
    // key = (date * 100 + hour, table), so the tree is sorted by time and range queries find clashes fast
    typedef std::pair<long long, int> Key;
    BST<Key, Reservation> byTime;
    int nextId;

    static Key keyOf(const Reservation& r) {
        return Key(static_cast<long long>(r.date) * 100 + r.hour, r.table);
    }

    // is this table free for the whole dining time that starts at this hour?
    bool tableFree(int table, int date, int hour) {
        long long base = static_cast<long long>(date) * 100;
        int lowHour = std::max(0, hour - (DINING_HOURS - 1));
        int highHour = std::min(23, hour + (DINING_HOURS - 1));
        bool busy = false;
        byTime.rangeQuery(Key(base + lowHour, INT_MIN), Key(base + highHour, INT_MAX),
            [&](const Key&, Reservation& r) { if (r.table == table) busy = true; });
        return !busy;
    }

    bool idInUse(int id) {
        bool used = false;
        byTime.inOrder([&](const Key&, Reservation& r) { if (r.id == id) used = true; });
        return used;
    }

public:
    ReservationManager() : nextId(1) {}

    ReservationManager(const ReservationManager&) = delete;
    ReservationManager& operator=(const ReservationManager&) = delete;

    int tableCount() const { return TABLE_COUNT; }

    static int largestTable() {
        int best = 0;
        for (int capacity : TABLE_CAPACITIES) best = std::max(best, capacity);
        return best;
    }

    // Book the smallest free table that fits the party. today / nowHour come from the clock
    // (passed in so the rules can be tested). On success the booking is returned in "made".
    BookResult book(const std::string& customer, int partySize, int date, int hour,
        int today, int nowHour, Reservation& made) {
        if (customer.empty() || partySize < 1 || partySize > largestTable()) return BookResult::BAD_PARTY;
        if (!isValidDate(date)) return BookResult::BAD_DATE;
        if (hour < OPEN_HOUR || hour > LAST_START_HOUR) return BookResult::BAD_HOUR;
        if (date < today || (date == today && hour <= nowHour)) return BookResult::PAST;

        int best = 0;
        for (int table = 1; table <= TABLE_COUNT; table++) {
            int seats = TABLE_CAPACITIES[table - 1];
            if (seats < partySize) continue;
            if (!tableFree(table, date, hour)) continue;
            if (best == 0 || seats < TABLE_CAPACITIES[best - 1]) best = table;   // smallest table that fits
        }
        if (best == 0) return BookResult::NO_TABLE;

        made = Reservation(nextId++, customer, best, partySize, date, hour);
        byTime.insert(keyOf(made), made);
        return BookResult::OK;
    }

    // one customer's bookings from a date onwards, soonest first
    std::vector<Reservation> forCustomer(const std::string& customer, int fromDate) {
        std::vector<Reservation> result;
        byTime.inOrder([&](const Key&, Reservation& r) {
            if (r.customer == customer && r.date >= fromDate) result.push_back(r);
            });
        return result;
    }

    // every booking on one date, earliest first
    std::vector<Reservation> onDate(int date) {
        std::vector<Reservation> result;
        long long base = static_cast<long long>(date) * 100;
        byTime.rangeQuery(Key(base, INT_MIN), Key(base + 23, INT_MAX),
            [&](const Key&, Reservation& r) { result.push_back(r); });
        return result;
    }

    int count() const { return byTime.size(); }

    // ---------- for saving and loading ----------

    std::vector<Reservation> allReservations() {
        std::vector<Reservation> result;
        byTime.inOrder([&](const Key&, Reservation& r) { result.push_back(r); });
        return result;
    }

    int nextIdValue() const { return nextId; }

    // put a saved booking back; returns false if it is damaged, a duplicate or clashes with another
    bool loadReservation(const Reservation& r) {
        if (r.id < 1 || r.customer.empty()) return false;
        if (r.table < 1 || r.table > TABLE_COUNT) return false;
        if (r.partySize < 1 || r.partySize > TABLE_CAPACITIES[r.table - 1]) return false;
        if (!isValidDate(r.date) || r.hour < OPEN_HOUR || r.hour > LAST_START_HOUR) return false;
        if (idInUse(r.id) || !tableFree(r.table, r.date, r.hour)) return false;
        byTime.insert(keyOf(r), r);
        if (r.id >= nextId) nextId = r.id + 1;
        return true;
    }

    void reserveIds(int next) {
        if (next > nextId) nextId = next;
    }
};
