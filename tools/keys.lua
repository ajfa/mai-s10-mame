-- Posts S10_KEYS through the natural keyboard at S10_KEYS_AT seconds ("|" = Enter),
-- and S10_KEYS2..14 at S10_KEYS2_AT..S10_KEYS14_AT if set. Coded keys such as {F1} are accepted (post_coded).
local batches = {}
for _, n in ipairs({ "", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14" }) do
	local keys = os.getenv("S10_KEYS" .. n)
	if keys then
		batches[#batches + 1] = { at = tonumber(os.getenv("S10_KEYS" .. n .. "_AT") or "15"), keys = string.gsub(keys, "|", string.char(13)) }
	end
end
s10_keys_sub = emu.add_machine_frame_notifier(function()
	local t = manager.machine.time:as_double()
	for _, b in ipairs(batches) do
		if not b.done and t >= b.at then
			b.done = true
			manager.machine.natkeyboard:post_coded(b.keys)
		end
	end
end)
