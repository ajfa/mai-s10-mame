-- At S10_AS_AT seconds dumps AFC memory to afcsnap.bin and the CTC/CPU state to afcsnap.txt;
-- then logs the AFC PC every S10_AS_STEP seconds (default 0.05) S10_AS_N times.
local at = tonumber(os.getenv("S10_AS_AT") or "60")
local step = tonumber(os.getenv("S10_AS_STEP") or "0.05")
local n = tonumber(os.getenv("S10_AS_N") or "20")
local afc = manager.machine.devices[":afc"]
local f = io.open("afcsnap.txt", "w")
local done, cnt, nextt = false, 0, at
s10_as = emu.add_machine_frame_notifier(function()
	local t = manager.machine.time:as_double()
	if t < nextt or cnt >= n then return end
	local s = afc.state
	if not done then
		done = true
		local sp = afc.spaces["program"]
		local b = {}
		for a = 0, 0xffff do b[#b + 1] = string.char(sp:read_u8(a)) end
		local g = io.open("afcsnap.bin", "wb"); g:write(table.concat(b)); g:close()
	end
	f:write(string.format("t=%.3f pc=%04x sp=%04x af=%04x bc=%04x de=%04x hl=%04x iff1=%s i=%02x im=%s\n", t,
		s["PC"].value, s["SP"].value, s["AF"].value, s["BC"].value, s["DE"].value, s["HL"].value,
		tostring(s["IFF1"] and s["IFF1"].value), s["I"].value, tostring(s["IM"] and s["IM"].value)))
	f:flush()
	cnt = cnt + 1
	nextt = t + step
end)
