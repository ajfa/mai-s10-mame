// license:BSD-3-Clause
// copyright-holders:ajfa
/***************************************************************************

MAI Basic Four System S/10 (Office Display Terminal with floppy controller)

Two Z80s, 4.608 MHz each (18.432 MHz / 4):
- AVP (terminal board): display, keyboard, serial ports. The boot ROM only
  waits for the floppy board to download a terminal personality (.TRM).
- AFC (floppy controller board): FD1793, two 5.25" DS 96 tpi drives, runs
  CP/M or BB/M.

The boards talk through a "32-bit port" (2 x LS670 per direction, 4 bytes).
Writing the last byte of a block or reading the last byte triggers a CTC
channel on the other board.

Optional 10 MB hard disk (service manual section VII): an interface board
that plugs into the AFC Z80 socket puts a Z80 PIO at 80-83 in front of a
Xebec S1410 type SASI controller. It is fitted here only when a hard disk
image is mounted (-hard: raw 256 byte sectors, or a CHD with 256 byte
sectors). The controller only reaches cylinders x heads x 32 sectors of the
parameters the host sends (power-up default 153 x 4). The MAI hard disk
formatter (84005, HDDFMT disk) and BB/M 9.3D send 321 x 4: 41088 sectors,
10518528 bytes. Cylinders 0-5 hold the formatter's fault map and diagnostic
area; BB/M 9.3D starts its discs at sector 300h (cylinder 6).

Display: table driven. The AVP writes the address of a video display table
(VDT) to ports F0/F1 every frame. VDT: status line address, then 4 bytes per
row (line address, raster control, chargen control). Line: cursor, font,
attribute, data..., C0 = end of line.

***************************************************************************/

#include "emu.h"

#include "cpu/z80/z80.h"
#include "imagedev/floppy.h"
#include "imagedev/harddriv.h"
#include "machine/clock.h"
#include "machine/i8251.h"
#include "machine/nvram.h"
#include "machine/wd_fdc.h"
#include "machine/z80ctc.h"
#include "machine/z80daisy.h"
#include "machine/z80sio.h"
#include "sound/beep.h"

#include "emupal.h"
#include "multibyte.h"
#include "screen.h"
#include "speaker.h"

#define LOG_PORT  (1U << 1)
#define LOG_IO    (1U << 2)
#define LOG_FONT  (1U << 3)

#define VERBOSE (LOG_IO | LOG_FONT)
#include "logmacro.h"


namespace {

class s10_state : public driver_device
{
public:
	s10_state(const machine_config &mconfig, device_type type, const char *tag)
		: driver_device(mconfig, type, tag)
		, m_avp(*this, "avp")
		, m_afc(*this, "afc")
		, m_vctc(*this, "vctc")
		, m_pctc(*this, "pctc")
		, m_fctc(*this, "fctc")
		, m_dart(*this, "dart")
		, m_kbd(*this, "kbd")
		, m_fdc(*this, "fdc")
		, m_floppy(*this, "fdc:%u", 0U)
		, m_hdd(*this, "hdd")
		, m_screen(*this, "screen")
		, m_palette(*this, "palette")
		, m_beep(*this, "beep")
		, m_avp_ram(*this, "avp_ram")
		, m_afc_ram(*this, "afc_ram")
		, m_avp_rom(*this, "avp")
		, m_afc_rom(*this, "afc")
		, m_keys(*this, "ROW%u", 0U)
		, m_kbtype(*this, "KBTYPE")
	{ }

	void s10(machine_config &config) ATTR_COLD;

private:
	virtual void machine_start() override ATTR_COLD;
	virtual void machine_reset() override ATTR_COLD;

	void avp_mem(address_map &map) ATTR_COLD;
	void avp_io(address_map &map) ATTR_COLD;
	void afc_mem(address_map &map) ATTR_COLD;
	void afc_io(address_map &map) ATTR_COLD;

	u8 avp_rom_r(offs_t offset);
	u8 afc_rom_r(offs_t offset);

	u8 avp_port_r(offs_t offset);
	void avp_port_w(offs_t offset, u8 data);
	u8 afc_port_r(offs_t offset);
	void afc_port_w(offs_t offset, u8 data);

	void avp_ctl_w(offs_t offset, u8 data);
	void avp_dma_w(offs_t offset, u8 data);
	void nvr_default(nvram_device &nvram, void *base, size_t size);
	u8 avp_nvr_r(offs_t offset);
	void avp_nvr_w(offs_t offset, u8 data);
	void avp_blink_w(offs_t offset, u8 data);
	u8 avp_unk_r(offs_t offset);
	void avp_unk_w(offs_t offset, u8 data);

	u8 afc_fdc_status_r();
	void afc_latch_w(u8 data);
	u8 afc_rom_off_r();
	void afc_rom_off_w(u8 data);

	std::error_condition hdd_load(device_image_interface &image);
	u8 hd_r(offs_t offset);
	void hd_w(offs_t offset, u8 data);
	void sasi_command();
	void sasi_end(u8 sense);
	bool sasi_sector(bool write);
	void sasi_set_params(u8 const *p);
	bool sasi_format_track(u32 track, bool bad);
	u32 sasi_interleave() const { return TRK_FORMATTED | std::max<u32>(m_sasi_cmd[4] & 0x1f, 1) << TRK_IL_SHIFT; }
	u8 sasi_assign_alternate();
	u8 *sasi_xfer() { u8 const op = m_sasi_cmd[0]; return (op == 0x03 || op == 0x0c || op == 0x0d || op == 0x0e || op == 0xe7) ? m_sasi_aux : m_sasi_buf; }
	static u32 sasi_ecc(u8 const *data);
	int sasi_ecc_slot(u32 lba) const;
	void sasi_ecc_set(u32 lba, bool bad, u32 ecc);
	u8 sasi_ecc_check(u32 lba);

	void kbd_push(u8 code);
	TIMER_CALLBACK_MEMBER(kbd_scan);
	TIMER_CALLBACK_MEMBER(kbd_bit);

	void fdc_intrq_w(int state);
	void fdc_drq_w(int state);
	void vblank_w(int state);
	void dma_frame();

	void draw_line(bitmap_ind16 &bitmap, const rectangle &cliprect, u16 la, int y, int scans, int first, bool dbl);
	u32 screen_update(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect);

	static constexpr int MAIN_SCANS = 13 + 23 * 12;

	static void pulse(z80ctc_device &ctc, int ch);

	required_device<z80_device> m_avp;
	required_device<z80_device> m_afc;
	required_device<z80ctc_device> m_vctc;
	required_device<z80ctc_device> m_pctc;
	required_device<z80ctc_device> m_fctc;
	required_device<z80dart_device> m_dart;
	required_device<i8251_device> m_kbd;
	required_device<fd1793_device> m_fdc;
	required_device_array<floppy_connector, 2> m_floppy;
	required_device<harddisk_image_device> m_hdd;
	required_device<screen_device> m_screen;
	required_device<palette_device> m_palette;
	required_device<beep_device> m_beep;
	required_shared_ptr<u8> m_avp_ram;
	required_shared_ptr<u8> m_afc_ram;
	required_region_ptr<u8> m_avp_rom;
	required_region_ptr<u8> m_afc_rom;
	required_ioport_array<8> m_keys;
	required_ioport m_kbtype;
	emu_timer *m_kbd_scan_timer = nullptr;
	emu_timer *m_kbd_bit_timer = nullptr;

	bool m_avp_rom_en = true;
	bool m_afc_rom_en = true;
	u8 m_to_avp[4]{};
	u8 m_to_afc[4]{};
	u16 m_vdt = 0;
	u8 m_ctl = 0;
	u8 m_blink = 0;
	u8 m_nvr[64]{};
	u8 m_nvr_addr = 0;
	u8 m_nvr_mode = 3;
	u8 m_nvr_data = 0;
	u8 m_latch = 0;
	bool m_fdc_irq = false;
	bool m_fdc_drq = false;
	u8 m_font[256 * 16]{};
	u16 m_key_state[8]{};
	int m_rpt_key = -1;
	int m_rpt_count = 0;
	u8 m_kbd_fifo[16]{};
	u8 m_kbd_head = 0;
	u8 m_kbd_count = 0;
	u16 m_kbd_frame = 0;
	u8 m_kbd_bits = 0;

