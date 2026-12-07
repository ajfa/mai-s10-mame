-- At S10_BLANK_AT seconds replaces the floppy in drive S10_BLANK_DRIVE (0 or 1) with a new,
-- unformatted image created by MAME at S10_BLANK_FILE (the extension picks the format), or with
-- S10_BLANK_LOAD set loads that existing image instead.
local at = tonumber(os.getenv("S10_BLANK_AT") or "60")
local drive = os.getenv("S10_BLANK_DRIVE") or "0"
local file = os.getenv("S10_BLANK_FILE") or "blank.imd"
local done = false
s10_bf = emu.add_machine_frame_notifier(function()
	if done or manager.machine.time:as_double() < at then return end
	done = true
	local img = manager.machine.images[":fdc:" .. drive .. ":525qd"]
	img:unload()
	local err, what
	if os.getenv("S10_BLANK_LOAD") then err, what = img:load(file), "load" else err, what = img:create(file), "create" end
	print(string.format("blankflop: drive %s %s %s -> %s", drive, what, file, tostring(err)))
end)
