/* TradingPanel.cpp
Copyright (c) 2014 by Michael Zahniser

Endless Sky is free software: you can redistribute it and/or modify it under the
terms of the GNU General Public License as published by the Free Software
Foundation, either version 3 of the License, or (at your option) any later version.

Endless Sky is distributed in the hope that it will be useful, but WITHOUT ANY
WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
PARTICULAR PURPOSE. See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License along with
this program. If not, see <https://www.gnu.org/licenses/>.
*/

#include "TradingPanel.h"

#include "Color.h"
#include "Command.h"
#include "DialogPanel.h"
#include "text/DisplayText.h"
#include "shader/FillShader.h"
#include "text/Font.h"
#include "text/FontSet.h"
#include "text/Format.h"
#include "text/Translation.h"
#include "GameData.h"
#include "Information.h"
#include "Interface.h"
#include "MapDetailPanel.h"
#include "Messages.h"
#include "Outfit.h"
#include "Planet.h"
#include "PlayerInfo.h"
#include "Preferences.h"
#include "Screen.h"
#include "System.h"
#include "UI.h"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>

using namespace std;

const size_t SELL_OUTFITS_DISPLAY_LIMIT = 15;



TradingPanel::TradingPanel(PlayerInfo &player)
	: player(player), planet(*player.GetPlanet()), system(*player.GetSystem()),
	COMMODITY_COUNT(GameData::Commodities().size())
{
	SetTrapAllEvents(false);
}



TradingPanel::~TradingPanel()
{
	if(profit)
	{
		string message;
		if(profit < 0)
			message = Format::Replace(T("You sold <cargo> at a loss of <amount>."),
				{{"cargo", Format::CargoString(tonsSold, T("cargo"))},
				{"amount", Format::CreditString(-profit)}});
		else
			message = Format::Replace(T("You sold <cargo> for a total profit of <amount>."),
				{{"cargo", Format::CargoString(tonsSold, T("cargo"))},
				{"amount", Format::CreditString(profit)}});

		Messages::Add({message, GameData::MessageCategories().Get("normal")});
	}
}



void TradingPanel::Step()
{
	DoHelp("trading");
}