	enum { SASI_FREE, SASI_COMMAND, SASI_DATA_OUT, SASI_DATA_IN, SASI_STATUS, SASI_MESSAGE };
	u32 m_hd_sectors = 0;
	u8 m_pio_a = 0;
	u8 m_pio_b = 0;
	u8 m_sasi_phase = SASI_FREE;
	u8 m_sasi_cmd[6]{};
	u8 m_sasi_buf[260]{};       // the controller's sector buffer (+ 4 ECC bytes for read and write long)
	u8 m_sasi_pending = 0;      // error to report when the transfer ends (18: corrected data)
	u8 m_sasi_burst = 0;        // ECC burst length of the last correction
	static constexpr unsigned ECC_SLOTS = 16;
	u32 m_ecc_lba[ECC_SLOTS]{}; // sectors written long with ECC bytes that do not match their data
	u32 m_ecc_val[ECC_SLOTS]{};
	u8 m_ecc_used[ECC_SLOTS]{};
	std::unique_ptr<u32[]> m_ecc_syn; // syndrome of each of the 2080 bits of a sector
	u8 m_sasi_aux[8]{};         // sense, drive parameters, alternate track, ECC length
	u8 m_sasi_params[8]{};
	u32 m_sasi_limit = 0;       // sectors reachable with the current parameters
	std::vector<u32> m_sasi_trk = std::vector<u32>(0x10000); // per 32 sector track: TRK_* flags, alternate track
	enum : u32 { TRK_BAD = 1U << 16, TRK_ALT = 1U << 17, TRK_MAPPED = 1U << 18, TRK_FORMATTED = 1U << 19, TRK_IL_SHIFT = 20 };
	static constexpr u8 SASI_DEFAULT_PARAMS[8] = { 0x00, 0x99, 0x04, 0x00, 0x80, 0x00, 0x40, 0x0b }; // 153 x 4
	u16 m_sasi_pos = 0;
	u16 m_sasi_len = 0;
	u32 m_sasi_lba = 0;
	u16 m_sasi_blocks = 0;
	u8 m_sasi_status = 0;
	u8 m_sasi_sense = 0;
	attotime m_sasi_done;       // REQ stays low until the command has run
};


void s10_state::pulse(z80ctc_device &ctc, int ch)
{
	switch (ch)
	{
	case 0: ctc.trg0(1); ctc.trg0(0); break;
	case 1: ctc.trg1(1); ctc.trg1(0); break;
	case 2: ctc.trg2(1); ctc.trg2(0); break;
	case 3: ctc.trg3(1); ctc.trg3(0); break;
	}
}


// AVP side

u8 s10_state::avp_rom_r(offs_t offset)
{
	return m_avp_rom_en ? m_avp_rom[offset] : m_avp_ram[offset];
}

u8 s10_state::avp_port_r(offs_t offset)
{
	u8 data = m_to_avp[offset];
	if (!machine().side_effects_disabled())
	{
		LOGMASKED(LOG_PORT, "%s: AVP read port %d = %02x\n", machine().describe_context(), offset, data);
		if (offset == 3)
			pulse(*m_fctc, 3);
	}
	return data;
}

void s10_state::avp_port_w(offs_t offset, u8 data)
{
	LOGMASKED(LOG_PORT, "%s: AVP write port %d = %02x\n", machine().describe_context(), offset, data);
	m_to_afc[offset] = data;
	if (offset == 3)
		pulse(*m_fctc, 2);
}

void s10_state::avp_ctl_w(offs_t offset, u8 data)
{
	if (data != m_ctl)
		LOGMASKED(LOG_IO, "%s: AVP control latch = %02x\n", machine().describe_context(), data);
	m_ctl = data;
	m_beep->set_state(BIT(data, 5)); // the terminal holds the bell bit for its duration
}

void s10_state::avp_dma_w(offs_t offset, u8 data)
{
	switch (offset)
	{
	case 0: m_vdt = (m_vdt & 0xff00) | data; break;
	case 1: m_vdt = (m_vdt & 0x00ff) | (data << 8); break;
	default: LOGMASKED(LOG_IO, "%s: AVP DMA %d = %02x\n", machine().describe_context(), offset, data); break;
	}
}

// 64 x 8 MNOS NVR, as the personality drives it: F4 = mode (bits 7-6:
// 01 read, 10 erase, 00 write, 11 standby) and cell, F5 = data to write,
// F6 = data read, F7 = clock.
// The CP/M personality's own defaults (what it writes to a blank NVR), with
// byte 32 bit 6 set: Line instead of Local, so the terminal talks to the
// floppy board from the first boot. Bytes add up to 0.
void s10_state::nvr_default(nvram_device &nvram, void *base, size_t size)
{
	static const u8 image[64] =
	{
	0x01, 0xe1, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
	0x20, 0x20, 0x20, 0x20, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x80, 0x80, 0x80, 0x80,
	0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x25, 0xa8, 0x01, 0x03, 0x00,
	0x04, 0x8f, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1a,
	};
	memcpy(base, image, std::min(size, sizeof(image)));
}

u8 s10_state::avp_nvr_r(offs_t offset)
{
	return (m_nvr_mode == 1) ? m_nvr[m_nvr_addr] : 0xff;
}

void s10_state::avp_nvr_w(offs_t offset, u8 data)
{
	switch (offset)
	{
	case 0:
		m_nvr_mode = data >> 6;
		m_nvr_addr = data & 0x3f;
		if (m_nvr_mode == 2)
			m_nvr[m_nvr_addr] = 0;
		else if (m_nvr_mode == 0)
			m_nvr[m_nvr_addr] = m_nvr_data;
		break;
	case 1:
		m_nvr_data = data;
		break;
	default:
		break;
	}
}

void s10_state::avp_blink_w(offs_t offset, u8 data)
{
	if (BIT(data, 2) && m_avp_rom_en)
		LOGMASKED(LOG_IO, "%s: AVP boot ROM off\n", machine().describe_context());
	m_avp_rom_en = !BIT(data, 2);
	m_blink = data;
}

u8 s10_state::avp_unk_r(offs_t offset)
{
	if (!machine().side_effects_disabled())
		LOGMASKED(LOG_IO, "%s: AVP unknown read %02x\n", machine().describe_context(), offset);
	return 0xff;
}

void s10_state::avp_unk_w(offs_t offset, u8 data)
{
	LOGMASKED(LOG_IO, "%s: AVP unknown write %02x = %02x\n", machine().describe_context(), offset, data);
}

void s10_state::vblank_w(int state)
{
	if (state)
		dma_frame();
	m_vctc->trg3(state);
}

// VDT as programmed through F0/F1: 2 bytes, status line address, then 4 byte
// row entries (line address, raster control, chargen control). Lines start
// with cursor, font and attribute bytes; the status line has raster and
// chargen control in front of those.
// Font load: an entry whose chargen control has bit 6 set points to a line
// whose data byte is the first character code (bit 7 set for codes below 20)
// and whose font byte selects the half (bit 2); the next table entry points to
// the glyphs after the 3 byte line header: 12 rows, then 4 bytes of padding.
void s10_state::dma_frame()
{
	auto rd = [this] (u16 a) { return m_avp_ram[a]; };
	auto rd16 = [&rd] (u16 a) { return u16(rd(a) | (rd(a + 1) << 8)); };

	for (int i = 0; i < 31; i++)
	{
		u16 const e = m_vdt + 4 + 4 * i;
		u16 const la = rd16(e);
		if (!BIT(rd(e + 3), 6))
			continue;
		u8 const font = rd(la + 1);
		u16 const ga = rd16(e + 4) + 3;
		u8 const first = rd(la + 3) & 0x7f;
		int const bank = BIT(font, 2) ? 0x80 : 0;
		LOGMASKED(LOG_FONT, "font load %02x bank %02x from %04x (vdt %04x row %d)\n", first, bank, ga, m_vdt, i);
		for (int c = 0; c < 16; c++)
			for (int r = 0; r < 12; r++)
				m_font[(bank | ((first + c) & 0x7f)) * 16 + r] = rd(ga + c * 16 + r);
		i++;
	}
}


// Keyboard (high level): sends the S/10 keyboard codes serially, 8 bits odd
// parity at about 590 baud, to the 8251. The codes are the ones Armin Diehl
// captured on the line of a real keyboard (German, P/N 081972): each key
// sends one code for alone, Shift, CTRL and FUNCTION; Shift, CTRL and
// FUNCTION also send their own codes when pressed and released (8E/8D, 8C/8B,
// 85/84), Caps Lock 88/8A, and a held key repeats with 86. FUNCTION with the
// top row sends D0-DE, the functions printed on the key fronts (FUNCTION+5 is
// the status line); the terminal program also looks the keypad, cursor and
// CTRL+S up in its FUNCTION table while its flag is set. With both CTRL and
// FUNCTION held the CTRL code is sent (FUNCTION+CTRL+S saves the setup).
// I-IV end a BB/M input with CTL 1-4. FUNCTION with F1-F4 gives them too, for
// want of PC keys: the terminal program drops them while its FUNCTION flag is
// set, so FUNCTION is released and pressed again around the code (with Shift
// also held the PF key goes out as it is).
// The 1982 terminal program on the BB/M 9.2A disk is for an older keyboard:
// per its tables I-IV are A8/AA/AC/AE, the cursor keys EA/E8/EC/EE, there are
// no Shift and CTRL codes and FUNCTION does not change the top row.

struct s10_key { u8 normal, shifted, ctrl, func; };

#define KL(c)   { c, u8(c - 0x20), u8(c & 0x1f), c }
#define KS(c)   { c, c, c, c }

const s10_key s10_keymap[7][16] =
{
	{ {'1','!',0xc1,0xd1}, {'2','@',0xc2,0xd2}, {'3','#',0xc3,0xd3}, {'4','$',0xc4,0xd4},
	  {'5','%',0xc5,0xd5}, {'6','^',0xc6,0xd6}, {'7','&',0xc7,0xd7}, {'8','*',0xc8,0xd8},
	  {'9','(',0xc9,0xd9}, {'0',')',0xc0,0xda}, {'-','_',0xcc,0xdb}, {'=','+','=',0xdc},
	  {'`','~','`',0xd0}, {0x08,0xf1,0xf1,0x08}, {0x09,0x8f,0xbb,0x09}, {0x1b,0x82,0x81,0xde} },
	{ KL('q'), KL('w'), KL('e'), KL('r'), KL('t'), KL('y'), KL('u'), KL('i'),
	  KL('o'), KL('p'), {'[','{',0x1b,'['}, {']','}',0x1d,']'}, {0x5c,'|',0x1c,0x5c},
	  {0x0d,0xcd,0xcd,0x0d}, {'<','>',0xf4,0xdd}, {0,0,0,0} },
	{ KL('a'), KL('s'), KL('d'), KL('f'), KL('g'), KL('h'), KL('j'), KL('k'),
	  KL('l'), {';',':',';',';'}, {0x27,0x22,0x27,0x27}, KS(' '), {0,0,0,0}, {0,0,0,0}, {0,0,0,0}, {0,0,0,0} },
	{ KL('z'), KL('x'), KL('c'), KL('v'), KL('b'), KL('n'), KL('m'), {',','<',0xca,','},
	  {'.','>',0xcb,'.'}, {'/','?','/','/'}, {0,0,0,0}, {0,0,0,0}, {0,0,0,0}, {0,0,0,0}, {0,0,0,0}, {0,0,0,0} },
	{ KS(0x90), KS(0x91), KS(0x92), KS(0x93), KS(0x94), KS(0x95), KS(0x96), KS(0x97),
	  KS(0x98), KS(0x99), KS(0x9a), KS(0x9b), KS(0x9c), KS(0x9d), KS(0x9e), KS(0x9f) },
	{ KS(0xe2), KS(0xe3), KS(0xe0), KS(0xe1), KS(0xb0), KS(0xb1), KS(0xb2), KS(0xb3),
	  KS(0xb4), KS(0xb5), KS(0xb6), KS(0xb7), KS(0xb8), KS(0xb9), {0xbe,0xbc,0xbe,0xbe}, KS(0xbd) },
	{ {0xa4,0xa5,0xa6,0xa4}, {0xa0,0xa1,0xa2,0xa0}, KS(0xe8), KS(0xe9), KS(0xe6), KS(0xe7), KS(0xe4), KS(0xe5),
	  KS(0xea), KS(0xeb), KS(0xec), KS(0xed), {0,0,0,0}, {0,0,0,0}, {0,0,0,0}, {0,0,0,0} },
};

#undef KL
#undef KS

void s10_state::kbd_push(u8 code)
{
	if (m_kbd_count < std::size(m_kbd_fifo))
		m_kbd_fifo[(m_kbd_head + m_kbd_count++) % std::size(m_kbd_fifo)] = code;
}

static u8 s10_old_key(u8 code)
{
	switch (code)
	{
	case 0xe0: return 0xea;
	case 0xe1: return 0xe8;
	case 0xe2: return 0xec;
	case 0xe3: return 0xee;
	case 0xea: return 0xa8;
	case 0xeb: return 0xaa;
	case 0xec: return 0xac;
	case 0xed: return 0xae;
	case 0xe4: case 0xe5: case 0xe6: case 0xe7: case 0xe8: case 0xe9: return 0;
	default: return code;
	}
}

TIMER_CALLBACK_MEMBER(s10_state::kbd_scan)
{
	bool const old = BIT(m_kbtype->read(), 0);
	u16 const mods = m_keys[7]->read();
	bool const shift = mods & 0x03;
	bool const ctrl = mods & 0x0c;
	bool const caps = BIT(mods, 4);
	bool const func = mods & 0x60;
	if (!old && shift != bool(m_key_state[7] & 0x03))
		kbd_push(shift ? 0x8e : 0x8d);
	if (!old && ctrl != bool(m_key_state[7] & 0x0c))
		kbd_push(ctrl ? 0x8c : 0x8b);
	if (caps != BIT(m_key_state[7], 4))
		kbd_push(caps ? 0x88 : 0x8a);
	if (func != bool(m_key_state[7] & 0x60))
		kbd_push(func ? 0x85 : 0x84);
	m_key_state[7] = mods;

	for (int row = 0; row < 7; row++)
	{
		u16 const keys = m_keys[row]->read();
		u16 const pressed = keys & ~m_key_state[row];
		m_key_state[row] = keys;
		for (int bit = 0; bit < 16; bit++)
		{
			if (!BIT(pressed, bit))
				continue;
			if (func && !shift && row == 4 && bit < 4)
			{
				kbd_push(0x84);
				kbd_push(old ? s10_old_key(0xea + bit) : (0xea + bit));
				kbd_push(0x85);
				m_rpt_key = -1;
				continue;
			}
			s10_key const &k = s10_keymap[row][bit];
			u8 code = ctrl ? k.ctrl : (func && !old) ? k.func : shift ? k.shifted : k.normal;
			if (old)
				code = s10_old_key(code);
			if (code == 0)
				continue;
			if (caps && code >= 'a' && code <= 'z')
				code -= 0x20;
			kbd_push(code);
			m_rpt_key = row * 16 + bit;
			m_rpt_count = 0;
		}
	}

	if (m_rpt_key >= 0)
	{
		if (!BIT(m_key_state[m_rpt_key / 16], m_rpt_key % 16))
			m_rpt_key = -1;
		else if (++m_rpt_count >= 50 && (m_rpt_count - 50) % 5 == 0)
			kbd_push(0x86);
	}
}

TIMER_CALLBACK_MEMBER(s10_state::kbd_bit)
{
	if (!m_kbd_bits)
	{
		if (!m_kbd_count)
			return;
		u8 const code = m_kbd_fifo[m_kbd_head];
		m_kbd_head = (m_kbd_head + 1) % std::size(m_kbd_fifo);
		m_kbd_count--;
		// start, 8 data bits LSB first, odd parity, stop
		u8 p = code ^ (code >> 4);
		p ^= p >> 2;
		p ^= p >> 1;
		m_kbd_frame = (code << 1) | (BIT(p, 0) ? 0 : 0x200) | 0x400;
		m_kbd_bits = 11;
	}
	m_kbd->write_rxd(m_kbd_frame & 1);
	m_kbd_frame >>= 1;
	m_kbd_bits--;
}


// AFC side

u8 s10_state::afc_rom_r(offs_t offset)
{
	return m_afc_rom_en ? m_afc_rom[offset & 0x7ff] : m_afc_ram[offset];
}

u8 s10_state::afc_port_r(offs_t offset)
{
	u8 data = m_to_afc[offset];
	if (!machine().side_effects_disabled())
	{
		LOGMASKED(LOG_PORT, "%s: AFC read port %d = %02x\n", machine().describe_context(), offset, data);
		if (offset == 3)
			pulse(*m_pctc, 3);
	}
	return data;
}

void s10_state::afc_port_w(offs_t offset, u8 data)
{
	LOGMASKED(LOG_PORT, "%s: AFC write port %d = %02x\n", machine().describe_context(), offset, data);
	m_to_avp[offset] = data;
	if (offset == 3)
		pulse(*m_pctc, 2);
}

u8 s10_state::afc_fdc_status_r()
{
	// both active low (Armin Diehl's notes: NRDRQ, "0 = ready or IRQ"). Bit 7
	// drops for DRQ or for the end of the command: MAI's CP/M FORMAT waits on
	// it for every byte of a track and leaves when bit 0 shows the IRQ, and the
	// BB/M read loops only end on a sector that is not found that way.
	return ((m_fdc_drq || m_fdc_irq) ? 0 : 0x80) | (m_fdc_irq ? 0 : 0x01);
}

void s10_state::afc_latch_w(u8 data)
{
	if (data != m_latch)
		LOGMASKED(LOG_IO, "%s: AFC latch = %02x\n", machine().describe_context(), data);
	m_latch = data;

	floppy_image_device *floppy = nullptr;
	if (BIT(data, 0))
		floppy = m_floppy[0]->get_device();
	else if (BIT(data, 1))
		floppy = m_floppy[1]->get_device();
	m_fdc->set_floppy(floppy);
	if (floppy)
	{
		floppy->mon_w(0);
		floppy->ss_w(BIT(data, 2));
	}
}

u8 s10_state::afc_rom_off_r()
{
	if (!machine().side_effects_disabled())
		m_afc_rom_en = false;
	return 0xff;
}

void s10_state::afc_rom_off_w(u8 data)
{
	m_afc_rom_en = false;
}

void s10_state::fdc_intrq_w(int state)
{
	m_fdc_irq = state;
	m_fctc->trg0(state);
}

void s10_state::fdc_drq_w(int state)
{
	m_fdc_drq = state;
}


// Hard disk interface (polled, PIO interrupts off). Port A (80) is the SASI
// data bus. Port B (81), with the names MAI's 84005 diagnostic gives them:
// in bit 0 BUSY, 1 OREADY (REQ), 3 MSG, 5 C/D, 6 IREADY (I/O); out bit 2 RST
// and bit 4 SEL. The diagnostic wants bit 3 clear while idle, in reset and in
// the command phase, and waits for it before reading the status byte, so here
// it is set in the status and message phases (deduced from that program, not
// from a schematic). Its addressing test also wants bit 1 set while SEL is
// held and no controller answers, and port A to read 0 with the bus free.
// The board holds the Z80 in WAIT until REQ, so whole
// blocks go with blind OTIR/INIR; here the data port always answers at once.
// The PIO control words (mode 2 on A, bit mode on B) are accepted and ignored.
// SASI commands follow the Xebec S1410 (service manual 7.3.4, tables 7-12 to
// 7-15): 6 byte DCB, 256 byte sectors, two completion bytes, 4 bytes of
// sense. The manual leaves out 0E (format alternate track), 0F and 10 (write
// and read the sector buffer), which the MAI formatter uses; they are done as
// on the S1410A (Xebec 104478B, Feb 1984), as are format data (6C, or the
// sector buffer when control byte bit 5 is set) and bad and alternate tracks
// (errors 19, 1C-1F), and check track format (19 on a bad track, 1A when the
// interleave is not the one the track was formatted with; 0 counts as 1). Those marks live in
// the ID fields of a real disk; a raw image holds only data, so here they last
// only while the machine runs, and a track not formatted since passes. Read
// long, write long (E5, E6) and data ECC work as in the S1410A: a sector written
// long with ECC bytes that do not match reads back corrected (18) if the error
// is one burst within the ECC length the host set, else uncorrectable (11);
// such sectors are also kept only while the machine runs.
// After the last byte of a command REQ stays low for 1 ms (the controller is
// executing, a guessed time) before the status phase; the data port answers at
// once, as the board's WAIT would let it.

std::error_condition s10_state::hdd_load(device_image_interface &image)
{
	if (!m_hdd->set_block_size(256))
		return image_error::INVALIDIMAGE;
	auto const &info = m_hdd->get_info();
	m_hd_sectors = image.is_filetype("chd") ? info.cylinders * info.heads * info.sectors : image.length() / 256;
	return std::error_condition();
}

void s10_state::sasi_set_params(u8 const *p)
{
	std::copy_n(p, 8, m_sasi_params);
	m_sasi_limit = (p[0] << 8 | p[1]) * (p[2] & 0x0f) * 32;
	LOGMASKED(LOG_IO, "HD drive parameters %02x %02x %02x %02x %02x %02x %02x %02x (%u sectors)\n",
			p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], m_sasi_limit);
}

