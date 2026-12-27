#pragma once

#include <composia/Carbon.hpp>
#include <composia/List.hpp>

namespace composia::carbon::detail {

bool auto_hide_scrollbars() noexcept;

// The controller retains the row renderer across openings.
struct PopupRows {
    bool fresh{true};
    Connection closed;
};

controls::List::RowRenderer rows(const controls::List&, const Theme&, controls::List* view = nullptr,
                                 controls::Picker* picker = nullptr, std::shared_ptr<PopupRows> popup = {});
}
