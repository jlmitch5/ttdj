// Execute the exported ASF transfer routines against simulated pipe registers.
// tests/host.c separately exercises application ownership and the clock.
#include "compiler.h"
#include "uhd.h"
#include "diagnostic.h"
#include <stdio.h>
#include <string.h>

#define UHD_PIPE_MAX_TRANS 65536
#define USB_EP_TYPE_ISOCHRONOUS 1
#define AVR32_USBB_UHDMA1_CONTROL_CH_BYTE_LENGTH_OFFSET 16
#define AVR32_USBB_UHDMA1_CONTROL_CH_BYTE_LENGTH_MASK 0xffff0000u
#define AVR32_USBB_UHDMA1_STATUS_CH_BYTE_CNT_OFFSET 16
#define AVR32_USBB_UHDMA1_STATUS_CH_BYTE_CNT_MASK 0xffff0000u
#define AVR32_USBB_UHDMA1_CONTROL_DMAEND_EN_MASK (1u << 0)
#define AVR32_USBB_UHDMA1_CONTROL_EOT_IRQ_EN_MASK (1u << 1)
#define AVR32_USBB_UHDMA1_CONTROL_BUFF_CLOSE_IN_EN_MASK (1u << 2)
#define AVR32_USBB_UHDMA1_CONTROL_EOBUFF_IRQ_EN_MASK (1u << 3)
#define AVR32_USBB_UHDMA1_CONTROL_CH_EN_MASK (1u << 4)
#define AVR32_USBB_UHDMA1_STATUS_EOT_STA_MASK (1u << 0)
#define AVR32_USBB_UHDMA1_STATUS_CH_EN_MASK (1u << 1)
// Preserve the production cast without narrowing a native host pointer.
typedef uintptr_t U32;

static bool bank_irq, ready_irq, ready, frozen, stall, pipe_error;
static unsigned zlp_count, banks, completions;
static uint32_t dma_status, dma_control;
static uhd_trans_status_t result;
static unsigned sent;
#ifdef TTDJ_STAGE8B
static const char *progress;
static bool nak, captured;
static bench_out_snapshot snapshot;
#define Is_uhd_nak_received(p) ((void)(p), nak)

void ecm_out_progress(uint32_t token, const char *step)
{
    assert(token == 47 && !completions);
    progress = step;
}

void ecm_out_timeout(uint32_t token, bench_out_snapshot state)
{
    assert(token == 47 && !completions && !captured);
    captured = true;
    snapshot = state;
}
#endif
#define uhd_get_pipe_size(p) ((void)(p), 64u)
#define uhd_get_pipe_type(p) ((void)(p), 2)
#define uhd_is_pipe_in(p) ((void)(p), false)
#define uhd_is_pipe_out(p) ((void)(p), true)
#define uhd_pipe_dma_set_addr(p, addr) ((void)(p), (void)(addr))
#define uhd_pipe_dma_get_status(p) ((void)(p), dma_status)
#define uhd_pipe_dma_set_control(p, val) ((void)(p), dma_control = (val))
#define uhd_in_request_number(p, n) ((void)(p), (void)(n))
#define uhd_enable_bank_interrupt(p) ((void)(p), bank_irq = true)
#define uhd_disable_bank_interrupt(p) ((void)(p), bank_irq = false)
#define Is_uhd_bank_interrupt_enabled(p) ((void)(p), bank_irq)
#define uhd_nb_busy_bank(p) ((void)(p), banks)
#define uhd_freeze_pipe(p) ((void)(p), frozen = true)
#define uhd_unfreeze_pipe(p) ((void)(p), frozen = false)
#define Is_uhd_pipe_frozen(p) ((void)(p), frozen)
#define uhd_ack_out_ready(p) ((void)(p), ready = false)
#define uhd_raise_out_ready(p) ((void)(p), ready = true)
#define Is_uhd_write_enabled(p) ((void)(p), banks == 0)
#define uhd_enable_out_ready_interrupt(p) ((void)(p), ready_irq = true)
#define uhd_disable_out_ready_interrupt(p) ((void)(p), ready_irq = false)
#define Is_uhd_out_ready_interrupt_enabled(p) ((void)(p), ready_irq)
#define Is_uhd_out_ready(p) ((void)(p), ready)
#define uhd_ack_fifocon(p) ((void)(p), ++zlp_count, ++banks)
#define Is_uhd_stall(p) ((void)(p), stall)
#define uhd_ack_stall(p) ((void)(p), stall = false)
#define Is_uhd_pipe_error(p) ((void)(p), pipe_error)
#define uhd_pipe_get_error(p) ((void)(p), pipe_error = false, UHD_TRANS_CRC)
#define uhd_reset_data_toggle(p) ((void)(p))
#define uhd_reset_pipe(p) ((void)(p), frozen = true, banks = 0)
#define uhd_enable_pipe_bank_autoswitch(p) ((void)(p))
#define uhd_enable_stall_interrupt(p) ((void)(p))
#define uhd_enable_pipe_error_interrupt(p) ((void)(p))
#define uhd_get_configured_address(p) ((void)(p), 1)
#define uhd_get_pipe_endpoint_address(p) ((void)(p), 6)
#define AVR32_USBB_EPT_NUM 2