// Formats one track: clears its bad and alternate marks and writes the data
// pattern, or with bad set marks it bad and leaves the data alone.
bool s10_state::sasi_format_track(u32 track, bool bad)
{
	m_sasi_trk[track] = (bad ? TRK_BAD : 0) | sasi_interleave();
	for (unsigned i = 0; i < ECC_SLOTS; i++)
		if (m_ecc_used[i] && (m_ecc_lba[i] >> 5) == track)
			m_ecc_used[i] = 0;
	if (!bad)
		for (u32 s = 0; s < 32; s++)
			if (!m_hdd->write(track << 5 | s, m_sasi_buf))
				return false;
	return true;
}

// Format alternate track (0E), once the 3 address bytes are in
u8 s10_state::sasi_assign_alternate()
{
	u32 const bad = m_sasi_lba >> 5;
	u32 const alt = ((m_sasi_aux[0] & 0x1f) << 16 | m_sasi_aux[1] << 8 | m_sasi_aux[2]) >> 5;
	LOGMASKED(LOG_IO, "HD alternate track %04x for bad track %04x\n", alt, bad);
	if (alt == bad)
		return 0x1f; // alternate and defective track the same
	if ((alt << 5) >= std::min(m_sasi_limit, m_hd_sectors))
		return 0x21;
	if (m_sasi_trk[alt] & (TRK_BAD | TRK_ALT))
		return 0x1d; // already an alternate, or flagged bad
	if (!sasi_format_track(alt, false) || !sasi_format_track(bad, false))
		return 0x14;
	m_sasi_trk[alt] = TRK_ALT | sasi_interleave();
	m_sasi_trk[bad] = TRK_MAPPED | alt | sasi_interleave();
	return 0;
}

