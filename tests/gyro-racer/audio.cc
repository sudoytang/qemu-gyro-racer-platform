// SPDX-License-Identifier: GPL-2.0-or-later
#include <array>
#include <cstdint>
#include "intc.hpp"
#include "timer.hpp"
#include "adma.hpp"

static TimerManager timer;
static ADMAManager audio;
alignas(4) static uint8_t samples[896 * 4];
static volatile unsigned completed;

int main()
{
    timer.RegisterTimerCallBack(+[](void *opaque) {
        auto *dma = static_cast<ADMAManager *>(opaque);
        if (dma->poll() == XST_SUCCESS) {
            ++completed;
        }
    }, &audio);
    if (timer.SetupTimer() || audio.init()) {
        return 1;
    }
    audio.setBGM(samples, sizeof(samples));
    intrRegister({XPAR_INTC_0_TMRCTR_0_VEC_ID, XTmrCtr_InterruptHandler,
                  &timer.instance});
    if (init_intc()) {
        return 1;
    }
    audio.start();
    while (completed < 3) {
    }
    xil_printf("PASS: timer-driven ADMAManager polling\n");
    return 0;
}
