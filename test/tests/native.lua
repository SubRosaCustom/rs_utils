return function()
	local native = require("librosaserver_src_integration")
	assert(native == srcIntegrationNative)

	for _, name in ipairs({
		"loadITM",
		"loadIT3",
		"loadSBV",
		"clearCustomVehicleTypeSlots",
		"setupVehicleTypeNew",
		"setupObjectTypeWeight",
		"randomToken",
		"sendPacket",
		"drainSrcPackets",
		"currentPacketEndpoint",
	}) do
		assert(type(native[name]) == "function", name)
	end

	assert(itemTypes.getCount() >= 46)
	assert(#itemTypes == itemTypes.getCount())
	assert(#itemTypes.getAll() == itemTypes.getCount())
	assert(itemTypes[0])
	assert(not pcall(function()
		return itemTypes[256]
	end))
	-- every lookup must yield rosaserver's own usertype, whichever compiler built either side
	local stock_item = itemTypes[9]
	assert(stock_item.index == 9 and type(stock_item.name) == "string" and stock_item.leftHandPos)
	assert(itemTypes.getAll()[10].index == 9)
	assert(itemTypes.getByName(stock_item.name) == stock_item)
	assert(itemTypes.getByName("missing item type") == nil)

	assert(vehicleTypes.getCount() >= 17)
	assert(#vehicleTypes == vehicleTypes.getCount())
	assert(#vehicleTypes.getAll() == vehicleTypes.getCount())
	assert(vehicleTypes[0])
	assert(not pcall(function()
		return vehicleTypes[128]
	end))
	local stock_vehicle = vehicleTypes[1]
	assert(stock_vehicle.index == 1 and type(stock_vehicle.name) == "string")
	assert(vehicleTypes.getAll()[2].index == 1)
	assert(vehicleTypes.getByName(stock_vehicle.name) == stock_vehicle)

	-- a custom slot only needs a mass to be listed; memory.getAddressOf* is rosaserver
	-- type-checked, so it rejects any object rosaserver did not push itself
	local function check_custom_slot(types, slot, get_address, mass_offset, clear)
		local base_address = get_address(types[0])
		local custom_address = base_address + (get_address(types[1]) - base_address) * slot
		local count = types.getCount()
		memory.writeFloat(custom_address + mass_offset, 1)
		local custom_type = types[slot]
		assert(custom_type.index == slot)
		assert(get_address(custom_type) == custom_address)
		assert(#types == count + 1)
		local listed = false
		for _, listed_type in ipairs(types.getAll()) do
			listed = listed or listed_type == custom_type
		end
		assert(listed)
		clear()
		assert(not pcall(function()
			return types[slot]
		end))
	end

	check_custom_slot(itemTypes, 46, memory.getAddress, 0x08, native.clearCustomItemTypeSlots)
	check_custom_slot(vehicleTypes, 17, memory.getAddress, 0x38, native.clearCustomVehicleTypeSlots)

	local tokens = {}
	for _ = 1, 16 do
		local token = native.randomToken()
		assert(token:match("^[0-9a-f]+$") and #token == 32)
		assert(not tokens[token])
		tokens[token] = true
	end

	assert(not pcall(native.loadITM, -1, "data/watermelon.itm"))
	assert(not pcall(native.loadIT3, 256, "data/item/tabletest2.it3"))
	assert(not pcall(native.loadSBV, 128, "park5"))
	assert(not pcall(native.setupVehicleTypeNew, 128, 0, 1, 1))
	assert(not pcall(native.setupObjectTypeWeight, 128))
end