u8 s10_state::hd_r(offs_t offset)
{
	if (!m_hdd->exists())
		return 0xff;

	u8 const p = m_sasi_phase;
	if (offset == 1)
		return (m_pio_b & 0x14)
			| (p != SASI_FREE ? 0x01 : 0)
			| ((p != SASI_FREE ? (p < SASI_STATUS || machine().time() >= m_sasi_done) : BIT(m_pio_b, 4)) ? 0x02 : 0)
			| (p >= SASI_STATUS ? 0x08 : 0)
			| ((p == SASI_COMMAND || p >= SASI_STATUS) ? 0x20 : 0)
			| ((p == SASI_DATA_IN || p >= SASI_STATUS) ? 0x40 : 0);
	if (offset != 0)
		return 0xff;

	bool const fx = !machine().side_effects_disabled();
	switch (p)
	{
	case SASI_DATA_IN:
	{
		u8 const data = sasi_xfer()[m_sasi_pos];
		if (fx && ++m_sasi_pos == m_sasi_len)
		{
			if (--m_sasi_blocks)
			{
				m_sasi_lba++;
				if (sasi_sector(false))
					m_sasi_pos = 0;
			}
			else
				sasi_end(m_sasi_pending);
		}
		return data;
	}
	case SASI_STATUS:
		if (fx)
			m_sasi_phase = SASI_MESSAGE;
		return m_sasi_status;
	case SASI_MESSAGE:
		if (fx)
			m_sasi_phase = SASI_FREE;
		return 0;
	default: // the host's latch; with the bus free and no SEL nothing drives it
		return (p != SASI_FREE || BIT(m_pio_b, 4)) ? m_pio_a : 0;
	}
}

void s10_state::hd_w(offs_t offset, u8 data)
{
	if (!m_hdd->exists())
		return;

	switch (offset)
	{
	case 0:
		m_pio_a = data;
		if (m_sasi_phase == SASI_COMMAND)
		{
			m_sasi_cmd[m_sasi_pos++] = data;
			if (m_sasi_pos == 6)
				sasi_command();
		}
		else if (m_sasi_phase == SASI_DATA_OUT)
		{
			sasi_xfer()[m_sasi_pos++] = data;
			if (m_sasi_pos == m_sasi_len)
			{
				switch (m_sasi_cmd[0])
				{
				case 0x0a:
				case 0xe6:
					if (!sasi_sector(true))
						return;
					if (--m_sasi_blocks)
					{
						m_sasi_lba++;
						m_sasi_pos = 0;
						return;
					}
					break;
				case 0x0c:
					sasi_set_params(m_sasi_aux);
					break;
				case 0x0e:
					sasi_end(sasi_assign_alternate());
					return;
				}
				sasi_end(0);
			}
		}
		break;

	case 1:
		if (BIT(data, 2))
		{
			if (!BIT(m_pio_b, 2)) // reset: the controller goes back to its default parameters
				sasi_set_params(SASI_DEFAULT_PARAMS);
			m_sasi_phase = SASI_FREE;
		}
		else if (BIT(data, 4) && !BIT(m_pio_b, 4) && m_sasi_phase == SASI_FREE && BIT(m_pio_a, 0))
		{
			m_sasi_phase = SASI_COMMAND;
			m_sasi_pos = 0;
		}
		m_pio_b = data;
		break;
	}
}

void s10_state::sasi_command()
{
	u8 const *const c = m_sasi_cmd;
	u32 const last = m_sasi_lba; // what request sense reports
	m_sasi_lba = (c[1] & 0x1f) << 16 | c[2] << 8 | c[3];
	m_sasi_blocks = c[4] ? c[4] : 256;
	m_sasi_pos = 0;
	m_sasi_pending = 0;
	bool const lun1 = BIT(c[1], 5);
	u32 const limit = std::min(m_sasi_limit, m_hd_sectors);
	LOGMASKED(LOG_IO, "HD command %02x %02x %02x %02x %02x %02x\n", c[0], c[1], c[2], c[3], c[4], c[5]);

	auto data_in = [this] (u16 len) { m_sasi_blocks = 1; m_sasi_len = len; m_sasi_phase = SASI_DATA_IN; };
	auto data_out = [this] (u16 len) { m_sasi_blocks = 1; m_sasi_len = len; m_sasi_phase = SASI_DATA_OUT; };

	switch (c[0])
	{
	case 0x03: // request sense
		m_sasi_aux[0] = m_sasi_sense;
		m_sasi_aux[1] = (c[1] & 0x20) | (last >> 16 & 0x1f);
		m_sasi_aux[2] = last >> 8;
		m_sasi_aux[3] = last;
		m_sasi_lba = last;
		m_sasi_sense = 0;
		data_in(4);
		return;

	case 0x0c: // initialize drive characteristics
		data_out(8);
		return;

	case 0x0d: // read ECC burst error length
		m_sasi_aux[0] = m_sasi_burst;
		data_in(1);
		return;

	case 0x0f: // write sector buffer
		data_out(256);
		return;

	case 0x10: // read sector buffer
		data_in(256);
		return;

	case 0xe0: // RAM diagnostic
	case 0xe4: // controller internal diagnostics
		sasi_end(0);
		return;
	}

	if (lun1)
	{
		sasi_end(0x04); // drive not ready
		return;
	}

	switch (c[0])
	{
	case 0x00: // test drive ready
	case 0x01: // recalibrate
	case 0xe3: // drive diagnostic
		sasi_end(0);
		break;

	case 0x05: // check track format: the interleave must match the format's
		if (m_sasi_lba >= limit)
			sasi_end(0x21);
		else
		{
			u32 const t = m_sasi_trk[m_sasi_lba >> 5];
			m_sasi_lba &= ~31;
			if (t & TRK_BAD)
				sasi_end(0x19); // flagged bad
			else
				sasi_end(((t & TRK_FORMATTED) && (t ^ sasi_interleave()) >> TRK_IL_SHIFT) ? 0x1a : 0);
		}
		break;

	case 0x0b: // seek
		sasi_end(m_sasi_lba < limit ? 0 : 0x21);
		break;

	case 0x04: // format drive, from the given address to the end
	case 0x06: // format track
	case 0x07: // format bad track (sets the flag, data fields untouched)
	{
		m_sasi_lba &= ~31;
		u32 const end = c[0] == 0x04 ? limit : m_sasi_lba + 32;
		if (m_sasi_lba >= limit || end > limit)
		{
			sasi_end(0x21);
			break;
		}
		if (!BIT(c[5], 5)) // p: keep the pattern loaded with write sector buffer
			std::fill(std::begin(m_sasi_buf), std::end(m_sasi_buf), 0x6c);
		for ( ; m_sasi_lba < end; m_sasi_lba += 32)
			if (!sasi_format_track(m_sasi_lba >> 5, c[0] == 0x07))
			{
				sasi_end(0x14);
				return;
			}
		sasi_end(0);
		break;
	}

	case 0x0e: // format alternate track: 3 bytes, the alternate's address
		m_sasi_lba &= ~31;
		if (m_sasi_lba >= limit)
			sasi_end(0x21);
		else
		{
			if (!BIT(c[5], 5))
				std::fill(std::begin(m_sasi_buf), std::end(m_sasi_buf), 0x6c);
			data_out(3);
		}
		break;

	case 0x08: // read
	case 0x0a: // write
	case 0xe5: // read long: data and the 4 ECC bytes
	case 0xe6: // write long: the host gives the ECC bytes
		m_sasi_len = (c[0] & 0xf0) == 0xe0 ? 260 : 256;
		if (m_sasi_lba + m_sasi_blocks > limit)
			sasi_end(0x21);
		else if (c[0] == 0x0a || c[0] == 0xe6)
			m_sasi_phase = SASI_DATA_OUT;
		else if (sasi_sector(false))
			m_sasi_phase = SASI_DATA_IN;
		break;

	case 0x09: // read verify: read and check, nothing goes to the host
		if (m_sasi_lba + m_sasi_blocks > limit)
		{
			sasi_end(0x21);
			break;
		}
		for ( ; ; m_sasi_lba++)
		{
			if (!sasi_sector(false))
				return;
			if (m_sasi_pending || !--m_sasi_blocks)
				break;
		}
		sasi_end(m_sasi_pending);
		break;

	case 0xe7: // retry statistics: no retries happen here
		std::fill(std::begin(m_sasi_aux), std::end(m_sasi_aux), 0);
		data_in(8);
		break;

	default:
		sasi_end(0x20); // invalid command
		break;
	}
}

