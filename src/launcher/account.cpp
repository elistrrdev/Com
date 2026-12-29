#include "launcher/account.h"

#include "launcher/json.h"
#include "shared/files.h"
#include "shared/paths.h"

namespace {

using CryptFn = BOOL(WINAPI*)(DATA_BLOB*, DWORD, DATA_BLOB*);

BOOL WINAPI protect(DATA_BLOB* in, DWORD flags, DATA_BLOB* out) {
    return CryptProtectData(in, nullptr, nullptr, nullptr, nullptr, flags, out);
}

BOOL WINAPI unprotect(DATA_BLOB* in, DWORD flags, DATA_BLOB* out) {
    return CryptUnprotectData(in, nullptr, nullptr, nullptr, nullptr, flags, out);
}

std::optional<std::string> dpapi(CryptFn fn, std::string_view data) {
    DATA_BLOB in{static_cast<DWORD>(data.size()), reinterpret_cast<BYTE*>(const_cast<char*>(data.data()))};
    DATA_BLOB out{};
    if (!fn(&in, CRYPTPROTECT_UI_FORBIDDEN, &out)) {
        return std::nullopt;
    }
    std::string res(reinterpret_cast<const char*>(out.pbData), out.cbData);
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return res;
}

std::string accounts_path() {
    return files::join(paths::config_dir(), "accounts.dat");
}

}

uint64_t AccountsStore::modified_time() {
    return files::modified_time(accounts_path());
}

std::optional<AccountsStore> AccountsStore::read() {
    auto enc = files::read_text(accounts_path());
    auto dec = enc ? dpapi(unprotect, *enc) : std::nullopt;
    if (!dec) {
        return std::nullopt;
    }
    auto v = json::parse(*dec);
    if (!v || !(*v)["accounts"].is_array()) {
        return std::nullopt;
    }
    AccountsStore store;
    for (const json::Value& item : (*v)["accounts"].items()) {
        for (const char* key : {"username", "uuid", "access_token", "refresh_token"}) {
            if (!item[key].is_string()) {
                return std::nullopt;
            }
        }
        store.accounts.push_back({item["username"].str(), item["uuid"].str(), item["access_token"].str(), item["refresh_token"].str()});
    }
    if (auto idx = (*v)["selected"].as_u64()) {
        store.selected = static_cast<size_t>(*idx);
    }
    return store;
}

void AccountsStore::save() const {
    json::Value list = json::Value::array();
    for (const Account& a : accounts) {
        list.push(json::Value::object({
            {"username", a.username},
            {"uuid", a.uuid},
            {"access_token", a.access_token},
            {"refresh_token", a.refresh_token},
        }));
    }
    json::Value v = json::Value::object();
    v.set("selected", selected ? json::Value(static_cast<uint64_t>(*selected)) : json::Value());
    v.set("accounts", std::move(list));
    files::create_dirs(paths::config_dir());
    if (auto enc = dpapi(protect, json::dump(v))) {
        files::write_atomic(accounts_path(), *enc);
    }
}

const Account* AccountsStore::active() const {
    return selected && *selected < accounts.size() ? &accounts[*selected] : nullptr;
}

Account* AccountsStore::find(const std::string& uuid) {
    auto it = std::find_if(accounts.begin(), accounts.end(), [&](const Account& a) { return a.uuid == uuid; });
    return it == accounts.end() ? nullptr : &*it;
}