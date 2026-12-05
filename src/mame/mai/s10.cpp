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
sectors). BB/M 9.3D splits it in two discs from sector 300h and ends at
sector A0E0h (10543104 bytes); it sends 321 cylinders x 4 heads.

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
	u8 m_sasi_buf[256]{};
	u16 m_sasi_pos = 0;
	u16 m_sasi_len = 0;
	u32 m_sasi_lba = 0;
	u16 m_sasi_blocks = 0;
	u8 m_sasi_status = 0;
	u8 m_sasi_sense = 0;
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
// parity at about 590 baud, to the 8251. Printable keys send ASCII; the rest,
// as measured against the personality: 81 Escape, BB Tab, F1 Backspace,
// 90-9F PF1-PF16, E0-E3 cursor left/right/up/down, E8/E9 clear
// screen/foreground, B0-BE keypad, A0
// keypad Return, 88/8A Caps Lock on/off (the keyboard itself shifts letters),
// 86 repeat while a key is held.

struct s10_key { u8 normal, shifted; };

const s10_key s10_keymap[8][16] =
{
	{ {'1','!'}, {'2','@'}, {'3','#'}, {'4','$'}, {'5','%'}, {'6','^'}, {'7','&'}, {'8','*'},
	  {'9','('}, {'0',')'}, {'-','_'}, {'=','+'}, {'`','~'}, {0xf1,0xf1}, {0xbb,0xbb}, {0x81,0x81} },
	{ {'q','Q'}, {'w','W'}, {'e','E'}, {'r','R'}, {'t','T'}, {'y','Y'}, {'u','U'}, {'i','I'},
	  {'o','O'}, {'p','P'}, {'[','{'}, {']','}'}, {'\\','|'}, {0x0d,0x0d}, {0x7f,0x7f}, {0,0} },
	{ {'a','A'}, {'s','S'}, {'d','D'}, {'f','F'}, {'g','G'}, {'h','H'}, {'j','J'}, {'k','K'},
	  {'l','L'}, {';',':'}, {'\'','"'}, {' ',' '}, {0,0}, {0,0}, {0,0}, {0,0} },
	{ {'z','Z'}, {'x','X'}, {'c','C'}, {'v','V'}, {'b','B'}, {'n','N'}, {'m','M'}, {',','<'},
	  {'.','>'}, {'/','?'}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0} },
	{ {0x90,0x98}, {0x91,0x99}, {0x92,0x9a}, {0x93,0x9b}, {0x94,0x9c}, {0x95,0x9d}, {0x96,0x9e}, {0x97,0x9f},
	  {0xe8,0xe8}, {0xe9,0xe9}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0} },
	{ {0xe2,0xe2}, {0xe3,0xe3}, {0xe0,0xe0}, {0xe1,0xe1}, {0xb0,0xb0}, {0xb1,0xb1}, {0xb2,0xb2}, {0xb3,0xb3},
	  {0xb4,0xb4}, {0xb5,0xb5}, {0xb6,0xb6}, {0xb7,0xb7}, {0xb8,0xb8}, {0xb9,0xb9}, {0xbe,0xbe}, {0xbd,0xbd} },
	{ {0xbc,0xbc}, {0xa0,0xa0}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0},
	  {0,0}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0} },
	{ {0,0}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0},
	  {0,0}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0} },
};

void s10_state::kbd_push(u8 code)
{
	if (m_kbd_count < std::size(m_kbd_fifo))
		m_kbd_fifo[(m_kbd_head + m_kbd_count++) % std::size(m_kbd_fifo)] = code;
}

