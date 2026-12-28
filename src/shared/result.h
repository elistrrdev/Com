#pragma once

template <class T>
struct Result {
    std::optional<T> value;
    std::string error;

    Result(T v) : value(std::move(v)) {}

    static Result fail(std::string message) {
        Result r;
        r.error = std::move(message);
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