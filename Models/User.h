#pragma once
#include <string>

enum class Role { ADMIN, WAITER, CHEF, CASHIER, CUSTOMER };

inline std::string roleToString(Role r) {
    switch (r) {
    case Role::ADMIN:   return "Admin";
    case Role::WAITER:  return "Waiter";
    case Role::CHEF:    return "Chef";
    case Role::CASHIER: return "Cashier";
    case Role::CUSTOMER: return "Customer";
    }
    return "Unknown";
}

class User {
private:
    std::string username;
    std::string password;   // plain text: fine for a class project, never for a real system
    Role role;

public:
    User() : role(Role::WAITER) {}
    User(const std::string& name, const std::string& pass, Role userRole)
        : username(name), password(pass), role(userRole) {
    }

    const std::string& getUsername() const { return username; }
    const std::string& getPassword() const { return password; }
    Role getRole() const { return role; }
    bool checkPassword(const std::string& attempt) const { return password == attempt; }
};
  