TIMER_CALLBACK_MEMBER(s10_state::kbd_scan)
{
	u16 const mods = m_keys[7]->read();
	bool const shift = mods & 0x03;
	bool const ctrl = mods & 0x0c;
	bool const caps = BIT(mods, 4);
	if (caps != BIT(m_key_state[7], 4))
		kbd_push(caps ? 0x88 : 0x8a);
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
			s10_key const &k = s10_keymap[row][bit];
			u8 code = shift ? k.shifted : k.normal;
			if (code == 0)
				continue;
			if (caps && code >= 'a' && code <= 'z')
				code -= 0x20;
			if (ctrl && code >= 0x40 && code < 0x80)
				code &= 0x1f;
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
	return (m_fdc_drq ? 0 : 0x80) | (m_fdc_irq ? 0x01 : 0);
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


// Hard disk interface, as BB/M 9.3D drives it (polled, PIO interrupts off).
// Port A (80) is the SASI data bus. Port B (81) in: bit 0 BUSY, 1 REQ, 3 MSG
// (deduced), 5 C/D, 6 I/O; out: bit 2 (deduced: RST) and bit 4 SEL. The
// board holds the Z80 in WAIT until REQ, so whole blocks go with blind
// OTIR/INIR; here the controller is always ready. The PIO control words
// (mode 2 on A, bit mode on B) are accepted and ignored.
// SASI commands follow the Xebec S1410 (manual tables 7-12 to 7-15): 6 byte
// DCB, 256 byte sectors, two completion bytes, 4 bytes of sense.

std::error_condition s10_state::hdd_load(device_image_interface &image)
{
	if (!m_hdd->set_block_size(256))
		return image_error::INVALIDIMAGE;
	auto const &info = m_hdd->get_info();
	m_hd_sectors = image.is_filetype("chd") ? info.cylinders * info.heads * info.sectors : image.length() / 256;
	return std::error_condition();
}

u8 s10_state::hd_r(offs_t offset)
{
	if (!m_hdd->exists())
		return 0xff;

	u8 const p = m_sasi_phase;
	if (offset == 1)
		return (m_pio_b & 0x14)
			| (p != SASI_FREE ? 0x03 : 0)
			| (p == SASI_MESSAGE ? 0x08 : 0)
			| ((p == SASI_COMMAND || p >= SASI_STATUS) ? 0x20 : 0)
			| ((p == SASI_DATA_IN || p >= SASI_STATUS) ? 0x40 : 0);
	if (offset != 0)
		return 0xff;

	bool const fx = !machine().side_effects_disabled();
	switch (p)
	{
	case SASI_DATA_IN:
	{
		u8 const data = m_sasi_buf[m_sasi_pos];
		if (fx && ++m_sasi_pos == m_sasi_len)
		{
			if (--m_sasi_blocks)
			{
				m_sasi_lba++;
				if (sasi_sector(false))
					m_sasi_pos = 0;
			}
			else
				sasi_end(0);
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
	default:
		return m_pio_a;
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
			m_sasi_buf[m_sasi_pos++] = data;
			if (m_sasi_pos == m_sasi_len)
			{
				if (m_sasi_cmd[0] == 0x0a)
				{
					if (!sasi_sector(true))
						break;
					if (--m_sasi_blocks)
					{
						m_sasi_lba++;
						m_sasi_pos = 0;
						break;
					}
				}
				else
					LOGMASKED(LOG_IO, "HD drive parameters %02x %02x %02x %02x %02x %02x %02x %02x\n",
							m_sasi_buf[0], m_sasi_buf[1], m_sasi_buf[2], m_sasi_buf[3], m_sasi_buf[4], m_sasi_buf[5], m_sasi_buf[6], m_sasi_buf[7]);
				sasi_end(0);
			}
		}
		break;

	case 1:
		if (BIT(data, 2))
			m_sasi_phase = SASI_FREE;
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
	m_sasi_lba = (c[1] & 0x1f) << 16 | c[2] << 8 | c[3];
	m_sasi_blocks = c[4] ? c[4] : 256;
	m_sasi_pos = 0;
	bool const lun1 = BIT(c[1], 5);
	LOGMASKED(LOG_IO, "HD command %02x %02x %02x %02x %02x %02x\n", c[0], c[1], c[2], c[3], c[4], c[5]);

	switch (c[0])
	{
	case 0x03: // request sense
		m_sasi_buf[0] = m_sasi_sense;
		m_sasi_buf[1] = (c[1] & 0x20) | (m_sasi_lba >> 16 & 0x1f);
		m_sasi_buf[2] = m_sasi_lba >> 8;
		m_sasi_buf[3] = m_sasi_lba;
		m_sasi_sense = 0;
		m_sasi_blocks = 1;
		m_sasi_len = 4;
		m_sasi_phase = SASI_DATA_IN;
		return;

	case 0x0c: // initialize drive characteristics
		m_sasi_blocks = 1;
		m_sasi_len = 8;
		m_sasi_phase = SASI_DATA_OUT;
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
	case 0x05: // check track format
	case 0x0b: // seek
	case 0xe3: // drive diagnostic
		sasi_end(m_sasi_lba < m_hd_sectors || c[0] < 2 || c[0] == 0xe3 ? 0 : 0x21);
		break;

	case 0x04: // format drive
	case 0x06: // format track
	case 0x07: // format bad track
	{
		// the data pattern a real controller writes is not known
		if (c[0] == 0x04)
			m_sasi_lba = 0;
		else
			m_sasi_lba &= ~31;
		u32 const end = c[0] == 0x04 ? m_hd_sectors : m_sasi_lba + 32;
		if (end > m_hd_sectors)
		{
			sasi_end(0x21);
			break;
		}
		std::fill(std::begin(m_sasi_buf), std::end(m_sasi_buf), 0);
		for ( ; m_sasi_lba < end; m_sasi_lba++)
			if (!sasi_sector(true))
				return;
		sasi_end(0);
		break;
	}

	case 0x08: // read
	case 0x0a: // write
		if (m_sasi_lba + m_sasi_blocks > m_hd_sectors)
			sasi_end(0x21);
		else if (c[0] == 0x0a)
		{
			m_sasi_len = 256;
			m_sasi_phase = SASI_DATA_OUT;
		}
		else if (sasi_sector(false))
		{
			m_sasi_len = 256;
			m_sasi_phase = SASI_DATA_IN;
		}
		break;

	default:
		sasi_end(0x20); // invalid command
		break;
	}
}

bool s10_state::sasi_sector(bool write)
{
	if (write ? m_hdd->write(m_sasi_lba, m_sasi_buf) : m_hdd->read(m_sasi_lba, m_sasi_buf))
		return true;
	sasi_end(0x14); // sector not found
	return false;
}

void s10_state::sasi_end(u8 sense)
{
	u8 const op = m_sasi_cmd[0];
	if (op != 0x03)
		m_sasi_sense = sense | ((op >= 0x04 && op <= 0x0b) ? 0x80 : 0);
	m_sasi_status = (m_sasi_cmd[1] & 0x20) | (sense ? 0x02 : 0);
	m_sasi_phase = SASI_STATUS;
}


// Display (high level: walks the video display table like the DMA does)
//
// Font: 12 bytes per character, bits 7-1 are the 7 dots of a 10 dot cell and
// bit 0 shifts the row half a dot to the left. With font byte bit 0 set
// (graphics) bits 2-1 also light the 3 spacing dots so lines join.
// Line data: below A0 characters (80-9F show glyphs 00-1F of the half), A0-BF
// not decoded, C0 ends the line, Dx selects the font (bit 2 = upper 128
// glyphs, bit 0 = graphics), Ex sets attributes for what follows (bit 0
// reverse, 1 underline, 2 blink, 3 bold); in the line header Fx means double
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
			if (BIT(attr, 2) && blink_off)
				mask = 0;
			if (BIT(attr, 0))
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
	int const level = 0x50 + 0x18 * (m_ctl & 7);
	m_palette->set_pen_color(1, rgb_t(level, level, level));
	m_palette->set_pen_color(2, rgb_t(std::min(level + 0x40, 0xff), std::min(level + 0x40, 0xff), std::min(level + 0x40, 0xff)));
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
	PORT_BIT(0x4000, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_DEL) PORT_CHAR(UCHAR_MAMEKEY(DEL)) PORT_NAME("Delete")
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
	PORT_BIT(0x0001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F1) PORT_CHAR(UCHAR_MAMEKEY(F1)) PORT_NAME("PF1 / PF9")
	PORT_BIT(0x0002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F2) PORT_CHAR(UCHAR_MAMEKEY(F2)) PORT_NAME("PF2 / PF10")
	PORT_BIT(0x0004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F3) PORT_CHAR(UCHAR_MAMEKEY(F3)) PORT_NAME("PF3 / PF11")
	PORT_BIT(0x0008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F4) PORT_CHAR(UCHAR_MAMEKEY(F4)) PORT_NAME("PF4 / PF12")
	PORT_BIT(0x0010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F5) PORT_CHAR(UCHAR_MAMEKEY(F5)) PORT_NAME("PF5 / PF13")
	PORT_BIT(0x0020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F6) PORT_CHAR(UCHAR_MAMEKEY(F6)) PORT_NAME("PF6 / PF14")
	PORT_BIT(0x0040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F7) PORT_CHAR(UCHAR_MAMEKEY(F7)) PORT_NAME("PF7 / PF15")
	PORT_BIT(0x0080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F8) PORT_CHAR(UCHAR_MAMEKEY(F8)) PORT_NAME("PF8 / PF16")
	PORT_BIT(0x0100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F9) PORT_CHAR(UCHAR_MAMEKEY(F9)) PORT_NAME("Clear Screen")
	PORT_BIT(0x0200, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_F10) PORT_CHAR(UCHAR_MAMEKEY(F10)) PORT_NAME("Clear Foreground")
	PORT_BIT(0xfc00, IP_ACTIVE_HIGH, IPT_UNUSED)

	PORT_START("ROW5")
	PORT_BIT(0x0001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_UP) PORT_CHAR(UCHAR_MAMEKEY(UP))
	PORT_BIT(0x0002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_DOWN) PORT_CHAR(UCHAR_MAMEKEY(DOWN))
	PORT_BIT(0x0004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_LEFT) PORT_CHAR(UCHAR_MAMEKEY(LEFT))
	PORT_BIT(0x0008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_RIGHT) PORT_CHAR(UCHAR_MAMEKEY(RIGHT))
	PORT_BIT(0x0010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_0_PAD) PORT_CHAR(UCHAR_MAMEKEY(0_PAD))
	PORT_BIT(0x0020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_1_PAD) PORT_CHAR(UCHAR_MAMEKEY(1_PAD))
	PORT_BIT(0x0040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_2_PAD) PORT_CHAR(UCHAR_MAMEKEY(2_PAD))
	PORT_BIT(0x0080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_3_PAD) PORT_CHAR(UCHAR_MAMEKEY(3_PAD))
	PORT_BIT(0x0100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_4_PAD) PORT_CHAR(UCHAR_MAMEKEY(4_PAD))
	PORT_BIT(0x0200, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_5_PAD) PORT_CHAR(UCHAR_MAMEKEY(5_PAD))
	PORT_BIT(0x0400, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_6_PAD) PORT_CHAR(UCHAR_MAMEKEY(6_PAD))
	PORT_BIT(0x0800, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_7_PAD) PORT_CHAR(UCHAR_MAMEKEY(7_PAD))
	PORT_BIT(0x1000, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_8_PAD) PORT_CHAR(UCHAR_MAMEKEY(8_PAD))
	PORT_BIT(0x2000, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_9_PAD) PORT_CHAR(UCHAR_MAMEKEY(9_PAD))
	PORT_BIT(0x4000, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_DEL_PAD) PORT_CHAR(UCHAR_MAMEKEY(DEL_PAD))
	PORT_BIT(0x8000, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_MINUS_PAD) PORT_CHAR(UCHAR_MAMEKEY(MINUS_PAD))

	PORT_START("ROW6")
	PORT_BIT(0x0001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_PLUS_PAD) PORT_CHAR(UCHAR_MAMEKEY(PLUS_PAD)) PORT_NAME("Keypad ,")
	PORT_BIT(0x0002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_ENTER_PAD) PORT_CHAR(UCHAR_MAMEKEY(ENTER_PAD))
	PORT_BIT(0xfffc, IP_ACTIVE_HIGH, IPT_UNUSED)

	PORT_START("ROW7")
	PORT_BIT(0x0001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_LSHIFT) PORT_CHAR(UCHAR_SHIFT_1)
	PORT_BIT(0x0002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_RSHIFT)
	PORT_BIT(0x0004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_LCONTROL) PORT_CHAR(UCHAR_SHIFT_2)
	PORT_BIT(0x0008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_RCONTROL)
	PORT_BIT(0x0010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(KEYCODE_CAPSLOCK) PORT_TOGGLE PORT_NAME("Caps Lock")
	PORT_BIT(0xffe0, IP_ACTIVE_HIGH, IPT_UNUSED)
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
