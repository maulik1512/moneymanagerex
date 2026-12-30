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

#include "base/_defs.h"
#include "base/_types.h"
#include <vector>

// Everything the user can do with gold plans, digital gold and jewellery.
enum class GoldAction
{
    // id: account of the plan
    PLAN_NEW, PLAN_EDIT, PLAN_PAY, PLAN_BONUS, PLAN_GAIN, PLAN_BUY,
    // id: account of the digital gold; it may be -1 for buy, sell, and mint
    DIGITAL_NEW, DIGITAL_BUY, DIGITAL_SELL, DIGITAL_MINT,
    // id: transaction of the entry
    DIGITAL_EDIT, DIGITAL_DELETE,
    // id: asset
    PIECE_NEW, PIECE_EDIT, PIECE_OUT, PIECE_OWNED, PIECE_DELETE,
    // buy something for somebody else
    PIECE_GIVE,
    // for many assets, see mark_gold_paid()
    PIECE_PAID,
    // types of jewellery, shops and persons
    LISTS,
    RATE
};

// Ask the user and save. Return true if something was changed.
bool run_gold_action(wxWindow* win, GoldAction action, int64 id = -1);

// What is left to pay for these pieces was paid, but not from an account.
bool mark_gold_paid(wxWindow* win, const std::vector<int64>& asset_id_a);