static void uhd_ep_abort_pipe(uint8_t pipe, uhd_trans_status_t status);
static void uhd_pipe_finish_job(uint8_t pipe, uhd_trans_status_t status);
#include "usbb-out-routines.inc"

static void done(usb_add_t add, usb_ep_t ep, uhd_trans_status_t status,
                 iram_size_t bytes, uint32_t token)
{
    assert(add == 1 && ep == 6 && token == 47 && !uhd_pipe_job[0].busy);
    ++completions;
    result = status;
    sent = bytes;
}

static void start(unsigned size)
{
    static uint8_t bytes[1514];
#ifdef TTDJ_STAGE8B
    progress = NULL;
    captured = nak = false;
#endif
    ready_irq = bank_irq = ready = stall = pipe_error = false;
    dma_status = dma_control = completions = zlp_count = banks = 0;
    uhd_pipe_job[0] = (uhd_pipe_job_t){
        .busy = true, .buf = bytes, .buf_size = size, .token = 47,
        .b_shortpacket = size % 64 == 0, .call_tagged = done
    };
    uhd_pipe_trans_complet(1);
    assert(dma_control >> 16 == size);
    assert(!!(dma_control & AVR32_USBB_UHDMA1_CONTROL_DMAEND_EN_MASK) == (size % 64 != 0));
    assert(!frozen && !ready_irq && !bank_irq && !completions);
}

static void data_drains(void)
{
    banks = 1;
    uhd_pipe_interrupt_dma(1);
    assert(bank_irq && !ready_irq && !completions);
    banks = 0;
    uhd_pipe_interrupt(1);
}

#ifdef TTDJ_STAGE8B
static void expire(const char *step, unsigned busy, bool is_frozen)
{
    uhd_ep_abort_pipe(1, UHD_TRANS_TIMEOUT);
    assert(captured && !strcmp(progress, step) && completions == 1);
    assert(result == UHD_TRANS_TIMEOUT && sent == 64);
    assert(snapshot.banks == busy && snapshot.frozen == is_frozen);
    assert(!bank_irq && !ready_irq && !dma_control);
}

static void test_progress(void)
{
    start(64);
    dma_status = (64u << 16) | AVR32_USBB_UHDMA1_STATUS_CH_EN_MASK;
    expire("DMA", 0, false);
    assert(snapshot.dma_enabled && snapshot.remaining == 64);

    start(64);
    uhd_pipe_interrupt_dma(1);
    banks = 1;
    nak = true;
    expire("BANK", 1, false);
    assert(!snapshot.dma_enabled && !snapshot.remaining && snapshot.nak);

    start(64);
    data_drains();
    expire("READY", 0, true);
    assert(snapshot.writable && snapshot.out_ready && !zlp_count);

    start(64);
    data_drains();
    uhd_pipe_interrupt(1);
    expire("ZLP", 1, false);
    assert(!snapshot.writable && !snapshot.out_ready && zlp_count == 1);
    puts("PASS pre-reset OUT snapshot at DMA, data bank, OUT-ready and ZLP timeouts");
}
#endif

int main(void)
{
#ifdef TTDJ_STAGE8B
    test_progress();
#endif
    const unsigned lengths[] = {60, 63, 64, 65, 128, 1514};
    for (unsigned i = 0; i < sizeof lengths / sizeof *lengths; ++i) {
        unsigned size = lengths[i];
        start(size);
        data_drains();
        if (size % 64 == 0) {
            assert(ready_irq && ready && frozen && !completions && !zlp_count);
            uhd_pipe_interrupt(1);
            assert(bank_irq && !ready_irq && !frozen && banks == 1 && zlp_count == 1);
            assert(!completions);
            banks = 0;
            uhd_pipe_interrupt(1);
        }
        assert(completions == 1 && result == UHD_TRANS_NOERROR && sent == size);
#ifdef TTDJ_STAGE8B
        assert(!captured && !strcmp(progress, "DRAIN"));
#endif
        assert(zlp_count == (size % 64 == 0) && frozen && !bank_irq && !ready_irq);
    }
    start(64);
    data_drains();
    assert(ready_irq);
    stall = true; // Pending ZLP readiness must not mask an OUT stall.
    uhd_pipe_interrupt(1);
    assert(completions == 1 && result == UHD_TRANS_STALL && !zlp_count);
    assert(!bank_irq && !ready_irq && !dma_control);
    uhd_pipe_interrupt_dma(1);
    assert(completions == 1 && !bank_irq);

    start(128);
    data_drains();
    uhd_pipe_interrupt(1);
    assert(zlp_count == 1 && banks == 1);
    uhd_ep_abort_pipe(1, UHD_TRANS_TIMEOUT);
    assert(completions == 1 && result == UHD_TRANS_TIMEOUT && !banks);
    assert(!bank_irq && !ready_irq && !dma_control);
    start(128);
    banks = 1;
    dma_status = 64u << AVR32_USBB_UHDMA1_STATUS_CH_BYTE_CNT_OFFSET;
    uhd_pipe_interrupt_dma(1);
    assert(completions == 1 && result == UHD_TRANS_ABORTED && sent == 64);
    assert(!bank_irq && !ready_irq && !dma_control && !zlp_count);
    puts("PASS pinned ASF OUT DMA and bank IRQs, exact-multiple ZLP, stall priority, timeout and partial DMA");
}
