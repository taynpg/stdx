#include "stdx/error.h"

namespace stdx {

namespace {

thread_local std::string t_error;

}   // namespace

std::string get_error()
{
    return t_error;
}

void clear_error()
{
    t_error.clear();
}

namespace detail {

void set_error(std::string message)
{
    t_error = std::move(message);
}

}   // namespace detail

}   // namespace stdx