bool s10_state::sasi_sector(bool write)
{
	u32 lba = m_sasi_lba;
	u32 const t = m_sasi_trk[lba >> 5];
	u8 err = 0;
	if (t & TRK_ALT)
		err = 0x1c; // direct access to an alternate track
	else if (t & TRK_BAD)
		err = 0x19; // track flagged bad
	else if (t & TRK_MAPPED)
	{
		if (m_sasi_trk[t & 0xffff] & TRK_ALT)
			lba = (t & 0xffff) << 5 | (lba & 31);
		else
			err = 0x1e; // assigned alternate track not found
	}
	if (err)
	{
		sasi_end(err);
		return false;
	}
	if (write)
	{
		if (!m_hdd->write(lba, m_sasi_buf))
		{
			sasi_end(0x14); // sector not found
			return false;
		}
		u32 const ecc = get_u32be(&m_sasi_buf[256]);
		sasi_ecc_set(lba, m_sasi_cmd[0] == 0xe6 && ecc != sasi_ecc(m_sasi_buf), ecc);
		return true;
	}
	if (!m_hdd->read(lba, m_sasi_buf))
	{
		sasi_end(0x14);
		return false;
	}
	int const slot = sasi_ecc_slot(lba);
	if (m_sasi_cmd[0] == 0xe5) // read long: no correction
	{
		put_u32be(&m_sasi_buf[256], slot >= 0 ? m_ecc_val[slot] : sasi_ecc(m_sasi_buf));
		return true;
	}
	if (slot < 0)
		return true;
	u8 const ecc_err = sasi_ecc_check(lba);
	if (ecc_err == 0x11)
	{
		sasi_end(ecc_err); // uncorrectable: nothing is sent, the buffer keeps the data
		return false;
	}
	if (ecc_err)
	{
		m_sasi_pending = ecc_err; // corrected: this sector goes, then the command ends
		m_sasi_blocks = 1;
	}
	return true;
}

// 32 bit data field ECC. The S1410A manual does not give the polynomial; this
// one (x^32+x^28+x^26+x^19+x^17+x^10+x^6+x^2+1) is a guess. Programs only see
// the 4 bytes through read long and write long.
u32 s10_state::sasi_ecc(u8 const *data)
{
	u32 r = 0;
	for (int i = 0; i < 256; i++)
	{
		r ^= u32(data[i]) << 24;
		for (int b = 0; b < 8; b++)
			r = (r << 1) ^ (BIT(r, 31) ? 0x140a0445 : 0);
	}
	return r;
}

int s10_state::sasi_ecc_slot(u32 lba) const
{
	for (unsigned i = 0; i < ECC_SLOTS; i++)
		if (m_ecc_used[i] && m_ecc_lba[i] == lba)
			return i;
	return -1;
}

void s10_state::sasi_ecc_set(u32 lba, bool bad, u32 ecc)
{
	int slot = sasi_ecc_slot(lba);
	if (!bad)
	{
		if (slot >= 0)
			m_ecc_used[slot] = 0;
		return;
	}
	if (slot < 0)
		for (unsigned i = 0; i < ECC_SLOTS && slot < 0; i++)
			if (!m_ecc_used[i])
				slot = i;
	if (slot < 0)
		slot = lba % ECC_SLOTS;
	m_ecc_used[slot] = 1;
	m_ecc_lba[slot] = lba;
	m_ecc_val[slot] = ecc;
}

// Looks for one error burst no longer than the maximum ECC burst length of
// the drive parameters across the 2048 data and 32 ECC bits; corrects it in
// the buffer (18) or gives up (11).
u8 s10_state::sasi_ecc_check(u32 lba)
{
	int const slot = sasi_ecc_slot(lba);
	u32 const syndrome = sasi_ecc(m_sasi_buf) ^ m_ecc_val[slot];
	if (!syndrome)
		return 0;
	if (!m_ecc_syn)
	{
		m_ecc_syn = std::make_unique<u32[]>(2080);
		u8 unit[256]{};
		for (int i = 0; i < 2048; i++)
		{
			unit[i >> 3] = 0x80 >> (i & 7);
			m_ecc_syn[i] = sasi_ecc(unit);
			unit[i >> 3] = 0;
		}
		for (int i = 0; i < 32; i++)
			m_ecc_syn[2048 + i] = 0x80000000U >> i;
	}
	int const maxlen = std::clamp<int>(m_sasi_params[7] & 0x0f, 1, 15);
	for (int start = 0; start < 2080; start++)
	{
		int const len = std::min(maxlen, 2080 - start);
		// every pattern with its first bit set, in Gray code order
		u32 acc = m_ecc_syn[start];
		for (u32 n = 1; ; n++)
		{
			if (acc == syndrome)
			{
				u32 const pattern = 1 | (((n - 1) ^ ((n - 1) >> 1)) << 1);
				int last = 0;
				for (int k = 0; k < len; k++)
					if (BIT(pattern, k))
					{
						last = k;
						if (start + k < 2048)
							m_sasi_buf[(start + k) >> 3] ^= 0x80 >> ((start + k) & 7);
					}
				m_sasi_burst = last + 1;
				return 0x18;
			}
			if (n >= (1U << (len - 1)))
				break;
			int flip = 0;
			while (!BIT(n, flip))
				flip++;
			acc ^= m_ecc_syn[start + 1 + flip];
		}
	}
	return 0x11;
}

void s10_state::sasi_end(u8 sense)
{
	u8 const op = m_sasi_cmd[0];
	if (op != 0x03)
		m_sasi_sense = sense | ((op >= 0x04 && op <= 0x0e && op != 0x0c && op != 0x0d) ? 0x80 : 0);
	m_sasi_status = (m_sasi_cmd[1] & 0x20) | (sense ? 0x02 : 0);
	m_sasi_phase = SASI_STATUS;
	m_sasi_done = machine().time() + attotime::from_msec(1);
}




// Display (high level: walks the video display table like the DMA does)
//
// Font: 12 bytes per character, bits 7-1 are the 7 dots of a 10 dot cell and
// bit 0 shifts the row half a dot to the left. With font byte bit 0 set
// (graphics) bits 2-1 also light the 3 spacing dots so lines join.
// Line data: below A0 characters (80-9F show glyphs 00-1F of the half), A0-BF
// not decoded, C0 ends the line, Dx selects the font (bit 2 = upper 128
// glyphs, bit 0 = graphics), Ex sets attributes for what follows (bit 0
// reverse, 1 underline, 2 blink: swaps reverse, 3 bold); in the line header Fx means double
// width. Cursor byte: below 80 the cursor is on character 7D minus it.
// Raster control: 16 minus the low nibble is the number of scans of the row.
// Chargen control: low nibble minus 8 is the first glyph row (wraps at 16);
// bit 5 doubles the height, then (bits 4-0 minus 8) / 2 is the first row.
// Control latch EC: bits 2-0 intensity, 3 underline cursor, 5 bell, 6 reverse
// screen. F8: bit 0 cursor on (blink phase), bit 1 attribute blink phase.

