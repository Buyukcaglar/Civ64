/*
 * psnes_machine.c - a SNES without its sound unit (psnes_machine.h; OPT-GFX-SNES-03, docs/snes-graphics-record.md
 * 10). The memory map, the registers 4016h..437Fh, the DMA and H-blank DMA protocols, the NMI, the timer IRQ and
 * the frame of 262 lines of 1,364 master cycles are the hardware's (hardware fact); the HiROM mapping is the
 * cartridge's board (its header: map mode 31h).
 */
#include <string.h>

#include "psnes_machine.h"

enum { LINE_CYCLES = 1364, LINES = 262, VBLANK_LINE = 225 };

/* the file offsets of the game's two sound entry points (C0:031C the request dispatcher, C0:04E4 the transfer of
 * the sound program; docs/snes-audio-record.md), read as RTL so that the game never waits on the sound unit */
#define SOUND_DISPATCH 0x00031Cu
#define SOUND_UPLOAD 0x0004E4u

static void cyc(PsnesMachine *m, int n)
{
    m->master += (uint64_t)n;
    m->line_cycle += n;
}

static uint8_t rom_at(const PsnesMachine *m, uint32_t off)
{
    off &= 0x3FFFFFu;
    if (off >= 0x200000u) off -= 0x200000u;
    if (off >= m->rom_size) {
        if (m->rom_size <= 0x100000u) return 0;
        off = 0x100000u + (off - 0x100000u) % (m->rom_size - 0x100000u);
    }
    if (off == SOUND_DISPATCH || off == SOUND_UPLOAD) return 0x6B;
    return m->rom[off];
}

static uint8_t io_read(PsnesMachine *m, uint16_t a)
{
    int ok;
    uint8_t v;
    if (a >= 0x2140 && a < 0x2180) return (a & 3u) == 0u ? 0xAA : (a & 3u) == 1u ? 0xBB : 0;   /* no sound unit */
    switch (a) {
    case 0x2137: m->ophct = (uint16_t)(m->line_cycle / 4); m->opvct = (uint16_t)m->line; return m->mdr;
    case 0x213C:
        v = m->ophct_ff ? (uint8_t)(m->ophct >> 8 & 1u) : (uint8_t)m->ophct;
        m->ophct_ff ^= 1u;
        return v;
    case 0x213D:
        v = m->opvct_ff ? (uint8_t)(m->opvct >> 8 & 1u) : (uint8_t)m->opvct;
        m->opvct_ff ^= 1u;
        return v;
    case 0x213E: return 0x01;
    case 0x213F: m->ophct_ff = m->opvct_ff = 0; return 0x03;
    case 0x2180: v = m->wram[m->wmadd & 0x1FFFFu]; m->wmadd = (m->wmadd + 1u) & 0x1FFFFu; return v;
    default: break;
    }
    v = psnes_ppu_read(&m->ppu, a, &ok);
    return ok ? v : m->mdr;
}

static void io_write(PsnesMachine *m, uint16_t a, uint8_t v)
{
    if (a >= 0x2140 && a < 0x2180) return;
    switch (a) {
    case 0x2180: m->wram[m->wmadd & 0x1FFFFu] = v; m->wmadd = (m->wmadd + 1u) & 0x1FFFFu; return;
    case 0x2181: m->wmadd = (m->wmadd & 0x1FF00u) | v; return;
    case 0x2182: m->wmadd = (m->wmadd & 0x100FFu) | (uint32_t)v << 8; return;
    case 0x2183: m->wmadd = (m->wmadd & 0x0FFFFu) | (uint32_t)(v & 1u) << 16; return;
    default: break;
    }
    if (a <= 0x2133) psnes_ppu_write(&m->ppu, a, v);
}

static void run_dma(PsnesMachine *m, uint8_t en);

