-- Presses keys as physical key down/up through their input fields (not the natural keyboard).
-- S10_PRESS = "ROW5:0020,ROW7:0020+ROW5:0100" (port:mask, in order; "+" holds keys together, the first
-- one down first and up last), from S10_PRESS_AT seconds, each held S10_PRESS_HOLD seconds
-- (default 0.12) with the same gap. Logs to padpress.txt.
local list = {}
for item in string.gmatch(os.getenv("S10_PRESS") or "", "[^,]+") do
	local keys = {}
	for port, mask in string.gmatch(item, "(%w+):(%x+)") do keys[#keys + 1] = { port = ":" .. port, mask = tonumber(mask, 16) } end
	list[#list + 1] = keys
end
local at = tonumber(os.getenv("S10_PRESS_AT") or "30")
local hold = tonumber(os.getenv("S10_PRESS_HOLD") or "0.12")
local f = io.open("padpress.txt", "w")
local function field(p, mask)
	for _, fl in pairs(manager.machine.ioport.ports[p].fields) do
		if fl.mask == mask then return fl end
	end
end
local i, step, nextt = 1, 0, at
s10_pp = emu.add_machine_frame_notifier(function()
	local t = manager.machine.time:as_double()
	if i > #list or t < nextt then return end
	local keys = list[i]
	local n = #keys
	if step < n then
		local k = keys[step + 1]
		local fl = field(k.port, k.mask)
		fl:set_value(1)
		f:write(string.format("%.3f down %s %s\n", t, k.port, fl.name)); f:flush()
	else
		local k = keys[2 * n - step]
		field(k.port, k.mask):clear_value()
		f:write(string.format("%.3f up %s\n", t, k.port)); f:flush()
	end
	step = step + 1
	if step == 2 * n then step = 0; i = i + 1 end
	nextt = t + hold
end)
