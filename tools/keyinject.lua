-- Puts raw keyboard codes S10_KCODES (hex, comma separated) into the AVP keyboard queue (count FCD1,
-- head FCD2, data FCD4), one every S10_KC_GAP seconds from S10_KC_AT, and logs when each went in.
local avp = manager.machine.devices[":avp"]
local mem = avp.spaces["program"]
local at = tonumber(os.getenv("S10_KC_AT") or "18")
local gap = tonumber(os.getenv("S10_KC_GAP") or "0.5")
local codes = {}
for h in string.gmatch(os.getenv("S10_KCODES") or "", "[^,]+") do codes[#codes + 1] = tonumber(h, 16) end
local f = io.open("keyinject.txt", "w")
local n = 1
s10_ki = emu.add_machine_frame_notifier(function()
	local t = manager.machine.time:as_double()
	if n > #codes or t < at + (n - 1) * gap then return end
	local count = mem:read_u8(0xfcd1)
	if count >= 0x10 then return end
	local idx = (mem:read_u8(0xfcd2) + 1) & 0x0f
	mem:write_u8(0xfcd4 + idx, codes[n])
	mem:write_u8(0xfcd2, idx)
	mem:write_u8(0xfcd1, count + 1)
	f:write(string.format("%s key %02x\n", tostring(manager.machine.time), codes[n])); f:flush()
	n = n + 1
end)
