/*******************************************************
 Copyright (C) 2026 maulik1512

 This program is free software; you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation; either version 2 of the License, or
 (at your option) any later version.

 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this program; if not, write to the Free Software
 Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 ********************************************************/

#pragma once

#include <utility>
#include <vector>

#include "base/_defs.h"
#include "base/_types.h"

// Everything the user can do with fixed and recurring deposits, EPF, PPF and NPS.
// The order must not change: the menu ids of the navigator follow it.
enum class DepositAction
{
    // id: not used
    NEW_FD, NEW_RD, NEW_EPF, NEW_PPF, NEW_NPS,
    // id: an ordinary account, which becomes a deposit; its entries are not changed
    MAKE_FD, MAKE_RD, MAKE_EPF, MAKE_PPF, MAKE_NPS,
    // id: the account of the deposit
    PAY,        // RD: pay an instalment
    INTEREST,   // add interest to the deposit
    PAID_OUT,   // FD and RD: interest that was paid into an account
    CONTRIBUTE, // EPF, PPF, NPS
    EMPLOYER,   // EPF, NPS
    WITHDRAW,   // EPF, PPF, NPS
    VALUE,      // NPS: the value of the account on a day
    CLOSE,      // FD and RD
    RENEW,      // FD
    EDIT,
    COUNT
};

// Ask the user and save. Return true if something was changed.
bool run_deposit_action(wxWindow* win, DepositAction action, int64 id = -1);

// What can be done with an account, with the text of a menu item. For an ordinary
// account these are the commands that make it a deposit.
auto deposit_actions(int64 account_id) -> std::vector<std::pair<DepositAction, wxString>>;