void TradingPanel::Draw()
{
	Information info;
	const Interface *tradeUi = GameData::Interfaces().Get(Screen::Width() < 1280 ? "trade (small screen)" : "trade");
	Rectangle box = tradeUi->GetBox("content");
	int minX = box.Left();
	int firstY = box.Top();
	int nameX = tradeUi->GetValue("column: name");
	int priceX = tradeUi->GetValue("column: price");
	int levelX = tradeUi->GetValue("column: price level");
	int profitX = tradeUi->GetValue("column: profit");
	int buyX = tradeUi->GetValue("column: buy");
	int sellX = tradeUi->GetValue("column: sell");
	int holdX = tradeUi->GetValue("column: in cargo hold");

	// Keep each column inside its own cell so longer translations cannot
	// overlap the next column. The 5 px gap also separates numbers visually.
	const Layout nameLayout(priceX - nameX - 5);
	const Layout priceLayout(levelX - priceX - 5);
	const Layout levelLayout(profitX - levelX - 5);
	const Layout profitLayout(buyX - profitX - 5);
	const Layout buyLayout(sellX - buyX - 5);
	const Layout sellLayout(holdX - sellX - 5);
	const Layout holdLayout(max(1, static_cast<int>(box.Right()) - (minX + holdX) - 5));
	const Layout notForSaleLayout(holdX - levelX - 5);

	const Color &back = *GameData::Colors().Get("faint");
	int selectedRow = player.MapColoring();
	if(selectedRow >= 0 && selectedRow < COMMODITY_COUNT)
	{
		const Point center(box.Center().X(), firstY + 20 * selectedRow + 33);
		const Point dimensions(box.Width() - 20., 20.);
		FillShader::Fill(center, dimensions, back);
	}

	const Font &font = FontSet::Get(14);
	const Color &unselected = *GameData::Colors().Get("medium");
	const Color &selected = *GameData::Colors().Get("bright");

	const string tradeLevel[] = {
		T("(very low)"), T("(low)"), T("(medium)"), T("(high)"), T("(very high)")
	};

	string mod = "x " + to_string(Modifier());
	info.SetString("multiplier", mod);

	info.SetString("free cargo space", to_string(player.Cargo().Free()));

	int missionCargo = player.Cargo().MissionCargoSize();
	double minableCargo = player.Cargo().MinablesSizePrecise();
	double outfitCargo = max(0., player.Cargo().OutfitsSizePrecise() - minableCargo);
	if(minableCargo || outfitCargo || missionCargo)
	{
		string cargo;
		if(minableCargo && missionCargo)
			cargo = T("mission cargo and other items");
		else if(outfitCargo && missionCargo)
			cargo = T("outfits and mission cargo");
		else if(outfitCargo && minableCargo)
			cargo = T("outfits and minables");
		else if(outfitCargo)
			cargo = T("outfits");
		else if(minableCargo)
			cargo = T("minables");
		else
			cargo = T("mission cargo");
		info.SetString("other cargo", Format::Replace(T("<mass> of <cargo>"),
			{{"mass", Format::MassString(ceil(minableCargo + outfitCargo + missionCargo))},
			{"cargo", cargo}}));
	}

	int i = 0;
	int y = firstY + 5;
	bool canSell = false;
	bool canBuy = false;
	for(const Trade::Commodity &commodity : GameData::Commodities())
	{
		y += 20;
		int price = system.Trade(commodity.name);
		int hold = player.Cargo().Get(commodity.name);

		bool isSelected = (i++ == selectedRow);
		const Color &color = (isSelected ? selected : unselected);
		font.Draw({T(commodity.name), nameLayout}, Point(minX + nameX, y), color);

		if(price)
		{
			canBuy |= isSelected;
			font.Draw({to_string(price), priceLayout}, Point(minX + priceX, y), color);

			int basis = player.GetBasis(commodity.name);
			if(basis && basis != price && hold)
			{
				string profit = to_string(price - basis);
				font.Draw({profit, profitLayout}, Point(minX + profitX, y), color);
				info.SetCondition("has profit");
			}
			int level = (price - commodity.low);
			if(level < 0)
				level = 0;
			else if(level >= (commodity.high - commodity.low))
				level = 4;
			else
				level = (5 * level) / (commodity.high - commodity.low);
			font.Draw({tradeLevel[level], levelLayout}, Point(minX + levelX, y), color);

			font.Draw({T("[buy]"), buyLayout}, Point(minX + buyX, y), color);
			font.Draw({T("[sell]"), sellLayout}, Point(minX + sellX, y), color);
		}
		else
		{
			font.Draw({"----", priceLayout}, Point(minX + priceX, y), color);
			font.Draw({T("(not for sale)"), notForSaleLayout}, Point(minX + levelX, y), color);
		}

		if(hold)
		{
			canSell |= (price != 0);
			font.Draw({to_string(hold), holdLayout}, Point(minX + holdX, y), selected);
		}
	}

	bool hasOutfitter = planet.HasOutfitter();
	canSellOutfits = outfitCargo && (hasOutfitter || Preferences::Has("Sell outfits without outfitter"));
	canStoreOutfits = outfitCargo && hasOutfitter;
	if(canSellOutfits)
		info.SetCondition("can sell outfits");
	if(canStoreOutfits)
		info.SetCondition("can store outfits");
	if(minableCargo)
		info.SetCondition("can sell minables");
	if(canSell)
		info.SetCondition("can sell");
	if(player.Cargo().Free() > 0 && canBuy)
		info.SetCondition("can buy");

	tradeUi->Draw(info, this);
}