void s10_state::draw_line(bitmap_ind16 &bitmap, const rectangle &cliprect, u16 la, int y, int scans, int first, bool dbl)
{
	auto rd = [this] (u16 a) { return m_avp_ram[a]; };

	u8 const cursor = rd(la);
	u8 font = rd(la + 1);
	u8 const head = rd(la + 2);
	bool const wide = (head & 0xf0) == 0xf0;
	u8 attr = head & 0x0f;
	int const dw = wide ? 4 : 2;
	int const cols = wide ? 40 : 80;
	int const ccol = (cursor < 0x80 && BIT(m_blink, 0)) ? 0x7d - cursor : -1;
	bool const ucursor = BIT(m_ctl, 3);
	bool const blink_off = !BIT(m_blink, 1);
	bool const rev_screen = BIT(m_ctl, 6);

	auto draw_cell = [&] (int col, u8 glyph, bool gfx)
	{
		u8 const *const g = &m_font[glyph * 16];
		bool const bold = BIT(attr, 3);
		for (int r = 0; r < scans; r++)
		{
			int const py = y + r;
			if (py < cliprect.min_y || py > cliprect.max_y)
				continue;
			int const gr = dbl ? first + r / 2 : (first + r) & 15;
			u8 const bits = (gr >= 0 && gr < 12) ? g[gr] : 0;
			u16 mask = bitswap<7>(bits >> 1, 0, 1, 2, 3, 4, 5, 6);
			if (gfx)
			{
				if ((bits & 6) == 6)
					mask |= 0x380;
				else if (BIT(bits, 2))
					mask |= 0x080;
				else if (BIT(bits, 1))
					mask |= 0x100;
			}
			if (BIT(attr, 1) && gr == 10)
				mask = 0x3ff;
			// blink swaps reverse video on and off rather than hiding the text:
			// BB/M 9.3D prints its configuration lines blinking, reversed and
			// underlined, and a photo of a real S/10 shows them as plain text
			if (BIT(attr, 0) != (BIT(attr, 2) && blink_off))
				mask ^= 0x3ff;
			if (col == ccol && (!ucursor || gr == 10))
				mask ^= 0x3ff;
			int const shift = (!gfx && BIT(bits, 0)) ? dw / 2 : 0;
			u16 *const p = &bitmap.pix(py, col * 10 * dw);
			for (int x = 0; x < 10 * dw; x++)
			{
				int const d = std::min((x + shift) / dw, 9);
				bool const on = BIT(mask, d);
				p[x] = (on != rev_screen) ? (bold ? 2 : 1) : 0;
			}
		}
	};

	int col = 0;
	for (int i = 3; i < 240 && col < cols; i++)
	{
		u8 const b = rd(la + i);
		if (b == 0xc0)
			break;
		if ((b & 0xf0) == 0xd0)
			font = b;
		else if (b >= 0xe0)
			attr = b & 0x0f;
		else if (b < 0xa0)
			draw_cell(col++, (BIT(font, 2) ? 0x80 : 0) | (b & 0x7f), BIT(font, 0));
	}
	if (ccol >= col && ccol < cols)
	{
		attr = 0;
		draw_cell(ccol, 0x20, false);
	}
}

u32 s10_state::screen_update(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect)
{
	// green phosphor, with the hue of a photo of a real S/10 screen (31, 232, 180)
	auto green = [] (int l) { return rgb_t(l * 31 / 232, l, l * 180 / 232); };
	int const level = 0x50 + 0x18 * (m_ctl & 7);
	m_palette->set_pen_color(1, green(level));
	m_palette->set_pen_color(2, green(std::min(level + 0x40, 0xff)));
	bitmap.fill(BIT(m_ctl, 6) ? 1 : 0, cliprect);
	auto rd = [this] (u16 a) { return m_avp_ram[a]; };
	auto rd16 = [&rd] (u16 a) { return u16(rd(a) | (rd(a + 1) << 8)); };

	int y = 0;
	for (int i = 0; i < 31 && y < MAIN_SCANS; i++)
	{
		u16 const e = m_vdt + 4 + 4 * i;
		u8 const rc = rd(e + 2);
		u8 const cg = rd(e + 3);
		if (BIT(cg, 6))
		{
			i++;
			continue;
		}
		int const scans = std::min(16 - (rc & 0x0f), MAIN_SCANS - y);
		bool const dbl = BIT(cg, 5);
		int const first = dbl ? ((cg & 0x1f) - 8) / 2 : (cg & 0x0f) - 8;
		draw_line(bitmap, cliprect, rd16(e), y, scans, first, dbl);
		y += scans;
	}
	draw_line(bitmap, cliprect, rd16(m_vdt + 2) + 2, MAIN_SCANS, 12, 0, false);
	return 0;
}


void s10_state::avp_mem(address_map &map)
{
	map(0x0000, 0xffff).ram().share(m_avp_ram);
	map(0x0000, 0x1fff).r(FUNC(s10_state::avp_rom_r));
}

void s10_state::avp_io(address_map &map)
{
	map.global_mask(0xff);
	map(0x00, 0x03).rw(m_pctc, FUNC(z80ctc_device::read), FUNC(z80ctc_device::write));
	map(0x04, 0x07).rw(FUNC(s10_state::avp_unk_r), FUNC(s10_state::avp_unk_w));
	map(0x08, 0x0b).r(FUNC(s10_state::avp_port_r));
	map(0x0c, 0x0f).w(FUNC(s10_state::avp_port_w));
	map(0x10, 0xdf).rw(FUNC(s10_state::avp_unk_r), FUNC(s10_state::avp_unk_w));
	map(0xe0, 0xe3).rw(m_vctc, FUNC(z80ctc_device::read), FUNC(z80ctc_device::write));
	map(0xe4, 0xe7).rw(m_dart, FUNC(z80dart_device::ba_cd_r), FUNC(z80dart_device::ba_cd_w));
	map(0xe8, 0xe9).mirror(0x02).rw(m_kbd, FUNC(i8251_device::read), FUNC(i8251_device::write));
	map(0xec, 0xef).w(FUNC(s10_state::avp_ctl_w));
	map(0xf0, 0xf3).w(FUNC(s10_state::avp_dma_w));
	map(0xf4, 0xf7).rw(FUNC(s10_state::avp_nvr_r), FUNC(s10_state::avp_nvr_w));
	map(0xf8, 0xfb).w(FUNC(s10_state::avp_blink_w));
}

void s10_state::afc_mem(address_map &map)
{
	map(0x0000, 0xffff).ram().share(m_afc_ram);
	map(0x0000, 0x0fff).r(FUNC(s10_state::afc_rom_r));
}

void s10_state::afc_io(address_map &map)
{
	map.global_mask(0xff);
	map(0x00, 0x03).r(FUNC(s10_state::afc_port_r));
	map(0x04, 0x07).w(FUNC(s10_state::afc_port_w));
	map(0x08, 0x0b).r(m_fdc, FUNC(fd1793_device::read));
	map(0x0c, 0x0f).w(m_fdc, FUNC(fd1793_device::write));
	map(0x10, 0x13).r(FUNC(s10_state::afc_fdc_status_r));
	map(0x14, 0x17).w(FUNC(s10_state::afc_latch_w));
	map(0x18, 0x1b).rw(FUNC(s10_state::afc_rom_off_r), FUNC(s10_state::afc_rom_off_w));
	map(0x1c, 0x1f).rw(m_fctc, FUNC(z80ctc_device::read), FUNC(z80ctc_device::write));
	map(0x80, 0x83).rw(FUNC(s10_state::hd_r), FUNC(s10_state::hd_w));
}


