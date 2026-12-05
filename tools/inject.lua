-- Feeds S10_INJECT into the AVP host receive queue at S10_INJECT_AT seconds, as if the host had sent it.
-- "\e" = ESC, "\r" = CR, "\n" = LF. Characters go in a few at a time so the queue never fills.
local avp = manager.machine.devices[":avp"]
local mem = avp.spaces["program"]
local at = tonumber(os.getenv("S10_INJECT_AT") or "15")
local s = os.getenv("S10_INJECT") or ""
s = s:gsub("\\e", "\27"):gsub("\\r", "\r"):gsub("\\n", "\n")
local pos = 1
s10_inj = emu.add_machine_frame_notifier(function()
	if pos > #s or manager.machine.time:as_double() < at then return end
	for _ = 1, 8 do
		if pos > #s then break end
		local count = mem:read_u8(0xf6cb)
		if count >= 0xf0 then break end
		local idx = (mem:read_u8(0xf6cc) + 1) % 0xfd
		mem:write_u8(0xf6ce + idx, s:byte(pos))
		mem:write_u8(0xf6cc, idx)
		mem:write_u8(0xf6cb, count + 1)
		pos = pos + 1
	end
end)
