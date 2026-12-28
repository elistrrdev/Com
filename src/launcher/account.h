#pragma once

struct Account {
    std::string username;
    std::string uuid;
    std::string access_token;
    std::string refresh_token;
};

struct AccountsStore {
    std::optional<size_t> selected;
    std::vector<Account> accounts;

    static AccountsStore load();
    void save() const;
    const Account* active() const;
    Account* find(const std::string& uuid);
};