// Only override the ones you need; the default action is to return false.
bool TradingPanel::KeyDown(SDL_Keycode key, Uint16 mod, const Command &command, bool isNewPress)
{
	bool shift = mod & KMOD_SHIFT;
	if(command.Has(Command::HELP))
		DoHelp("trading", true);
	else if(key == SDLK_UP)
		player.SetMapColoring(max(0, player.MapColoring() - 1));
	else if(key == SDLK_DOWN)
		player.SetMapColoring(max(0, min(COMMODITY_COUNT - 1, player.MapColoring() + 1)));
	else if(key == SDLK_EQUALS || key == SDLK_KP_PLUS || key == SDLK_PLUS || key == SDLK_RETURN || key == SDLK_SPACE)
		Buy(1);
	else if(key == SDLK_MINUS || key == SDLK_KP_MINUS || key == SDLK_BACKSPACE || key == SDLK_DELETE)
		Buy(-1);
	else if(key == 'u' || (key == 'b' && shift))
		Buy(1000000000);
	else if(key == 'e' || (key == 's' && shift))
	{
		for(const auto &it : player.Cargo().Commodities())
		{
			const string &commodity = it.first;
			const int64_t &amount = it.second;
			int64_t price = system.Trade(commodity);
			if(!price || !amount)
				continue;

			int64_t basis = player.GetBasis(commodity, -amount);
			profit += amount * price + basis;
			tonsSold += amount;

			GameData::AddPurchase(system, commodity, -amount);
			player.AdjustBasis(commodity, basis);
			player.Accounts().AddCredits(amount * price);
			player.Cargo().Remove(commodity, amount);
		}
	}
	else if((key == 'n' || (key == 'm' && shift)) && player.Cargo().MinablesSizePrecise())
	{
		if(Preferences::Has("Confirm selling minables"))
			GetUI().Push(DialogPanel::CallFunctionIfOk([this]() { SellOutfitsOrMinables(true); },
				OutfitSalesMessage(true), 1, Truncate::NONE, true));
		else
			SellOutfitsOrMinables(true);
	}
	else if((key == 'f' || (key == 'o' && shift)) && canSellOutfits)
	{
		if(Preferences::Has("Confirm selling outfits"))
			GetUI().Push(DialogPanel::CallFunctionIfOk([this]() { SellOutfitsOrMinables(false); },
				OutfitSalesMessage(false), 1, Truncate::NONE, true));
		else
			SellOutfitsOrMinables(false);
	}
	else if(key == 'r' && canStoreOutfits)
		StoreOutfitsFromCargo();
	else if(command.Has(Command::MAP))
		GetUI().Push(new MapDetailPanel(player));
	else
		return false;

	return true;
}



bool TradingPanel::Click(int x, int y, MouseButton button, int clicks)
{
	if(button != MouseButton::LEFT)
		return false;

	const Interface *tradeUi = GameData::Interfaces().Get(Screen::Width() < 1280 ? "trade (small screen)" : "trade");
	Rectangle box = tradeUi->GetBox("content");
	int minX = box.Left();
	int firstY = box.Top();
	int maxX = box.Right();
	int buyX = tradeUi->GetValue("column: buy");
	int sellX = tradeUi->GetValue("column: sell");
	int holdX = tradeUi->GetValue("column: in cargo hold");
	int maxY = firstY + 25 + 20 * COMMODITY_COUNT;
	if(x >= minX && x <= maxX && y >= firstY + 25 && y < maxY)
	{
		player.SetMapColoring((y - firstY - 25) / 20);
		if(x >= minX + buyX && x < minX + sellX)
			Buy(1);
		else if(x >= minX + sellX && x < minX + holdX)
			Buy(-1);
	}
	else
		return false;

	return true;
}



void TradingPanel::Buy(int64_t amount)
{
	int selectedRow = player.MapColoring();
	if(selectedRow < 0 || selectedRow >= COMMODITY_COUNT)
		return;

	amount *= Modifier();
	const string &type = GameData::Commodities()[selectedRow].name;
	int64_t price = system.Trade(type);
	if(!price)
		return;

	if(amount > 0)
	{
		amount = min(amount, min<int64_t>(player.Cargo().Free(), player.Accounts().Credits() / price));
		player.AdjustBasis(type, amount * price);
	}
	else
	{
		// Selling cargo:
		amount = max<int64_t>(amount, -player.Cargo().Get(type));

		int64_t basis = player.GetBasis(type, amount);
		player.AdjustBasis(type, basis);
		profit += -amount * price + basis;
		tonsSold += -amount;
	}
	amount = player.Cargo().Add(type, amount);
	player.Accounts().AddCredits(-amount * price);
	GameData::AddPurchase(system, type, amount);
}