static uint8_t reg_read(PsnesMachine *m, uint16_t a)
{
    uint8_t v;
    if (a == 0x4016) {
        v = (uint8_t)((m->ser1 >> 15) & 1u);
        m->ser1 = (uint16_t)(m->ser1 << 1 | 1u);
        return (uint8_t)((m->mdr & 0xFCu) | v);
    }
    if (a == 0x4017) return (uint8_t)((m->mdr & 0xE0u) | 0x1Cu);
    if (a >= 0x4300 && a < 0x4380) return m->dma[(a >> 4) & 7u][a & 15u];
    switch (a) {
    case 0x4210: v = (uint8_t)((m->nmi_flag ? 0x80u : 0u) | 0x02u); m->nmi_flag = 0; return v;
    case 0x4211: v = (uint8_t)(m->irq_flag ? 0x80u : 0u); m->irq_flag = 0; m->cp.irq = 0; return v;
    case 0x4212: {
        int hc = m->line_cycle / 4;
        return (uint8_t)((m->vblank ? 0x80u : 0u) | ((hc < 22 || hc > 277) ? 0x40u : 0u) | (m->autojoy_busy ? 1u : 0u));
    }
    case 0x4213: return 0xFF;
    case 0x4214: return (uint8_t)m->rddiv;
    case 0x4215: return (uint8_t)(m->rddiv >> 8);
    case 0x4216: return (uint8_t)m->rdmpy;
    case 0x4217: return (uint8_t)(m->rdmpy >> 8);
    case 0x4218: return (uint8_t)m->joy1;
    case 0x4219: return (uint8_t)(m->joy1 >> 8);
    case 0x421A: case 0x421B: case 0x421C: case 0x421D: case 0x421E: case 0x421F: return 0;
    default: return m->mdr;
    }
}

static void reg_write(PsnesMachine *m, uint16_t a, uint8_t v)
{
    if (a == 0x4016) {
        if (v & 1u) m->ser1 = m->pad;
        return;
    }
    if (a >= 0x4300 && a < 0x4380) {
        m->dma[(a >> 4) & 7u][a & 15u] = v;
        return;
    }
    switch (a) {
    case 0x4200:
        if (!(m->nmitimen & 0x80u) && (v & 0x80u) && m->nmi_flag) m->cp.nmi = 1;
        m->nmitimen = v;
        if (!(v & 0x30u)) {
            m->irq_flag = 0;
            m->cp.irq = 0;
        }
        break;
    case 0x4202: m->wrmpya = v; break;
    case 0x4203: m->wrmpyb = v; m->rdmpy = (uint16_t)(m->wrmpya * m->wrmpyb); m->rddiv = v; break;
    case 0x4204: m->wrdiv = (uint16_t)((m->wrdiv & 0xFF00u) | v); break;
    case 0x4205: m->wrdiv = (uint16_t)((m->wrdiv & 0x00FFu) | (unsigned)v << 8); break;
    case 0x4206:
        if (v == 0) {
            m->rddiv = 0xFFFF;
            m->rdmpy = m->wrdiv;
        } else {
            m->rddiv = (uint16_t)(m->wrdiv / v);
            m->rdmpy = (uint16_t)(m->wrdiv % v);
        }
        break;
    case 0x4207: m->htime = (uint16_t)((m->htime & 0x100u) | v); break;
    case 0x4208: m->htime = (uint16_t)((m->htime & 0xFFu) | (v & 1u) << 8); break;
    case 0x4209: m->vtime = (uint16_t)((m->vtime & 0x100u) | v); break;
    case 0x420A: m->vtime = (uint16_t)((m->vtime & 0xFFu) | (v & 1u) << 8); break;
    case 0x420B: run_dma(m, v); break;
    case 0x420C: m->hdmaen = v; break;
    case 0x420D: m->memsel = v; break;
    default: break;
    }
}

static uint8_t mem_read(PsnesMachine *m, uint32_t addr, int *cost)
{
    uint8_t bank = (uint8_t)(addr >> 16);
    uint16_t a = (uint16_t)addr;
    int fast = (bank & 0x80u) && (m->memsel & 1u) ? 6 : 8;
    if ((bank & 0x40u) == 0u) {
        if (a < 0x2000) { *cost = 8; return m->wram[a]; }
        if (a < 0x4000) { *cost = 6; return (a >= 0x2100 && a < 0x2200) ? io_read(m, a) : m->mdr; }
        if (a < 0x4200) { *cost = 12; return reg_read(m, a); }
        if (a < 0x6000) { *cost = 6; return reg_read(m, a); }
        if (a < 0x8000) {
            *cost = 8;
            if ((bank & 0x7Fu) >= 0x20u) return m->sram[(((uint32_t)(bank & 0x1Fu) << 13) | (a - 0x6000u)) & 0x7FFFu];
            return m->mdr;
        }
        *cost = fast;
        return rom_at(m, (uint32_t)(bank & 0x3Fu) << 16 | a);
    }
    if (bank == 0x7E || bank == 0x7F) { *cost = 8; return m->wram[(uint32_t)(bank & 1u) << 16 | a]; }
    *cost = fast;
    return rom_at(m, (uint32_t)(bank & 0x3Fu) << 16 | a);
}

