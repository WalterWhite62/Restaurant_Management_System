
#pragma once
#include <iostream>
#include <vector>
#include <string>
#include "../DataStructures/HashMap.h"
#include "../Models/User.h"

class AuthManager {
private:
    HashMap<std::string, User> users;

    // '|' separates the fields of the accounts file; line breaks would split a record
    static bool hasForbiddenChar(const std::string& text) {
        return text.find_first_of("|\n\r") != std::string::npos;
    }

public:

    // Empty constructor
    AuthManager() {}

    AuthManager(const AuthManager&) = delete;
    AuthManager& operator=(const AuthManager&) = delete;

    // Create default starter accounts
    void addStarterAccounts() {
        addUser("admin", "admin123", Role::ADMIN);
        addUser("waiter", "waiter123", Role::WAITER);
        addUser("chef", "chef123", Role::CHEF);
        addUser("cashier", "cashier123", Role::CASHIER);
        addUser("customer", "customer123", Role::CUSTOMER);
    }

    // Add a new user
    bool addUser(const std::string& username,
        const std::string& password,
        Role role) {

        if (username.empty() || password.empty())
            return false;

        // these characters would break the saved accounts file
        if (hasForbiddenChar(username) || hasForbiddenChar(password))
            return false;

        if (users.contains(username))
            return false;

        users.insert(username, User(username, password, role));

        return true;
    }

    // Authenticate user
    bool login(const std::string& username,
        const std::string& password,
        User& loggedIn) {

        User* user = users.find(username);

        if (user == nullptr)
            return false;

        if (!user->checkPassword(password))
            return false;

        loggedIn = *user;

        return true;
    }

    // Return total registered users
    int userCount() const {
        return users.size();
    }

    // Return all registered users
    std::vector<User> allUsers() {
        std::vector<User> result;

        users.forEach([&](const std::string&, User& user) {
            result.push_back(user);
            });

        return result;
    }
};