void TradingPanel::SellOutfitsOrMinables(bool sellMinables)
{
	int day = player.GetDate().DaysSinceEpoch();
	for(const auto &[outfit, count] : player.Cargo().Outfits())
	{
		if(!count || sellMinables != static_cast<bool>(outfit->GetPrecise("minable")))
			continue;
		int64_t value = player.FleetDepreciation().Value(outfit, day, count);
		profit += value;
		tonsSold += static_cast<int>(count * outfit->Mass());

		player.AddStock(outfit, count);
		player.Accounts().AddCredits(value);
		player.Cargo().Remove(outfit, count);
	}
}



string TradingPanel::OutfitSalesMessage(bool sellMinables) const
{
	struct OutfitInfo {
		string name;
		int64_t count, value;
	};
	vector<OutfitInfo> outfitValue;
	double tonsSold = 0;
	int profit = 0;
	int day = player.GetDate().DaysSinceEpoch();
	for(auto &[outfit, count] : player.Cargo().Outfits())
	{
		if(sellMinables != static_cast<bool>(outfit->Get("minable")))
			continue;
		if(!count)
			continue;
		int64_t value = player.FleetDepreciation().Value(outfit, day, count);
		profit += value;
		tonsSold += static_cast<int>(count * outfit->Mass());
		// Store a description of the count & item, followed by its value.
		outfitValue.push_back({{}, count, value});
		if(sellMinables)
			outfitValue.back().name = Format::Replace(
				TN("<count> unit of <outfit>", "<count> units of <outfit>", count),
				{{"count", Format::Number(count)}, {"outfit", outfit->DisplayName()}});
		else if(count == 1)
			outfitValue.back().name = outfit->DisplayName();
		else
			outfitValue.back().name = Format::Replace(T("<count> <outfits>"),
				{{"count", Format::Number(count)}, {"outfits", outfit->PluralName()}});
	}
	if(outfitValue.size() == 1)
		return Format::Replace(T("Sell <item> for <amount>?"),
			{{"item", outfitValue[0].name}, {"amount", Format::CreditString(profit)}});
	std::ostringstream out;
	out << Format::Replace(T("Sell <cargo> for <amount>?\n"),
		{{"cargo", Format::CargoString(tonsSold, sellMinables ? T("special commodities") : T("outfits"))},
		{"amount", Format::CreditString(profit)}});

	// Sort by decreasing value.
	sort(outfitValue.begin(), outfitValue.end(), [](const OutfitInfo &left, const OutfitInfo &right)
	{
		return right.value < left.value;
	});
	const size_t toDisplay = min<int>(SELL_OUTFITS_DISPLAY_LIMIT, outfitValue.size());
	for(size_t i = 0; i < toDisplay; ++i)
		out << outfitValue[i].name << endl;
	if(outfitValue.size() > SELL_OUTFITS_DISPLAY_LIMIT)
	{
		int64_t count = 0;
		for(size_t i = SELL_OUTFITS_DISPLAY_LIMIT; i < outfitValue.size(); ++i)
			count += outfitValue[i].count;
		if(sellMinables)
			out << Format::Replace(T("and <amount> more."), {{"amount", Format::MassString(count)}});
		else
			out << Format::Replace(T("and <count> more."), {{"count", Format::Number(count)}});
	}
	return out.str();
}



void TradingPanel::StoreOutfitsFromCargo() const
{
	CargoHold &cargo = player.Cargo();
	CargoHold &storage = player.Storage();
	for(const auto &[outfit, count] : cargo.Outfits())
	{
		if(!count || outfit->GetPrecise("minable"))
			continue;
		storage.Add(outfit, count);
		cargo.Remove(outfit, count);
	}
}
