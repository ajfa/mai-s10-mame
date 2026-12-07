-- Tries keyboard codes as a prefix: for each code in S10_SCAN (hex, comma separated), from S10_SCAN_AT
-- every S10_SCAN_GAP seconds, puts the code and then S10_SCAN_NEXT (hex, default 35 = "5") into the
-- AVP keyboard queue, and logs the status line and the last screen row before and after to keyscan.txt.
local avp = manager.machine.devices[":avp"]
local mem = avp.spaces["program"]
local iosp = avp.spaces["io"]
local vdt = 0
s10_ks_vdt = iosp:install_write_tap(0xf0, 0xf1, "ksvdt", function(offset, data, mask)
	if offset == 0xf0 then vdt = (vdt & 0xff00) | (data & 0xff) else vdt = (vdt & 0x00ff) | ((data & 0xff) << 8) end
end)
local function rd16(a) return mem:read_u8(a & 0xffff) | (mem:read_u8((a + 1) & 0xffff) << 8) end
local function text(la, skip)
	local s = {}
	for i = skip, 239 do
		local b = mem:read_u8((la + i) & 0xffff)
		if b == 0xc0 then break end
		if b < 0xa0 then
			local c = b & 0x7f
			s[#s + 1] = (c >= 0x20 and c < 0x7f) and string.char(c) or "."
		end
	end
	return table.concat(s)
end
local function status() return text(rd16(vdt + 2), 5) end
local function row(r) return text(rd16(vdt + 4 + 4 * r), 3) end
local function push(code)
	local count = mem:read_u8(0xfcd1)
	if count >= 0x10 then return false end
	local idx = (mem:read_u8(0xfcd2) + 1) & 0x0f
	mem:write_u8(0xfcd4 + idx, code)
	mem:write_u8(0xfcd2, idx)
	mem:write_u8(0xfcd1, count + 1)
	return true
end
local codes = {}
for h in string.gmatch(os.getenv("S10_SCAN") or "", "[^,]+") do codes[#codes + 1] = tonumber(h, 16) end
local nextc = tonumber(os.getenv("S10_SCAN_NEXT") or "35", 16)
local at = tonumber(os.getenv("S10_SCAN_AT") or "30")
local gap = tonumber(os.getenv("S10_SCAN_GAP") or "2")
local f = io.open("keyscan.txt", "w")
local i, phase, before = 1, 0, ""
s10_ks = emu.add_machine_frame_notifier(function()
	if i > #codes then return end
	local t = manager.machine.time:as_double()
	local t0 = at + (i - 1) * gap
	if phase == 0 and t >= t0 then
		before = status() .. " | " .. row(22) .. " | " .. row(23)
		push(codes[i]); phase = 1
	elseif phase == 1 and t >= t0 + 0.3 then
		if nextc >= 0 then push(nextc) end
		phase = 2
	elseif phase == 2 and t >= t0 + gap * 0.8 then
		local after = status() .. " | " .. row(22) .. " | " .. row(23)
		f:write(string.format("%02x %s\n   before: %s\n   after:  %s\n", codes[i], before == after and "same" or "CHANGED", before, after))
		f:flush()
		i = i + 1; phase = 0
	end
end)
