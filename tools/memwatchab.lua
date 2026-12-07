-- Logs AVP bytes FFA5-FFAD every S10_MW_STEP seconds from S10_MW_AT, S10_MW_N times, to memwatchab.txt.
local mem = manager.machine.devices[":avp"].spaces["program"]
local at = tonumber(os.getenv("S10_MW_AT") or "24")
local step = tonumber(os.getenv("S10_MW_STEP") or "0.5")
local n = tonumber(os.getenv("S10_MW_N") or "20")
local f = io.open("memwatchab.txt", "w")
local i, nextt = 0, at
s10_mwab = emu.add_machine_frame_notifier(function()
	local t = manager.machine.time:as_double()
	if i >= n or t < nextt then return end
	local s = {}
	for a = 0xffa5, 0xffad do s[#s + 1] = string.format("%02x", mem:read_u8(a)) end
	f:write(string.format("t=%.2f FFA5..FFAD: %s\n", t, table.concat(s, " "))); f:flush()
	i = i + 1; nextt = t + step
end)