static void bus_store(PsnesMachine *m, uint32_t addr, uint8_t v, int *cost)
{
    uint8_t bank = (uint8_t)(addr >> 16);
    uint16_t a = (uint16_t)addr;
    *cost = 8;
    if ((bank & 0x40u) == 0u) {
        if (a < 0x2000) { m->wram[a] = v; return; }
        if (a < 0x4000) { *cost = 6; if (a >= 0x2100 && a < 0x2200) io_write(m, a, v); return; }
        if (a < 0x4200) { *cost = 12; reg_write(m, a, v); return; }
        if (a < 0x6000) { *cost = 6; reg_write(m, a, v); return; }
        if (a < 0x8000 && (bank & 0x7Fu) >= 0x20u) m->sram[(((uint32_t)(bank & 0x1Fu) << 13) | (a - 0x6000u)) & 0x7FFFu] = v;
        return;
    }
    if (bank == 0x7E || bank == 0x7F) m->wram[(uint32_t)(bank & 1u) << 16 | a] = v;
}

uint8_t psnes_bus_read(PsnesMachine *m, uint32_t addr)
{
    int cost;
    uint8_t v = mem_read(m, addr & 0xFFFFFFu, &cost);
    cyc(m, cost);
    m->mdr = v;
    return v;
}

void psnes_bus_write(PsnesMachine *m, uint32_t addr, uint8_t v)
{
    int cost;
    m->mdr = v;
    bus_store(m, addr & 0xFFFFFFu, v, &cost);
    cyc(m, cost);
}

void psnes_bus_idle(PsnesMachine *m)
{
    cyc(m, 6);
}

/* the B-bus offsets of each transfer mode's bytes, and the H-blank unit sizes */
static const uint8_t k_pat[8][4] = {{0, 0, 0, 0}, {0, 1, 0, 1}, {0, 0, 0, 0}, {0, 0, 1, 1},
                                    {0, 1, 2, 3}, {0, 1, 0, 1}, {0, 0, 0, 0}, {0, 0, 1, 1}};
static const uint8_t k_len[8] = {1, 2, 2, 4, 4, 4, 2, 4};

static void run_dma(PsnesMachine *m, uint8_t en)
{
    unsigned ch;
    for (ch = 0; ch < 8u; ch++) {
        uint8_t *r = m->dma[ch], mode, bbad;
        uint16_t a1;
        uint32_t count, i, das;
        int cost;
        if (!(en & (1u << ch))) continue;
        mode = r[0] & 7u;
        bbad = r[1];
        a1 = (uint16_t)(r[2] | r[3] << 8);
        das = (uint32_t)(r[5] | r[6] << 8);
        count = das != 0u ? das : 0x10000u;
        for (i = 0; i < count; i++) {
            uint16_t b = (uint16_t)(0x2100u | ((bbad + k_pat[mode][i & 3u]) & 0xFFu));
            uint32_t aa = (uint32_t)r[4] << 16 | a1;
            if (r[0] & 0x80u) bus_store(m, aa, io_read(m, b), &cost);
            else io_write(m, b, mem_read(m, aa, &cost));
            if (!(r[0] & 0x08u)) a1 = (uint16_t)((r[0] & 0x10u) ? a1 - 1u : a1 + 1u);
            cyc(m, 8);
        }
        r[2] = (uint8_t)a1;
        r[3] = (uint8_t)(a1 >> 8);
        r[5] = r[6] = 0;
        cyc(m, 8);
    }
}

static uint8_t hdma_byte(PsnesMachine *m, uint32_t a)
{
    int cost;
    return mem_read(m, a, &cost);
}

static void hdma_init(PsnesMachine *m)
{
    unsigned ch;
    for (ch = 0; ch < 8u; ch++) {
        uint8_t *r = m->dma[ch];
        uint16_t a2a;
        m->hdma_term[ch] = 1;
        if (!(m->hdmaen & (1u << ch))) continue;
        a2a = (uint16_t)(r[2] | r[3] << 8);
        r[10] = hdma_byte(m, (uint32_t)r[4] << 16 | a2a);
        a2a++;
        if (r[0] & 0x40u) {
            r[5] = hdma_byte(m, (uint32_t)r[4] << 16 | a2a);
            r[6] = hdma_byte(m, (uint32_t)r[4] << 16 | (uint16_t)(a2a + 1u));
            a2a = (uint16_t)(a2a + 2u);
        }
        r[8] = (uint8_t)a2a;
        r[9] = (uint8_t)(a2a >> 8);
        m->hdma_term[ch] = r[10] == 0;
        m->hdma_do[ch] = 1;
    }
}

