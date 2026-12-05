-- Decodes the AVP video display table (VDT) as text, at exit and every S10_EVERY seconds.
-- VDT: 2 bytes, status line address, then 4 byte rows (line address, raster ctl, chargen ctl).
-- Line: cursor, font, attribute, data..., C0. Status line: 2 more bytes in front.
local out = os.getenv("S10_SCREEN") or "screen.txt"
local every = tonumber(os.getenv("S10_EVERY") or "0")
local raw_on = os.getenv("S10_RAW")
local avp = manager.machine.devices[":avp"]
local mem = avp.spaces["program"]
local iosp = avp.spaces["io"]
local vdt = 0
local function rd16(a) return mem:read_u8(a & 0xffff) | (mem:read_u8((a + 1) & 0xffff) << 8) end
s10_vdt_tap = iosp:install_write_tap(0xf0, 0xf1, "vdt", function(offset, data, mask)
	if offset == 0xf0 then vdt = (vdt & 0xff00) | (data & 0xff) else vdt = (vdt & 0x00ff) | ((data & 0xff) << 8) end
end)
local function line(la, skip)
	local s, raw = {}, {}
	for i = 0, 239 do
		local b = mem:read_u8((la + i) & 0xffff)
		raw[#raw + 1] = string.format("%02x", b)
		if i >= skip then
			if b == 0xc0 then break end
			if b < 0xa0 then
				local c = b & 0x7f
				s[#s + 1] = (c >= 0x20 and c < 0x7f) and string.char(c) or "."
			end
		end
	end
	return table.concat(s), table.concat(raw, " ", 1, math.min(#raw, tonumber(os.getenv("S10_RAWN") or "12")))
end
local function dump(tag)
	local f = io.open(out, "a")
	local function pc(t) return manager.machine.devices[t].state["PC"].value end
	f:write(string.format("=== %s t=%s vdt=%04x avp_pc=%04x afc_pc=%04x\n", tag, tostring(manager.machine.time), vdt, pc(":avp"), pc(":afc")))
	for r = 0, 23 do
		local e = vdt + 4 + 4 * r
		local txt, raw = line(rd16(e), 3)
		if raw_on then
			f:write(string.format("%02d %04x %02x %02x |%s| [%s]\n", r, rd16(e), mem:read_u8(e + 2), mem:read_u8(e + 3), txt, raw))
		else
			f:write(string.format("|%s|\n", txt))
		end
	end
	local st = line(rd16(vdt + 2), 5)
	f:write(string.format("|%s| (status)\n", st))
	f:close()
end
local last = 0
s10_frame_sub = emu.add_machine_frame_notifier(function()
	if every > 0 then
		local t = manager.machine.time:as_double()
		if t - last >= every then last = t; dump("frame") end
	end
end)
s10_stop_sub = emu.add_machine_stop_notifier(function() dump("stop") end)