static INPUT_PORTS_START( s10 )
	PORT_START("ROW0")
	PORT_BIT(0x0001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_1) PORT_CHAR('1') PORT_CHAR('!')
	PORT_BIT(0x0002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_2) PORT_CHAR('2') PORT_CHAR('@')
	PORT_BIT(0x0004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_3) PORT_CHAR('3') PORT_CHAR('#')
	PORT_BIT(0x0008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_4) PORT_CHAR('4') PORT_CHAR('$')
	PORT_BIT(0x0010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_5) PORT_CHAR('5') PORT_CHAR('%')
	PORT_BIT(0x0020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_6) PORT_CHAR('6') PORT_CHAR('^')
	PORT_BIT(0x0040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_7) PORT_CHAR('7') PORT_CHAR('&')
	PORT_BIT(0x0080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_8) PORT_CHAR('8') PORT_CHAR('*')
	PORT_BIT(0x0100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_9) PORT_CHAR('9') PORT_CHAR('(')
	PORT_BIT(0x0200, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_0) PORT_CHAR('0') PORT_CHAR(')')
	PORT_BIT(0x0400, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_MINUS) PORT_CHAR('-') PORT_CHAR('_')
	PORT_BIT(0x0800, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_EQUALS) PORT_CHAR('=') PORT_CHAR('+')
	PORT_BIT(0x1000, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_TILDE) PORT_CHAR('`') PORT_CHAR('~')
	PORT_BIT(0x2000, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_BACKSPACE) PORT_CHAR(8) PORT_NAME("Backspace")
	PORT_BIT(0x4000, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_TAB) PORT_CHAR(9) PORT_NAME("Tab")
	PORT_BIT(0x8000, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_ESC) PORT_CHAR(UCHAR_MAMEKEY(ESC)) PORT_NAME("Escape")

	PORT_START("ROW1")
	PORT_BIT(0x0001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_Q) PORT_CHAR('q') PORT_CHAR('Q')
	PORT_BIT(0x0002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_W) PORT_CHAR('w') PORT_CHAR('W')
	PORT_BIT(0x0004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_E) PORT_CHAR('e') PORT_CHAR('E')
	PORT_BIT(0x0008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_R) PORT_CHAR('r') PORT_CHAR('R')
	PORT_BIT(0x0010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_T) PORT_CHAR('t') PORT_CHAR('T')
	PORT_BIT(0x0020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_Y) PORT_CHAR('y') PORT_CHAR('Y')
	PORT_BIT(0x0040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_U) PORT_CHAR('u') PORT_CHAR('U')
	PORT_BIT(0x0080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_I) PORT_CHAR('i') PORT_CHAR('I')
	PORT_BIT(0x0100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_O) PORT_CHAR('o') PORT_CHAR('O')
	PORT_BIT(0x0200, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_P) PORT_CHAR('p') PORT_CHAR('P')
	PORT_BIT(0x0400, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_OPENBRACE) PORT_CHAR('[') PORT_CHAR('{')
	PORT_BIT(0x0800, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_CLOSEBRACE) PORT_CHAR(']') PORT_CHAR('}')
	PORT_BIT(0x1000, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_BACKSLASH) PORT_CHAR('\\') PORT_CHAR('|')
	PORT_BIT(0x2000, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_ENTER) PORT_CHAR(13) PORT_NAME("Return")
	PORT_BIT(0x4000, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_BACKSLASH2) PORT_NAME("< >")
	PORT_BIT(0x8000, IP_ACTIVE_HIGH, IPT_UNUSED)

	PORT_START("ROW2")
	PORT_BIT(0x0001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_A) PORT_CHAR('a') PORT_CHAR('A')
	PORT_BIT(0x0002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_S) PORT_CHAR('s') PORT_CHAR('S')
	PORT_BIT(0x0004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_D) PORT_CHAR('d') PORT_CHAR('D')
	PORT_BIT(0x0008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F) PORT_CHAR('f') PORT_CHAR('F')
	PORT_BIT(0x0010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_G) PORT_CHAR('g') PORT_CHAR('G')
	PORT_BIT(0x0020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_H) PORT_CHAR('h') PORT_CHAR('H')
	PORT_BIT(0x0040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_J) PORT_CHAR('j') PORT_CHAR('J')
	PORT_BIT(0x0080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_K) PORT_CHAR('k') PORT_CHAR('K')
	PORT_BIT(0x0100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_L) PORT_CHAR('l') PORT_CHAR('L')
	PORT_BIT(0x0200, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_COLON) PORT_CHAR(';') PORT_CHAR(':')
	PORT_BIT(0x0400, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_QUOTE) PORT_CHAR('\'') PORT_CHAR('"')
	PORT_BIT(0x0800, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_SPACE) PORT_CHAR(' ')
	PORT_BIT(0xf000, IP_ACTIVE_HIGH, IPT_UNUSED)

	PORT_START("ROW3")
	PORT_BIT(0x0001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_Z) PORT_CHAR('z') PORT_CHAR('Z')
	PORT_BIT(0x0002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_X) PORT_CHAR('x') PORT_CHAR('X')
	PORT_BIT(0x0004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_C) PORT_CHAR('c') PORT_CHAR('C')
	PORT_BIT(0x0008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_V) PORT_CHAR('v') PORT_CHAR('V')
	PORT_BIT(0x0010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_B) PORT_CHAR('b') PORT_CHAR('B')
	PORT_BIT(0x0020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_N) PORT_CHAR('n') PORT_CHAR('N')
	PORT_BIT(0x0040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_M) PORT_CHAR('m') PORT_CHAR('M')
	PORT_BIT(0x0080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_COMMA) PORT_CHAR(',') PORT_CHAR('<')
	PORT_BIT(0x0100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_STOP) PORT_CHAR('.') PORT_CHAR('>')
	PORT_BIT(0x0200, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_SLASH) PORT_CHAR('/') PORT_CHAR('?')
	PORT_BIT(0xfc00, IP_ACTIVE_HIGH, IPT_UNUSED)

	PORT_START("ROW4")
	PORT_BIT(0x0001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F1) PORT_CHAR(UCHAR_MAMEKEY(F1)) PORT_NAME("PF1")
	PORT_BIT(0x0002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F2) PORT_CHAR(UCHAR_MAMEKEY(F2)) PORT_NAME("PF2")
	PORT_BIT(0x0004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F3) PORT_CHAR(UCHAR_MAMEKEY(F3)) PORT_NAME("PF3")
	PORT_BIT(0x0008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F4) PORT_CHAR(UCHAR_MAMEKEY(F4)) PORT_NAME("PF4")
	PORT_BIT(0x0010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F5) PORT_CHAR(UCHAR_MAMEKEY(F5)) PORT_NAME("PF5")
	PORT_BIT(0x0020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F6) PORT_CHAR(UCHAR_MAMEKEY(F6)) PORT_NAME("PF6")
	PORT_BIT(0x0040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F7) PORT_CHAR(UCHAR_MAMEKEY(F7)) PORT_NAME("PF7")
	PORT_BIT(0x0080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F8) PORT_CHAR(UCHAR_MAMEKEY(F8)) PORT_NAME("PF8")
	PORT_BIT(0x0100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F9) PORT_CHAR(UCHAR_MAMEKEY(F9)) PORT_NAME("PF9")
	PORT_BIT(0x0200, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F10) PORT_CHAR(UCHAR_MAMEKEY(F10)) PORT_NAME("PF10")
	PORT_BIT(0x0400, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F11) PORT_CHAR(UCHAR_MAMEKEY(F11)) PORT_NAME("PF11")
	PORT_BIT(0x0800, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F12) PORT_CHAR(UCHAR_MAMEKEY(F12)) PORT_NAME("PF12")
	PORT_BIT(0x1000, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_INSERT) PORT_CHAR(UCHAR_MAMEKEY(INSERT)) PORT_NAME("PF13")
	PORT_BIT(0x2000, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_HOME) PORT_CHAR(UCHAR_MAMEKEY(HOME)) PORT_NAME("PF14")
	PORT_BIT(0x4000, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_PGUP) PORT_CHAR(UCHAR_MAMEKEY(PGUP)) PORT_NAME("PF15")
	PORT_BIT(0x8000, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_DEL) PORT_CHAR(UCHAR_MAMEKEY(DEL)) PORT_NAME("PF16")

	// With -natural MAME posts a keypad key both as the key and as the
	// character the host types for it. The key goes to a port nobody reads
	// (NATPAD), so only the character arrives.
	PORT_START("ROW5")
	PORT_BIT(0x0001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_UP) PORT_CHAR(UCHAR_MAMEKEY(UP))
	PORT_BIT(0x0002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_DOWN) PORT_CHAR(UCHAR_MAMEKEY(DOWN))
	PORT_BIT(0x0004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_LEFT) PORT_CHAR(UCHAR_MAMEKEY(LEFT))
	PORT_BIT(0x0008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_RIGHT) PORT_CHAR(UCHAR_MAMEKEY(RIGHT))
	PORT_BIT(0x0010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_0_PAD) PORT_NAME("Keypad 0")
	PORT_BIT(0x0020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_1_PAD) PORT_NAME("Keypad 1")
	PORT_BIT(0x0040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_2_PAD) PORT_NAME("Keypad 2")
	PORT_BIT(0x0080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_3_PAD) PORT_NAME("Keypad 3")
	PORT_BIT(0x0100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_4_PAD) PORT_NAME("Keypad 4")
	PORT_BIT(0x0200, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_5_PAD) PORT_NAME("Keypad 5")
	PORT_BIT(0x0400, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_6_PAD) PORT_NAME("Keypad 6")
	PORT_BIT(0x0800, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_7_PAD) PORT_NAME("Keypad 7")
	PORT_BIT(0x1000, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_8_PAD) PORT_NAME("Keypad 8")
	PORT_BIT(0x2000, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_9_PAD) PORT_NAME("Keypad 9")
	PORT_BIT(0x4000, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_DEL_PAD) PORT_NAME("Keypad .")
	PORT_BIT(0x8000, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_MINUS_PAD) PORT_NAME("Keypad -")

	PORT_START("ROW6")
	PORT_BIT(0x0001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_PLUS_PAD) PORT_NAME("Keypad Tab")
	PORT_BIT(0x0002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_ENTER_PAD) PORT_CHAR(UCHAR_MAMEKEY(ENTER_PAD)) PORT_NAME("Keypad Return")
	PORT_BIT(0x0004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_END) PORT_CHAR(UCHAR_MAMEKEY(END)) PORT_NAME("PF17")
	PORT_BIT(0x0008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_PGDN) PORT_CHAR(UCHAR_MAMEKEY(PGDN)) PORT_NAME("PF18")
	PORT_BIT(0x0010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_SLASH_PAD) PORT_NAME("Blank (upper left of cursor keys)")
	PORT_BIT(0x0020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_ASTERISK) PORT_NAME("Blank (upper right of cursor keys)")
	PORT_BIT(0x0040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Blank (left of cursor keys)")
	PORT_BIT(0x0080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Blank (right of cursor keys)")
	PORT_BIT(0x0100, IP_ACTIVE_HIGH, IPT_OTHER) PORT_NAME("I (or Function+F1)")
	PORT_BIT(0x0200, IP_ACTIVE_HIGH, IPT_OTHER) PORT_NAME("II (or Function+F2)")
	PORT_BIT(0x0400, IP_ACTIVE_HIGH, IPT_OTHER) PORT_NAME("III (or Function+F3)")
	PORT_BIT(0x0800, IP_ACTIVE_HIGH, IPT_OTHER) PORT_NAME("IV (or Function+F4)")
	PORT_BIT(0xf000, IP_ACTIVE_HIGH, IPT_UNUSED)

	PORT_START("ROW7")
	PORT_BIT(0x0001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_LSHIFT) PORT_CHAR(UCHAR_SHIFT_1)
	PORT_BIT(0x0002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_RSHIFT)
	PORT_BIT(0x0004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_LCONTROL) PORT_CHAR(UCHAR_SHIFT_2)
	PORT_BIT(0x0008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_RCONTROL)
	PORT_BIT(0x0010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_CAPSLOCK) PORT_TOGGLE PORT_NAME("Caps Lock")
	PORT_BIT(0x0020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_RALT) PORT_NAME("Function (right)")
	// not IPT_KEYBOARD, so that it also works with -natural (right Alt stays out there: it is AltGr)
	PORT_BIT(0x0040, IP_ACTIVE_HIGH, IPT_OTHER) PORT_CODE(KEYCODE_LALT) PORT_NAME("Function")
	PORT_BIT(0xff80, IP_ACTIVE_HIGH, IPT_UNUSED)

	PORT_START("NATPAD")
	PORT_BIT(0x0001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CHAR(UCHAR_MAMEKEY(0_PAD)) PORT_NAME("(not used) keypad 0")
	PORT_BIT(0x0002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CHAR(UCHAR_MAMEKEY(1_PAD)) PORT_NAME("(not used) keypad 1")
	PORT_BIT(0x0004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CHAR(UCHAR_MAMEKEY(2_PAD)) PORT_NAME("(not used) keypad 2")
	PORT_BIT(0x0008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CHAR(UCHAR_MAMEKEY(3_PAD)) PORT_NAME("(not used) keypad 3")
	PORT_BIT(0x0010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CHAR(UCHAR_MAMEKEY(4_PAD)) PORT_NAME("(not used) keypad 4")
	PORT_BIT(0x0020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CHAR(UCHAR_MAMEKEY(5_PAD)) PORT_NAME("(not used) keypad 5")
	PORT_BIT(0x0040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CHAR(UCHAR_MAMEKEY(6_PAD)) PORT_NAME("(not used) keypad 6")
	PORT_BIT(0x0080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CHAR(UCHAR_MAMEKEY(7_PAD)) PORT_NAME("(not used) keypad 7")
	PORT_BIT(0x0100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CHAR(UCHAR_MAMEKEY(8_PAD)) PORT_NAME("(not used) keypad 8")
	PORT_BIT(0x0200, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CHAR(UCHAR_MAMEKEY(9_PAD)) PORT_NAME("(not used) keypad 9")
	PORT_BIT(0x0400, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CHAR(UCHAR_MAMEKEY(DEL_PAD)) PORT_NAME("(not used) keypad .")
	PORT_BIT(0x0800, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CHAR(UCHAR_MAMEKEY(PLUS_PAD)) PORT_NAME("(not used) keypad +")
	PORT_BIT(0x1000, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CHAR(UCHAR_MAMEKEY(MINUS_PAD)) PORT_NAME("(not used) keypad -")

	PORT_START("KBTYPE")
	PORT_CONFNAME(0x01, 0x00, "Keyboard")
	PORT_CONFSETTING(0x00, "P/N 081972 (CP/M, BB/M 9.3D)")
	PORT_CONFSETTING(0x01, "Older (BB/M 9.2A)")
INPUT_PORTS_END


void s10_state::machine_start()
{
	save_item(NAME(m_avp_rom_en));
	save_item(NAME(m_afc_rom_en));
	save_item(NAME(m_to_avp));
	save_item(NAME(m_to_afc));
	save_item(NAME(m_vdt));
	save_item(NAME(m_ctl));
	save_item(NAME(m_blink));
	save_item(NAME(m_nvr));
	save_item(NAME(m_nvr_addr));
	save_item(NAME(m_nvr_mode));
	save_item(NAME(m_nvr_data));
	save_item(NAME(m_latch));
	save_item(NAME(m_fdc_irq));
	save_item(NAME(m_fdc_drq));
	save_item(NAME(m_font));
	save_item(NAME(m_key_state));
	save_item(NAME(m_rpt_key));
	save_item(NAME(m_rpt_count));
	save_item(NAME(m_kbd_fifo));
	save_item(NAME(m_kbd_head));
	save_item(NAME(m_kbd_count));
	save_item(NAME(m_kbd_frame));
	save_item(NAME(m_kbd_bits));
	save_item(NAME(m_pio_a));
	save_item(NAME(m_pio_b));
	save_item(NAME(m_sasi_phase));
	save_item(NAME(m_sasi_cmd));
	save_item(NAME(m_sasi_buf));
	save_item(NAME(m_sasi_pos));
	save_item(NAME(m_sasi_len));
	save_item(NAME(m_sasi_lba));
	save_item(NAME(m_sasi_blocks));
	save_item(NAME(m_sasi_status));
	save_item(NAME(m_sasi_sense));
	save_item(NAME(m_sasi_aux));
	save_item(NAME(m_sasi_params));
	save_item(NAME(m_sasi_limit));
	save_item(NAME(m_sasi_trk));
	save_item(NAME(m_sasi_pending));
	save_item(NAME(m_sasi_burst));
	save_item(NAME(m_ecc_lba));
	save_item(NAME(m_ecc_val));
	save_item(NAME(m_ecc_used));
	save_item(NAME(m_sasi_done));

	m_kbd_scan_timer = timer_alloc(FUNC(s10_state::kbd_scan), this);
	m_kbd_scan_timer->adjust(attotime::from_hz(100), 0, attotime::from_hz(100));
	m_kbd_bit_timer = timer_alloc(FUNC(s10_state::kbd_bit), this);
	m_kbd_bit_timer->adjust(attotime::from_hz(9400.0 / 16), 0, attotime::from_hz(9400.0 / 16));
}

void s10_state::machine_reset()
{
	m_avp_rom_en = true;
	m_afc_rom_en = true;
	m_fdc->dden_w(0);
	afc_latch_w(0);
	m_kbd->write_rxd(1);
	m_kbd_bits = 0;
	m_kbd_count = 0;
	m_pio_b = 0;
	m_sasi_phase = SASI_FREE;
	m_sasi_sense = 0;
	sasi_set_params(SASI_DEFAULT_PARAMS);
}


static const z80_daisy_config avp_daisy[] =
{
	{ "vctc" },
	{ "dart" },
	{ "pctc" },
	{ nullptr }
};

static const z80_daisy_config afc_daisy[] =
{
	{ "fctc" },
	{ nullptr }
};

static void s10_floppies(device_slot_interface &device)
{
	device.option_add("525qd", FLOPPY_525_QD);
}

void s10_state::s10(machine_config &config)
{
	constexpr XTAL MASTER = 18.432_MHz_XTAL;

	Z80(config, m_avp, MASTER / 4);
	m_avp->set_addrmap(AS_PROGRAM, &s10_state::avp_mem);
	m_avp->set_addrmap(AS_IO, &s10_state::avp_io);
	m_avp->set_daisy_config(avp_daisy);

	Z80(config, m_afc, MASTER / 4);
	m_afc->set_addrmap(AS_PROGRAM, &s10_state::afc_mem);
	m_afc->set_addrmap(AS_IO, &s10_state::afc_io);
	m_afc->set_daisy_config(afc_daisy);

	config.set_maximum_quantum(attotime::from_hz(60 * 100));

	// with a daisy chain the Z80 recomputes its IRQ line from the chain on every
	// change; an input merger would defer updates and leave a stale request
	// that gets acknowledged with no vector

	Z80CTC(config, m_vctc, MASTER / 4);
	m_vctc->intr_callback().set_inputline(m_avp, INPUT_LINE_IRQ0);

	Z80CTC(config, m_pctc, MASTER / 4);
	m_pctc->intr_callback().set_inputline(m_avp, INPUT_LINE_IRQ0);

	Z80DART(config, m_dart, MASTER / 4);
	m_dart->out_int_callback().set_inputline(m_avp, INPUT_LINE_IRQ0);

	nvram_device &nvram(NVRAM(config, "nvram"));
	nvram.set_base(m_nvr, sizeof(m_nvr));
	nvram.set_custom_handler(FUNC(s10_state::nvr_default));

	I8251(config, m_kbd, MASTER / 8);

	// keyboard: 8251 async x16 on a 9.4 kHz clock (~590 baud), 8 bits odd parity
	clock_device &kbd_clock(CLOCK(config, "kbd_clock", 9400));
	kbd_clock.signal_handler().set(m_kbd, FUNC(i8251_device::write_rxc));
	kbd_clock.signal_handler().append(m_kbd, FUNC(i8251_device::write_txc));

	Z80CTC(config, m_fctc, MASTER / 4);
	m_fctc->intr_callback().set_inputline(m_afc, INPUT_LINE_IRQ0);

	FD1793(config, m_fdc, 8_MHz_XTAL / 8);
	m_fdc->intrq_wr_callback().set(FUNC(s10_state::fdc_intrq_w));
	m_fdc->drq_wr_callback().set(FUNC(s10_state::fdc_drq_w));
	FLOPPY_CONNECTOR(config, m_floppy[0], s10_floppies, "525qd", floppy_image_device::default_mfm_floppy_formats).enable_sound(true);
	FLOPPY_CONNECTOR(config, m_floppy[1], s10_floppies, "525qd", floppy_image_device::default_mfm_floppy_formats).enable_sound(true);

	HARDDISK(config, m_hdd);
	m_hdd->set_device_load(FUNC(s10_state::hdd_load));

	SCREEN(config, m_screen, SCREEN_TYPE_RASTER);
	m_screen->set_refresh_hz(60);
	m_screen->set_size(1600, MAIN_SCANS + 12);
	m_screen->set_visarea_full();
	m_screen->set_screen_update(FUNC(s10_state::screen_update));
	m_screen->set_palette("palette");
	m_screen->screen_vblank().set(FUNC(s10_state::vblank_w));

	PALETTE(config, m_palette, palette_device::MONOCHROME_HIGHLIGHT);

	SPEAKER(config, "mono").front_center();
	BEEP(config, m_beep, 1000).add_route(ALL_OUTPUTS, "mono", 0.25); // pitch not known
}


ROM_START( s10 )
	ROM_REGION( 0x2000, "avp", 0 )
	ROM_LOAD( "012560_a0.bin", 0x0000, 0x2000, CRC(078cdfed) SHA1(8607e632a438831c989d5812ac829aa4b4298596) )

	ROM_REGION( 0x800, "afc", 0 )
	ROM_LOAD( "012640_a0.bin", 0x0000, 0x0800, CRC(d23a15b8) SHA1(684a4719a0124cda889eb1e57b66dfaa938eed7a) )
ROM_END

} // anonymous namespace


//    YEAR  NAME  PARENT  COMPAT  MACHINE  INPUT  CLASS      INIT        COMPANY           FULLNAME     FLAGS
COMP( 1983, s10,  0,      0,      s10,     s10,   s10_state, empty_init, "MAI Basic Four", "System S/10", MACHINE_IMPERFECT_GRAPHICS ) // no 132 column mode