static void hdma_line(PsnesMachine *m)
{
    unsigned ch;
    for (ch = 0; ch < 8u; ch++) {
        uint8_t *r = m->dma[ch], mode = r[0] & 7u;
        uint16_t a2a = (uint16_t)(r[8] | r[9] << 8);
        if (!(m->hdmaen & (1u << ch)) || m->hdma_term[ch]) continue;
        if (m->hdma_do[ch]) {
            unsigned k;
            for (k = 0; k < k_len[mode]; k++) {
                uint8_t v;
                if (r[0] & 0x40u) {
                    uint16_t das = (uint16_t)(r[5] | r[6] << 8);
                    v = hdma_byte(m, (uint32_t)r[7] << 16 | das);
                    das++;
                    r[5] = (uint8_t)das;
                    r[6] = (uint8_t)(das >> 8);
                } else {
                    v = hdma_byte(m, (uint32_t)r[4] << 16 | a2a);
                    a2a++;
                }
                io_write(m, (uint16_t)(0x2100u | ((r[1] + k_pat[mode][k]) & 0xFFu)), v);
            }
            cyc(m, 8 * k_len[mode]);
        }
        r[10]--;
        m->hdma_do[ch] = (r[10] & 0x80u) != 0u;
        if ((r[10] & 0x7Fu) == 0u) {
            r[10] = hdma_byte(m, (uint32_t)r[4] << 16 | a2a);
            a2a++;
            if (r[0] & 0x40u) {
                r[5] = hdma_byte(m, (uint32_t)r[4] << 16 | a2a);
                r[6] = hdma_byte(m, (uint32_t)r[4] << 16 | (uint16_t)(a2a + 1u));
                a2a = (uint16_t)(a2a + 2u);
            }
            if (r[10] == 0) m->hdma_term[ch] = 1;
            m->hdma_do[ch] = 1;
        }
        r[8] = (uint8_t)a2a;
        r[9] = (uint8_t)(a2a >> 8);
    }
}

static void start_line(PsnesMachine *m)
{
    m->irq_fired = 0;
    if (m->line == 0) {
        m->vblank = 0;
        m->nmi_flag = 0;
        hdma_init(m);
        m->ppu.mosaic_start = 1;
    }
    if (m->line == VBLANK_LINE) {
        m->vblank = 1;
        m->nmi_flag = 1;
        psnes_ppu_vblank(&m->ppu);
        if (m->nmitimen & 0x80u) m->cp.nmi = 1;
        if (m->nmitimen & 1u) {
            m->joy1 = m->pad;
            m->autojoy_busy = 1;
        }
        m->frame++;
        m->frame_done = 1;
    }
    if (m->line == VBLANK_LINE + 3) m->autojoy_busy = 0;
}

static void end_line(PsnesMachine *m)
{
    if (m->px != NULL && m->line >= 1 && m->line <= PSNES_PPU_LINES)
        psnes_ppu_line(&m->ppu, m->line, m->px + (m->line - 1) * PSNES_PPU_W);
    if (m->line < VBLANK_LINE) hdma_line(m);
}

static void lines(PsnesMachine *m)
{
    while (m->line_cycle >= LINE_CYCLES) {
        m->line_cycle -= LINE_CYCLES;
        end_line(m);
        if (++m->line == LINES) m->line = 0;
        start_line(m);
    }
}

static void check_irq(PsnesMachine *m)
{
    int mode = (m->nmitimen >> 4) & 3, hc = m->line_cycle / 4, fire;
    if (m->irq_fired || mode == 0) return;
    if (mode == 1) fire = hc >= m->htime;
    else if (mode == 2) fire = m->line == m->vtime;
    else fire = m->line == m->vtime && hc >= m->htime;
    if (fire) {
        m->irq_fired = 1;
        m->irq_flag = 1;
        m->cp.irq = 1;
    }
}

void psnes_machine_reset(PsnesMachine *m, const uint8_t *rom, uint32_t size)
{
    memset(m, 0, sizeof *m);
    m->rom = rom;
    m->rom_size = size;
    m->cp.bus = m;
    psnes_ppu_reset(&m->ppu);
    memset(m->wram, 0x55, sizeof m->wram);
    start_line(m);
    m->frame = 0;
    m->frame_done = 0;
    psnes_cpu_reset(&m->cp);
}

int psnes_machine_frame(PsnesMachine *m, uint32_t *px)
{
    m->px = px;
    m->stopped_at = 0;
    m->frame_done = 0;
    while (!m->frame_done) {
        if (m->stop_pc != 0u && ((uint32_t)m->cp.pbr << 16 | m->cp.pc) == m->stop_pc && !m->cp.waiting &&
            !m->cp.stopped) {
            m->stopped_at = 1;
            m->px = NULL;
            return 0;
        }
        check_irq(m);
        psnes_cpu_step(&m->cp);
        lines(m);
    }
    m->px = NULL;
    return 1;
}
