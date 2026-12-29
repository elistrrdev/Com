#pragma once

template <class T>
struct Result {
    std::optional<T> value;
    std::string error;
    bool offline = false;

    Result(T v) : value(std::move(v)) {}

    static Result fail(std::string message) {
        Result r;
        r.error = std::move(message);
        return r;
    }

    static Result fail_offline(std::string message) {
        Result r = fail(std::move(message));
        r.offline = true;
        return r;
    }

    template <class U>
    static Result fail_from(const Result<U>& other) {
        Result r = fail(other.error);
        r.offline = other.offline;
        return r;
    }

    explicit operator bool() const { return value.has_value(); }
    T& operator*() { return *value; }
    const T& operator*() const { return *value; }
    T* operator->() { return &*value; }
    const T* operator->() const { return &*value; }

private:
    Result() = default;
};